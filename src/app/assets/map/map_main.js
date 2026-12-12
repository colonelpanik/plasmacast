(function () {
  "use strict";

  const M = window.PlasmaCastMap;
  const {
    state, container, baseCanvas, heatmapCanvas, radarCanvas, particleCanvas, hudCanvas,
    baseCtx, radarCtx, radarPrevCanvas, radarPrevCtx, radarNextCanvas, radarNextCtx,
    gridCache, GRID_TTL_MS,
  } = M;

  const COARSE_FORECAST_MODES = new Set([
    "precip", "snow", "temp", "clouds", "humidity", "uv", "gusts", "pressure",
  ]);

  let gridFetchTimer = null;
  let steeringFetchTimer = null;
  let zoomSaveTimer = null;
  let pendingCrossfade = false;
  let lastFrameMs = 0;
  let lastHudPulseMs = 0;

  function hasBlendedFutureFrames() {
    if (state.layerKind !== "radar") return false;
    if (state.radarForecastKind === "blend" || state.radarForecastKind === "advect") return true;
    if (!Array.isArray(state.animFrames)) return false;
    for (let i = 0; i < state.animFrames.length; i++) {
      const k = state.animFrames[i] && state.animFrames[i].forecastKind;
      if (k === "blend" || k === "advect") return true;
    }
    return false;
  }

  function scheduleSteeringWindFetch(immediate) {
    if (!M.bridge || !M.bridge.requestSteeringWindGrid || !hasBlendedFutureFrames()) return;
    clearTimeout(steeringFetchTimer);
    steeringFetchTimer = setTimeout(() => {
      const b = M.getGridRequestBounds(false);
      const fresh = state.steeringWindGrid && (Date.now() - state.steeringWindFetchedAt) < M.STEERING_TTL_MS;
      if (!immediate && fresh && M.gridCoversViewport(state.steeringWindGrid, b)) return;
      M.bridge.requestSteeringWindGrid(b.north, b.south, b.east, b.west);
    }, immediate ? 0 : 450);
  }

  function baseOverlayBlurPx() {
    if (state.layerKind !== "overlay") return 0;
    return COARSE_FORECAST_MODES.has(state.layerMode) ? 1.5 : 0;
  }

  function scheduleGridFetch(immediate) {
    if (!M.bridge || (state.layerKind !== "weatherGrid" && state.layerKind !== "aqGrid")) return;
    clearTimeout(gridFetchTimer);
    gridFetchTimer = setTimeout(() => {
      const isAq = (state.layerKind === "aqGrid");
      const b = M.getGridRequestBounds(isAq);
      const activeGrid = isAq ? state.aqGridData : state.gridData;
      if (!immediate && M.gridCoversViewport(activeGrid, b)) return;

      const cacheKey = (isAq ? "aq:" : "wx:") + b.north.toFixed(2) + "," + b.south.toFixed(2)
        + "," + b.east.toFixed(2) + "," + b.west.toFixed(2);
      if (!immediate) {
        const hit = gridCache.get(cacheKey);
        if (hit && Date.now() < hit.expiresAt) {
          if (isAq) state.aqGridData = hit.grid;
          else state.gridData = hit.grid;
          state.dirtyHeat = true;
          return;
        }
      }
      if (isAq) M.bridge.requestAirQualityGrid(b.north, b.south, b.east, b.west);
      else M.bridge.requestGrid(b.north, b.south, b.east, b.west);
    }, immediate ? 0 : 320);
  }

  function syncOffscreenRadarSize() {
    const pw = Math.max(1, Math.floor(state.width * state.dpr));
    const ph = Math.max(1, Math.floor(state.height * state.dpr));
    if (radarPrevCanvas.width !== pw || radarPrevCanvas.height !== ph) {
      radarPrevCanvas.width = pw;
      radarPrevCanvas.height = ph;
    }
    if (radarNextCanvas.width !== pw || radarNextCanvas.height !== ph) {
      radarNextCanvas.width = pw;
      radarNextCanvas.height = ph;
    }
    radarPrevCtx.setTransform(state.dpr, 0, 0, state.dpr, 0, 0);
    radarNextCtx.setTransform(state.dpr, 0, 0, state.dpr, 0, 0);
  }

  function resizeCanvases() {
    state.width = window.innerWidth;
    state.height = window.innerHeight;
    state.dpr = Math.min(window.devicePixelRatio || 1, 2);

    const canvases = [baseCanvas, heatmapCanvas, radarCanvas, particleCanvas, hudCanvas];
    for (const c of canvases) {
      c.width = Math.floor(state.width * state.dpr);
      c.height = Math.floor(state.height * state.dpr);
      c.getContext("2d").setTransform(state.dpr, 0, 0, state.dpr, 0, 0);
    }
    syncOffscreenRadarSize();
    pendingCrossfade = false;
    M.markAllDirty();
    scheduleGridFetch(false);
    M.scheduleWmsViewRefresh(false);
    M.scheduleProgressUpdate();
    clearTimeout(zoomSaveTimer);
    zoomSaveTimer = setTimeout(() => {
      if (M.bridge && M.bridge.reportZoomChanged) M.bridge.reportZoomChanged(state.zoom);
    }, 600);
  }

  function snapshotRadarForCrossfade() {
    if (state.reducedMotion || !state.mapVisible || radarCanvas.width <= 0 || radarCanvas.height <= 0) {
      pendingCrossfade = false;
      return;
    }
    syncOffscreenRadarSize();
    radarPrevCtx.save();
    radarPrevCtx.setTransform(1, 0, 0, 1, 0, 0);
    radarPrevCtx.clearRect(0, 0, radarPrevCanvas.width, radarPrevCanvas.height);
    radarPrevCtx.drawImage(radarCanvas, 0, 0);
    radarPrevCtx.restore();
    pendingCrossfade = true;
    state.fadeActive = false;
  }

  function compositeCrossfade(nowMs) {
    const elapsed = Math.max(0, nowMs - state.fadeStartMs);
    const t = Math.min(1, elapsed / state.fadeDurationMs);
    const eased = t * (2 - t); // easeOutQuad

    radarCtx.save();
    radarCtx.setTransform(1, 0, 0, 1, 0, 0);
    radarCtx.clearRect(0, 0, radarCanvas.width, radarCanvas.height);
    if (eased < 0.999) {
      radarCtx.globalAlpha = 1 - eased;
      radarCtx.drawImage(radarPrevCanvas, 0, 0);
    }
    radarCtx.globalAlpha = eased;
    radarCtx.drawImage(radarNextCanvas, 0, 0);
    radarCtx.restore();

    if (t >= 1) {
      state.fadeActive = false;
    }
  }

  function drawRadarInto(targetCtx, onReady) {
    const extras = Array.isArray(state.radarExtraTpls) ? state.radarExtraTpls : [];
    const extraAlpha = Math.min(1.0, state.radarOpacity + 0.25);
    const blur = baseOverlayBlurPx();

    if (state.layerKind === "radar"
        && (state.radarForecastKind === "advect" || state.radarForecastKind === "blend")
        && state.radarForecastOffsetMinutes > 0) {
      return M.drawBlendedFutureRadarFrame(targetCtx, state.radarForecastOffsetMinutes, state.radarOpacity, onReady);
    }

    if (M.isSingleImageWmsTemplate(state.radarTpl)) {
      if (!state.wmsView) state.wmsView = M.computeWmsView();
      const view = state.wmsView;
      let allReady = M.drawSingleImageWmsLayer(null, state.radarTpl, view, state.radarOpacity, false, onReady, blur);
      for (let i = 0; i < extras.length; i++) {
        if (!M.drawSingleImageWmsLayer(null, extras[i], view, extraAlpha, false, onReady, 0)) allReady = false;
      }
      if (allReady) {
        M.drawSingleImageWmsLayer(targetCtx, state.radarTpl, view, state.radarOpacity, true, onReady, blur);
        for (let i = 0; i < extras.length; i++) {
          M.drawSingleImageWmsLayer(targetCtx, extras[i], view, extraAlpha, false, onReady, 0);
        }
        state.lastReadyWms = { tpl: state.radarTpl, extraTpls: extras.slice(), view };
        return true;
      }
      if (state.lastReadyWms) {
        const prev = state.lastReadyWms;
        M.drawSingleImageWmsLayer(targetCtx, prev.tpl, prev.view, state.radarOpacity, true, () => {}, blur);
        for (let i = 0; i < prev.extraTpls.length; i++) {
          M.drawSingleImageWmsLayer(targetCtx, prev.extraTpls[i], prev.view, extraAlpha, false, () => {}, 0);
        }
        return false;
      }
      M.drawSingleImageWmsLayer(targetCtx, state.radarTpl, view, state.radarOpacity, true, onReady, blur);
      for (let i = 0; i < extras.length; i++) {
        M.drawSingleImageWmsLayer(targetCtx, extras[i], view, extraAlpha, false, onReady, 0);
      }
      return false;
    }

    let allReady = M.drawTileLayer(null, state.radarTpl, state.radarMaxZoom, state.radarOpacity, false, onReady, false, true, blur);
    for (let i = 0; i < extras.length; i++) {
      if (!M.drawTileLayer(null, extras[i], state.radarMaxZoom, 1.0, false, onReady, false, true, 0)) allReady = false;
    }
    const switchingFrame = Boolean(state.lastReadyRadarTpl) && state.lastReadyRadarTpl !== state.radarTpl;
    if (allReady || !switchingFrame) {
      M.drawTileLayer(targetCtx, state.radarTpl, state.radarMaxZoom, state.radarOpacity, true, onReady, false, true, blur);
      for (let i = 0; i < extras.length; i++) {
        M.drawTileLayer(targetCtx, extras[i], state.radarMaxZoom, extraAlpha, false, onReady, false, true, 0);
      }
      if (allReady) {
        state.lastReadyRadarTpl = state.radarTpl;
        state.lastReadyExtraTpls = extras.slice();
      }
      return allReady;
    }
    M.drawTileLayer(targetCtx, state.lastReadyRadarTpl, state.radarMaxZoom, state.radarOpacity, true, () => {}, false, true, blur);
    const prevExtras = Array.isArray(state.lastReadyExtraTpls) ? state.lastReadyExtraTpls : [];
    for (let i = 0; i < prevExtras.length; i++) {
      M.drawTileLayer(targetCtx, prevExtras[i], state.radarMaxZoom, extraAlpha, false, () => {}, false, true, 0);
    }
    return false;
  }

  function renderRadarLayer(nowMs) {
    const usesTileOverlay = (state.layerKind === "radar" || state.layerKind === "overlay");
    if (state.mapVisible && usesTileOverlay && state.radarTpl) {
      const onReady = () => { state.dirtyRadar = true; };
      if (pendingCrossfade && !state.reducedMotion) {
        syncOffscreenRadarSize();
        const ready = drawRadarInto(radarNextCtx, onReady);
        if (ready) {
          pendingCrossfade = false;
          state.fadeActive = true;
          state.fadeStartMs = nowMs || performance.now();
          compositeCrossfade(state.fadeStartMs);
        }
      } else {
        drawRadarInto(radarCtx, onReady);
      }
    } else if (state.mapVisible) {
      radarCtx.clearRect(0, 0, state.width, state.height);
      state.lastReadyRadarTpl = "";
      state.lastReadyExtraTpls = [];
      state.lastReadyWms = null;
      state.fadeActive = false;
      pendingCrossfade = false;
    }
  }

  function stepMotion(dt) {
    let moved = false;

    // 1. Smooth eased zoom toward targetZoom (~140ms)
    if (Math.abs(state.targetZoom - state.zoom) > 0.002) {
      const k = 1 - Math.exp(-dt / 55);
      state.zoom += (state.targetZoom - state.zoom) * k;
      if (Math.abs(state.targetZoom - state.zoom) <= 0.002) {
        state.zoom = state.targetZoom;
      }
      if (state.zoomAnchor) {
        const newAnchor = M.latLonToWorld(state.zoomAnchor.lat, state.zoomAnchor.lon, state.zoom);
        const nextCenter = M.worldToLatLon(
          newAnchor.x - (state.zoomAnchor.sx - state.width * 0.5),
          newAnchor.y - (state.zoomAnchor.sy - state.height * 0.5),
          state.zoom
        );
        state.centerLat = nextCenter.lat;
        state.centerLon = nextCenter.lon;
      }
      moved = true;
      if (state.zoom === state.targetZoom) {
        state.zoomAnchor = null;
        scheduleGridFetch(false);
        scheduleSteeringWindFetch(false);
        M.scheduleWmsViewRefresh(false);
        M.scheduleProgressUpdate();
        clearTimeout(zoomSaveTimer);
        zoomSaveTimer = setTimeout(() => {
          if (M.bridge && M.bridge.reportZoomChanged) M.bridge.reportZoomChanged(state.zoom);
        }, 450);
      }
    }

    // 2. Inertial pan momentum coasting
    if (!dragging && (Math.abs(state.panVx) > 0.25 || Math.abs(state.panVy) > 0.25)) {
      const stepScale = dt / 16.67;
      const c = M.latLonToWorld(state.centerLat, state.centerLon, state.zoom);
      const next = M.worldToLatLon(c.x - state.panVx * stepScale, c.y - state.panVy * stepScale, state.zoom);
      state.centerLat = next.lat;
      state.centerLon = next.lon;

      const decay = Math.pow(0.89, stepScale);
      state.panVx *= decay;
      state.panVy *= decay;
      moved = true;

      if (Math.abs(state.panVx) <= 0.25 && Math.abs(state.panVy) <= 0.25) {
        state.panVx = 0;
        state.panVy = 0;
        scheduleGridFetch(false);
        scheduleSteeringWindFetch(false);
        M.scheduleWmsViewRefresh(false);
        M.scheduleProgressUpdate();
      }
    }

    if (moved) {
      pendingCrossfade = false;
      M.markAllDirty();
    }
  }

  function renderLoop(nowMs) {
    const t = nowMs || performance.now();
    const dt = lastFrameMs > 0 ? Math.min(50, Math.max(4, t - lastFrameMs)) : 16.67;
    lastFrameMs = t;

    stepMotion(dt);

    if (state.dirtyBase) {
      state.dirtyBase = false;
      baseCtx.fillStyle = state.isDark ? "#12161f" : "#dde5ee";
      baseCtx.fillRect(0, 0, state.width, state.height);
      M.drawTileLayer(baseCtx, state.basemapTpl, 16, 1.0, false, () => { state.dirtyBase = true; }, true, false, 0);
      if (state.basemapOverlayTpl) {
        M.drawTileLayer(baseCtx, state.basemapOverlayTpl, 16, 0.9, false, () => { state.dirtyBase = true; }, true, false, 0);
      }
    }
    if (state.dirtyRadar) {
      state.dirtyRadar = false;
      renderRadarLayer(t);
    } else if (state.fadeActive) {
      compositeCrossfade(t);
    }
    if (state.dirtyHeat) {
      state.dirtyHeat = false;
      M.drawHeatmapLayer();
    }
    if (state.dirtyHud || (state.mapVisible && !state.reducedMotion && (t - lastHudPulseMs) >= 34)) {
      state.dirtyHud = false;
      lastHudPulseMs = t;
      M.drawHudLayer(t);
    }
    if (state.layerMode === "wind") {
      M.stepWindParticles();
    }
    requestAnimationFrame(renderLoop);
  }

  // Pan / Zoom / Click-to-Inspect / Hover Readout interactions
  let dragging = false, lastX = 0, lastY = 0, downX = 0, downY = 0;
  let lastDragMoveMs = 0, clickInspectTimer = null;

  container.addEventListener("mousedown", (e) => {
    if (e.button !== 0) return;
    dragging = true;
    state.panVx = 0;
    state.panVy = 0;
    state.targetZoom = state.zoom;
    state.zoomAnchor = null;
    state.hoverReadout = null;
    state.dirtyHud = true;
    lastX = downX = e.clientX;
    lastY = downY = e.clientY;
    lastDragMoveMs = performance.now();
    container.classList.add("dragging");
  });

  window.addEventListener("mousemove", (e) => {
    if (!dragging) {
      const hit = M.findHitSavedCity(e.clientX, e.clientY);
      container.style.cursor = hit ? "pointer" : "";
      if (!hit && (state.layerKind === "weatherGrid" || state.layerKind === "aqGrid")) {
        const nextReadout = M.sampleHoverReadout(e.clientX, e.clientY);
        state.hoverReadout = nextReadout;
        state.dirtyHud = true;
      } else if (state.hoverReadout) {
        state.hoverReadout = null;
        state.dirtyHud = true;
      }
      return;
    }
    const dx = e.clientX - lastX;
    const dy = e.clientY - lastY;
    lastX = e.clientX;
    lastY = e.clientY;
    lastDragMoveMs = performance.now();
    state.panVx = state.panVx * 0.45 + dx * 0.55;
    state.panVy = state.panVy * 0.45 + dy * 0.55;

    const c = M.latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const next = M.worldToLatLon(c.x - dx, c.y - dy, state.zoom);
    state.centerLat = next.lat;
    state.centerLon = next.lon;
    pendingCrossfade = false;
    M.markAllDirty();
  });

  container.addEventListener("mouseleave", () => {
    if (state.hoverReadout) {
      state.hoverReadout = null;
      state.dirtyHud = true;
    }
  });

  window.addEventListener("mouseup", (e) => {
    if (!dragging) return;
    dragging = false;
    container.classList.remove("dragging");
    if (Math.hypot(e.clientX - downX, e.clientY - downY) < 5 && e.button === 0 && e.detail <= 1) {
      state.panVx = 0;
      state.panVy = 0;
      const hit = M.findHitSavedCity(e.clientX, e.clientY);
      if (hit && typeof hit.index === "number") {
        clearTimeout(clickInspectTimer);
        if (M.bridge && M.bridge.reportSavedCityClicked) M.bridge.reportSavedCityClicked(hit.index);
        return;
      }
      const clickX = e.clientX, clickY = e.clientY;
      clearTimeout(clickInspectTimer);
      clickInspectTimer = setTimeout(() => {
        const ll = M.screenToLatLon(clickX, clickY);
        state.inspectPin = { lat: ll.lat, lon: ll.lon };
        state.dirtyHud = true;
        if (M.bridge && M.bridge.reportMapClicked) M.bridge.reportMapClicked(ll.lat, ll.lon);
      }, 210);
      return;
    }

    // Drop momentum if pointer paused before release or reduced motion is active
    if (state.reducedMotion || (performance.now() - lastDragMoveMs) > 90
        || Math.hypot(state.panVx, state.panVy) < 1.5) {
      state.panVx = 0;
      state.panVy = 0;
      scheduleGridFetch(false);
      scheduleSteeringWindFetch(false);
      M.scheduleWmsViewRefresh(false);
      M.scheduleProgressUpdate();
    }
  });

  function zoomAround(delta, sx, sy) {
    state.panVx = 0;
    state.panVy = 0;
    const baseZ = Math.abs(state.targetZoom - state.zoom) > 0.002 ? state.targetZoom : state.zoom;
    const nextZoom = Math.max(state.minZoom, Math.min(state.maxZoom, baseZ + delta));
    if (Math.abs(nextZoom - state.zoom) < 0.001 && Math.abs(nextZoom - state.targetZoom) < 0.001) return;

    const anchor = M.screenToLatLon(sx, sy);
    if (state.reducedMotion) {
      state.zoom = state.targetZoom = nextZoom;
      state.zoomAnchor = null;
      const newAnchor = M.latLonToWorld(anchor.lat, anchor.lon, state.zoom);
      const nextCenter = M.worldToLatLon(
        newAnchor.x - (sx - state.width * 0.5),
        newAnchor.y - (sy - state.height * 0.5),
        state.zoom
      );
      state.centerLat = nextCenter.lat;
      state.centerLon = nextCenter.lon;
      pendingCrossfade = false;
      M.markAllDirty();
      scheduleGridFetch(false);
      M.scheduleWmsViewRefresh(false);
      M.scheduleProgressUpdate();
      clearTimeout(zoomSaveTimer);
      zoomSaveTimer = setTimeout(() => {
        if (M.bridge && M.bridge.reportZoomChanged) M.bridge.reportZoomChanged(state.zoom);
      }, 500);
      return;
    }

    state.targetZoom = nextZoom;
    state.zoomAnchor = { lat: anchor.lat, lon: anchor.lon, sx, sy };
  }

  container.addEventListener("wheel", (e) => {
    e.preventDefault();
    zoomAround(e.deltaY < 0 ? 0.65 : -0.65, e.clientX, e.clientY);
  }, { passive: false });

  container.addEventListener("dblclick", (e) => {
    clearTimeout(clickInspectTimer);
    zoomAround(1.0, e.clientX, e.clientY);
  });

  window.addEventListener("resize", resizeCanvases);

  function applyConfig(cfg) {
    if (!cfg) return;
    state.isDark = !!cfg.isDarkUi;
    if (typeof cfg.isImperial === "boolean") state.isImperial = cfg.isImperial;
    state.basemapTpl = cfg.basemapUrlTemplate || state.basemapTpl;
    state.basemapOverlayTpl = cfg.basemapOverlayUrlTemplate || "";
    state.layerMode = cfg.layerMode || "radar";
    state.layerKind = cfg.layerKind || "radar";
    state.radarTpl = cfg.radarTileUrlTemplate || "";
    state.radarExtraTpls = Array.isArray(cfg.radarExtraTileUrlTemplates) ? cfg.radarExtraTileUrlTemplates : [];
    state.radarMaxZoom = cfg.radarMaxNativeZoom || 7;
    state.radarOpacity = cfg.radarOpacity || 0.72;
    state.radarAttr = cfg.radarAttribution || "";
    state.radarForecastKind = cfg.radarForecastKind || "";
    state.radarForecastOffsetMinutes = cfg.radarForecastOffsetMinutes || 0;
    state.radarNwpTpl = cfg.radarNwpTileUrlTemplate || "";
    state.radarNwpNextTpl = cfg.radarNwpNextTileUrlTemplate || "";
    state.radarNwpHourFrac = typeof cfg.radarNwpHourFraction === "number" ? cfg.radarNwpHourFraction : 0.0;
    state.radarNwpMaxZoom = cfg.radarNwpMaxNativeZoom || 6;
    state.overlayOpacity = cfg.overlayOpacity || 0.76;
    state.forecastFrameIndex = cfg.forecastFrameIndex || 0;
    if (Array.isArray(cfg.animationFrames)) state.animFrames = cfg.animationFrames;
    if (typeof cfg.animationPlaying === "boolean") state.animPlaying = cfg.animationPlaying;
    if (typeof cfg.mapVisible === "boolean") state.mapVisible = cfg.mapVisible;
    if (typeof cfg.cityLat === "number") state.cityLat = cfg.cityLat;
    if (typeof cfg.cityLon === "number") state.cityLon = cfg.cityLon;
    if (typeof cfg.cityName === "string") state.cityName = cfg.cityName;
    M.markAllDirty();
    M.scheduleProgressUpdate();
  }

  function initWebChannel() {
    if (typeof QWebChannel === "undefined" || typeof qt === "undefined") {
      resizeCanvases();
      requestAnimationFrame(renderLoop);
      return;
    }

    new QWebChannel(qt.webChannelTransport, (channel) => {
      const bridge = (M.bridge = channel.objects.mapBridge);
      state.centerLat = bridge.cityLat;
      state.centerLon = bridge.cityLon;
      if (Array.isArray(bridge.savedCityPins)) state.savedCities = bridge.savedCityPins;
      if (typeof bridge.initialZoom === "number" && Number.isFinite(bridge.initialZoom)) {
        state.zoom = state.targetZoom = Math.max(state.minZoom, Math.min(state.maxZoom, bridge.initialZoom));
      }
      applyConfig(bridge);

      bridge.savedCitiesUpdated.connect((pins) => {
        state.savedCities = Array.isArray(pins) ? pins : [];
        state.dirtyHud = true;
      });

      bridge.cityChanged.connect((lat, lon, name) => {
        state.cityLat = state.centerLat = lat;
        state.cityLon = state.centerLon = lon;
        state.cityName = name;
        state.panVx = state.panVy = 0;
        state.zoomAnchor = null;
        state.targetZoom = state.zoom;
        state.inspectPin = null;
        state.hoverReadout = null;
        state.gridData = state.aqGridData = null;
        state.steeringWindGrid = null;
        state.steeringWindFetchedAt = 0;
        state.lastReadyRadarTpl = "";
        state.lastReadyExtraTpls = [];
        state.wmsView = state.lastReadyWms = null;
        pendingCrossfade = false;
        M.markAllDirty();
        scheduleGridFetch(true);
        scheduleSteeringWindFetch(true);
        M.scheduleWmsViewRefresh(true);
      });

      bridge.visualConfigChanged.connect((cfg) => {
        const prevMode = state.layerMode;
        const prevKind = state.layerKind;
        const prevAttr = state.radarAttr;
        applyConfig(cfg || bridge);
        if (prevMode !== state.layerMode || prevAttr !== state.radarAttr) {
          state.lastReadyRadarTpl = "";
          state.lastReadyExtraTpls = [];
          state.wmsView = state.lastReadyWms = null;
          state.radarCooldownUntil = 0;
          state.radarConsecutiveErrors = 0;
          state.hoverReadout = null;
          pendingCrossfade = false;
        }
        if ((state.layerKind === "weatherGrid" && (prevKind !== "weatherGrid" || !state.gridData))
            || (state.layerKind === "aqGrid" && (prevKind !== "aqGrid" || !state.aqGridData))) {
          scheduleGridFetch(true);
        }
        if (hasBlendedFutureFrames()) {
          scheduleSteeringWindFetch(false);
        }
      });

      bridge.radarFrameChanged.connect((tpl, extraTpls, maxZ, opacity, attr, forecastKind, forecastOffsetMinutes, nwpTpl, nwpNextTpl, nwpHourFrac, nwpMaxZoom) => {
        const sourceChanged = (state.radarAttr !== attr && !forecastKind && !state.radarForecastKind);
        const frameChanged = (tpl !== state.radarTpl || forecastOffsetMinutes !== state.radarForecastOffsetMinutes);
        if (sourceChanged) {
          state.radarCooldownUntil = 0;
          state.radarConsecutiveErrors = 0;
          state.lastReadyRadarTpl = "";
          state.lastReadyExtraTpls = [];
          state.wmsView = state.lastReadyWms = null;
          pendingCrossfade = false;
          state.fadeActive = false;
        } else if (frameChanged && !dragging && Math.abs(state.targetZoom - state.zoom) < 0.01) {
          snapshotRadarForCrossfade();
        }
        state.radarTpl = tpl;
        state.radarExtraTpls = Array.isArray(extraTpls) ? extraTpls : [];
        state.radarMaxZoom = maxZ;
        state.radarOpacity = opacity;
        state.radarAttr = attr;
        state.radarForecastKind = forecastKind || "";
        state.radarForecastOffsetMinutes = forecastOffsetMinutes || 0;
        state.radarNwpTpl = nwpTpl || "";
        state.radarNwpNextTpl = nwpNextTpl || "";
        state.radarNwpHourFrac = typeof nwpHourFrac === "number" ? nwpHourFrac : 0.0;
        state.radarNwpMaxZoom = nwpMaxZoom || 6;
        state.dirtyRadar = true;
        if (forecastKind === "blend" || forecastKind === "advect") {
          scheduleSteeringWindFetch(false);
        }
      });

      bridge.forecastFrameChanged.connect((idx) => {
        state.forecastFrameIndex = idx;
        state.dirtyHeat = true;
        if (state.hoverReadout) {
          state.hoverReadout = M.sampleHoverReadout(state.hoverReadout.x, state.hoverReadout.y);
          state.dirtyHud = true;
        }
      });

      bridge.gridPayloadReceived.connect((grid) => {
        state.gridData = grid;
        if (grid && typeof grid.north === "number") {
          const k = "wx:" + grid.north.toFixed(2) + "," + grid.south.toFixed(2) + "," + grid.east.toFixed(2) + "," + grid.west.toFixed(2);
          gridCache.set(k, { grid, expiresAt: Date.now() + GRID_TTL_MS });
        }
        state.dirtyHeat = true;
      });

      bridge.aqGridPayloadReceived.connect((grid) => {
        state.aqGridData = grid;
        if (grid && typeof grid.north === "number") {
          const k = "aq:" + grid.north.toFixed(2) + "," + grid.south.toFixed(2) + "," + grid.east.toFixed(2) + "," + grid.west.toFixed(2);
          gridCache.set(k, { grid, expiresAt: Date.now() + GRID_TTL_MS });
        }
        state.dirtyHeat = true;
      });

      if (bridge.steeringWindGridReceived) {
        bridge.steeringWindGridReceived.connect((grid) => {
          state.steeringWindGrid = grid;
          state.steeringWindFetchedAt = Date.now();
          if (state.layerKind === "radar"
              && (state.radarForecastKind === "blend" || state.radarForecastKind === "advect")) {
            state.dirtyRadar = true;
          }
        });
      }

      bridge.zoomStepRequested.connect((delta) => zoomAround(delta, state.width * 0.5, state.height * 0.5));
      bridge.recenterRequested.connect(() => {
        state.centerLat = state.cityLat;
        state.centerLon = state.cityLon;
        state.panVx = state.panVy = 0;
        state.zoomAnchor = null;
        state.targetZoom = state.zoom;
        state.wmsView = null;
        pendingCrossfade = false;
        M.markAllDirty();
        scheduleGridFetch(true);
        M.scheduleWmsViewRefresh(true);
      });
      bridge.gridRefreshRequested.connect(() => {
        if (state.layerKind === "weatherGrid" || state.layerKind === "aqGrid") scheduleGridFetch(true);
      });
      bridge.clearInspectPinRequested.connect(() => {
        state.inspectPin = null;
        state.dirtyHud = true;
      });

      resizeCanvases();
      if (state.layerKind === "weatherGrid" || state.layerKind === "aqGrid") scheduleGridFetch(true);
      requestAnimationFrame(renderLoop);
    });
  }

  initWebChannel();
})();
