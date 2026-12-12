(function () {
  "use strict";

  const M = window.PlasmaCastMap;
  const { state, container, baseCanvas, heatmapCanvas, radarCanvas, particleCanvas, hudCanvas, baseCtx, radarCtx, gridCache, GRID_TTL_MS } = M;

  let gridFetchTimer = null;
  let zoomSaveTimer = null;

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
    M.markAllDirty();
    scheduleGridFetch(false);
    M.scheduleWmsViewRefresh(false);
    M.scheduleProgressUpdate();
    clearTimeout(zoomSaveTimer);
    zoomSaveTimer = setTimeout(() => {
      if (M.bridge && M.bridge.reportZoomChanged) M.bridge.reportZoomChanged(state.zoom);
    }, 600);
  }

  function renderRadarLayer() {
    const usesTileOverlay = (state.layerKind === "radar" || state.layerKind === "overlay");
    if (state.mapVisible && usesTileOverlay && state.radarTpl) {
      const extras = Array.isArray(state.radarExtraTpls) ? state.radarExtraTpls : [];
      const extraAlpha = Math.min(1.0, state.radarOpacity + 0.25);
      const onReady = () => { state.dirtyRadar = true; };

      if (state.layerKind === "radar" && state.radarForecastKind === "advect" && state.radarForecastOffsetMinutes > 0) {
        M.drawAdvectedRadarFrame(radarCtx, state.radarForecastOffsetMinutes, state.radarOpacity, onReady);
      } else if (M.isSingleImageWmsTemplate(state.radarTpl)) {
        if (!state.wmsView) state.wmsView = M.computeWmsView();
        const view = state.wmsView;
        let allReady = M.drawSingleImageWmsLayer(null, state.radarTpl, view, state.radarOpacity, false, onReady);
        for (let i = 0; i < extras.length; i++) {
          if (!M.drawSingleImageWmsLayer(null, extras[i], view, extraAlpha, false, onReady)) allReady = false;
        }
        if (allReady) {
          M.drawSingleImageWmsLayer(radarCtx, state.radarTpl, view, state.radarOpacity, true, onReady);
          for (let i = 0; i < extras.length; i++) {
            M.drawSingleImageWmsLayer(radarCtx, extras[i], view, extraAlpha, false, onReady);
          }
          state.lastReadyWms = { tpl: state.radarTpl, extraTpls: extras.slice(), view };
        } else if (state.lastReadyWms) {
          const prev = state.lastReadyWms;
          M.drawSingleImageWmsLayer(radarCtx, prev.tpl, prev.view, state.radarOpacity, true, () => {});
          for (let i = 0; i < prev.extraTpls.length; i++) {
            M.drawSingleImageWmsLayer(radarCtx, prev.extraTpls[i], prev.view, extraAlpha, false, () => {});
          }
        } else {
          M.drawSingleImageWmsLayer(radarCtx, state.radarTpl, view, state.radarOpacity, true, onReady);
          for (let i = 0; i < extras.length; i++) {
            M.drawSingleImageWmsLayer(radarCtx, extras[i], view, extraAlpha, false, onReady);
          }
        }
      } else {
        let allReady = M.drawTileLayer(null, state.radarTpl, state.radarMaxZoom, state.radarOpacity, false, onReady, false, true);
        for (let i = 0; i < extras.length; i++) {
          if (!M.drawTileLayer(null, extras[i], state.radarMaxZoom, 1.0, false, onReady, false, true)) allReady = false;
        }
        const switchingFrame = Boolean(state.lastReadyRadarTpl) && state.lastReadyRadarTpl !== state.radarTpl;
        if (allReady || !switchingFrame) {
          M.drawTileLayer(radarCtx, state.radarTpl, state.radarMaxZoom, state.radarOpacity, true, onReady, false, true);
          for (let i = 0; i < extras.length; i++) {
            M.drawTileLayer(radarCtx, extras[i], state.radarMaxZoom, extraAlpha, false, onReady, false, true);
          }
          if (allReady) {
            state.lastReadyRadarTpl = state.radarTpl;
            state.lastReadyExtraTpls = extras.slice();
          }
        } else {
          M.drawTileLayer(radarCtx, state.lastReadyRadarTpl, state.radarMaxZoom, state.radarOpacity, true, () => {}, false, true);
          const prevExtras = Array.isArray(state.lastReadyExtraTpls) ? state.lastReadyExtraTpls : [];
          for (let i = 0; i < prevExtras.length; i++) {
            M.drawTileLayer(radarCtx, prevExtras[i], state.radarMaxZoom, extraAlpha, false, () => {}, false, true);
          }
        }
      }
    } else if (state.mapVisible) {
      radarCtx.clearRect(0, 0, state.width, state.height);
      state.lastReadyRadarTpl = "";
      state.lastReadyExtraTpls = [];
      state.lastReadyWms = null;
    }
  }

  function renderLoop() {
    if (state.dirtyBase) {
      state.dirtyBase = false;
      baseCtx.fillStyle = state.isDark ? "#12161f" : "#dde5ee";
      baseCtx.fillRect(0, 0, state.width, state.height);
      M.drawTileLayer(baseCtx, state.basemapTpl, 16, 1.0, false, () => { state.dirtyBase = true; }, true, false);
      if (state.basemapOverlayTpl) {
        M.drawTileLayer(baseCtx, state.basemapOverlayTpl, 16, 0.9, false, () => { state.dirtyBase = true; }, true, false);
      }
    }
    if (state.dirtyRadar) {
      state.dirtyRadar = false;
      renderRadarLayer();
    }
    if (state.dirtyHeat) {
      state.dirtyHeat = false;
      M.drawHeatmapLayer();
    }
    if (state.dirtyHud) {
      state.dirtyHud = false;
      M.drawHudLayer();
    }
    if (state.layerMode === "wind") {
      M.stepWindParticles();
    }
    requestAnimationFrame(renderLoop);
  }

  // Pan / Zoom / Click-to-Inspect interactions
  let dragging = false, lastX = 0, lastY = 0, downX = 0, downY = 0, clickInspectTimer = null;

  container.addEventListener("mousedown", (e) => {
    if (e.button !== 0) return;
    dragging = true;
    lastX = downX = e.clientX;
    lastY = downY = e.clientY;
    container.classList.add("dragging");
  });

  window.addEventListener("mousemove", (e) => {
    if (!dragging) {
      container.style.cursor = M.findHitSavedCity(e.clientX, e.clientY) ? "pointer" : "";
      return;
    }
    const dx = e.clientX - lastX;
    const dy = e.clientY - lastY;
    lastX = e.clientX;
    lastY = e.clientY;
    const c = M.latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const next = M.worldToLatLon(c.x - dx, c.y - dy, state.zoom);
    state.centerLat = next.lat;
    state.centerLon = next.lon;
    M.markAllDirty();
  });

  window.addEventListener("mouseup", (e) => {
    if (!dragging) return;
    dragging = false;
    container.classList.remove("dragging");
    if (Math.hypot(e.clientX - downX, e.clientY - downY) < 5 && e.button === 0 && e.detail <= 1) {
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
    scheduleGridFetch(false);
    M.scheduleWmsViewRefresh(false);
    M.scheduleProgressUpdate();
  });

  function zoomAround(delta, sx, sy) {
    const nextZoom = Math.max(state.minZoom, Math.min(state.maxZoom, state.zoom + delta));
    if (Math.abs(nextZoom - state.zoom) < 0.001) return;
    const anchor = M.screenToLatLon(sx, sy);
    state.zoom = nextZoom;
    const newAnchor = M.latLonToWorld(anchor.lat, anchor.lon, state.zoom);
    const nextCenter = M.worldToLatLon(
      newAnchor.x - (sx - state.width * 0.5),
      newAnchor.y - (sy - state.height * 0.5),
      state.zoom
    );
    state.centerLat = nextCenter.lat;
    state.centerLon = nextCenter.lon;
    M.markAllDirty();
    scheduleGridFetch(false);
    M.scheduleWmsViewRefresh(false);
    M.scheduleProgressUpdate();
    clearTimeout(zoomSaveTimer);
    zoomSaveTimer = setTimeout(() => {
      if (M.bridge && M.bridge.reportZoomChanged) M.bridge.reportZoomChanged(state.zoom);
    }, 600);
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
    state.basemapTpl = cfg.basemapUrlTemplate || state.basemapTpl;
    state.basemapOverlayTpl = cfg.basemapOverlayUrlTemplate || "";
    state.basemapAttr = cfg.basemapAttribution || state.basemapAttr;
    state.layerMode = cfg.layerMode || "radar";
    state.layerKind = cfg.layerKind || "radar";
    state.radarTpl = cfg.radarTileUrlTemplate || "";
    state.radarExtraTpls = Array.isArray(cfg.radarExtraTileUrlTemplates) ? cfg.radarExtraTileUrlTemplates : [];
    state.radarMaxZoom = cfg.radarMaxNativeZoom || 7;
    state.radarOpacity = cfg.radarOpacity || 0.72;
    state.radarAttr = cfg.radarAttribution || "";
    state.radarForecastKind = cfg.radarForecastKind || "";
    state.radarForecastOffsetMinutes = cfg.radarForecastOffsetMinutes || 0;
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
      renderLoop();
      return;
    }

    new QWebChannel(qt.webChannelTransport, (channel) => {
      const bridge = (M.bridge = channel.objects.mapBridge);
      state.centerLat = bridge.cityLat;
      state.centerLon = bridge.cityLon;
      if (Array.isArray(bridge.savedCityPins)) state.savedCities = bridge.savedCityPins;
      if (typeof bridge.initialZoom === "number" && Number.isFinite(bridge.initialZoom)) {
        state.zoom = Math.max(state.minZoom, Math.min(state.maxZoom, bridge.initialZoom));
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
        state.inspectPin = null;
        state.gridData = state.aqGridData = null;
        state.lastReadyRadarTpl = "";
        state.lastReadyExtraTpls = [];
        state.wmsView = state.lastReadyWms = null;
        M.markAllDirty();
        scheduleGridFetch(true);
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
        }
        if ((state.layerKind === "weatherGrid" && (prevKind !== "weatherGrid" || !state.gridData))
            || (state.layerKind === "aqGrid" && (prevKind !== "aqGrid" || !state.aqGridData))) {
          scheduleGridFetch(true);
        }
      });

      bridge.radarFrameChanged.connect((tpl, extraTpls, maxZ, opacity, attr, forecastKind, forecastOffsetMinutes) => {
        if (state.radarAttr !== attr && !forecastKind && !state.radarForecastKind) {
          state.radarCooldownUntil = 0;
          state.radarConsecutiveErrors = 0;
          state.lastReadyRadarTpl = "";
          state.lastReadyExtraTpls = [];
          state.wmsView = state.lastReadyWms = null;
        }
        state.radarTpl = tpl;
        state.radarExtraTpls = Array.isArray(extraTpls) ? extraTpls : [];
        state.radarMaxZoom = maxZ;
        state.radarOpacity = opacity;
        state.radarAttr = attr;
        state.radarForecastKind = forecastKind || "";
        state.radarForecastOffsetMinutes = forecastOffsetMinutes || 0;
        state.dirtyRadar = true;
      });

      bridge.forecastFrameChanged.connect((idx) => {
        state.forecastFrameIndex = idx;
        state.dirtyHeat = true;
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

      bridge.zoomStepRequested.connect((delta) => zoomAround(delta, state.width * 0.5, state.height * 0.5));
      bridge.recenterRequested.connect(() => {
        state.centerLat = state.cityLat;
        state.centerLon = state.cityLon;
        state.wmsView = null;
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
      renderLoop();
    });
  }

  initWebChannel();
})();
