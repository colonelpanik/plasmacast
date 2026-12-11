(function () {
  "use strict";

  const TILE_SIZE = 256;
  const MAX_LAT = 85.05112878;
  const ORIGIN_SHIFT = 20037508.342789244;
  const WORLD_SPAN = 2 * ORIGIN_SHIFT;
  const PARTICLE_COUNT = 1600;

  const container = document.getElementById("mapContainer");
  const baseCanvas = document.getElementById("baseCanvas");
  const heatmapCanvas = document.getElementById("heatmapCanvas");
  const radarCanvas = document.getElementById("radarCanvas");
  const particleCanvas = document.getElementById("particleCanvas");
  const hudCanvas = document.getElementById("hudCanvas");
  const attrEl = document.getElementById("attribution");

  const baseCtx = baseCanvas.getContext("2d");
  const heatCtx = heatmapCanvas.getContext("2d");
  const radarCtx = radarCanvas.getContext("2d");
  const partCtx = particleCanvas.getContext("2d");
  const hudCtx = hudCanvas.getContext("2d");

  // Reusable offscreen canvas for seamless translucent tile compositing (zero 1px seams)
  const tileScratchCanvas = document.createElement("canvas");
  const tileScratchCtx = tileScratchCanvas.getContext("2d");

  // Reusable offscreen canvases for Tier 2 client-side optical-flow radar advection
  const advPrevCanvas = document.createElement("canvas");
  const advPrevCtx = advPrevCanvas.getContext("2d", { willReadFrequently: true });
  const advNowCanvas = document.createElement("canvas");
  const advNowCtx = advNowCanvas.getContext("2d", { willReadFrequently: true });
  const advOutCanvas = document.createElement("canvas");
  const advOutCtx = advOutCanvas.getContext("2d");
  const advAna0Canvas = document.createElement("canvas");
  const advAna0Ctx = advAna0Canvas.getContext("2d", { willReadFrequently: true });
  const advAna1Canvas = document.createElement("canvas");
  const advAna1Ctx = advAna1Canvas.getContext("2d", { willReadFrequently: true });
  let advFlowCache = null; // { key, cols, rows, vxGrid, vyGrid, hasPrecip }

  const state = {
    width: window.innerWidth,
    height: window.innerHeight,
    dpr: Math.min(window.devicePixelRatio || 1, 2),
    centerLat: 40.71427,
    centerLon: -74.00597,
    zoom: 6.0,
    minZoom: 2.0,
    maxZoom: 13.0,
    cityLat: 40.71427,
    cityLon: -74.00597,
    cityName: "New York",
    isDark: true,
    basemapTpl: "https://server.arcgisonline.com/ArcGIS/rest/services/Canvas/World_Dark_Gray_Base/MapServer/tile/{z}/{y}/{x}",
    basemapOverlayTpl: "https://server.arcgisonline.com/ArcGIS/rest/services/Canvas/World_Dark_Gray_Reference/MapServer/tile/{z}/{y}/{x}",
    basemapAttr: "Tiles © Esri",
    layerMode: "radar",
    layerKind: "radar", // "radar" | "overlay" | "weatherGrid" | "aqGrid"
    radarTpl: "",
    radarExtraTpls: [],
    lastReadyRadarTpl: "",
    lastReadyExtraTpls: [],
    wmsView: null,
    lastReadyWms: null,
    radarMaxZoom: 7,
    radarCooldownUntil: 0,
    radarConsecutiveErrors: 0,
    mapVisible: false,
    radarOpacity: 0.72,
    radarAttr: "",
    radarForecastKind: "",
    radarForecastOffsetMinutes: 0,
    overlayOpacity: 0.76,
    forecastFrameIndex: 0,
    animFrames: [],
    animPlaying: false,
    lastReportedLoaded: -1,
    lastReportedTotal: -1,
    gridData: null,
    aqGridData: null,
    inspectPin: null,
    savedCities: [],
    savedCityHitboxes: [],
    dirtyBase: true,
    dirtyRadar: true,
    dirtyHeat: true,
    dirtyHud: true,
  };

  let bridge = null;
  let gridFetchTimer = null;
  let wmsFetchTimer = null;
  let progressTimer = null;
  let zoomSaveTimer = null;
  const tileCache = new Map();
  const MAX_CACHE = 3000;
  const gridCache = new Map(); // key -> { grid, expiresAt }
  const GRID_TTL_MS = 20 * 60 * 1000;
  const USE_PERSISTENT_TILE_SCHEME = (window.location && window.location.protocol === "qrc:");

  function clampLat(lat) {
    return Math.max(-MAX_LAT, Math.min(MAX_LAT, lat));
  }

  function wrapLon(lon) {
    return ((lon + 180) % 360 + 360) % 360 - 180;
  }

  function latLonToWorld(lat, lon, zoom) {
    const scale = TILE_SIZE * Math.pow(2, zoom);
    const x = ((wrapLon(lon) + 180) / 360) * scale;
    const sinLat = Math.sin((clampLat(lat) * Math.PI) / 180);
    const y = (0.5 - Math.log((1 + sinLat) / (1 - sinLat)) / (4 * Math.PI)) * scale;
    return { x, y };
  }

  function worldToLatLon(px, py, zoom) {
    const scale = TILE_SIZE * Math.pow(2, zoom);
    const lon = wrapLon((px / scale) * 360 - 180);
    const cy = Math.max(0, Math.min(scale, py));
    const n = Math.PI - (2 * Math.PI * cy) / scale;
    const lat = clampLat((Math.atan(Math.sinh(n)) * 180) / Math.PI);
    return { lat, lon };
  }

  function screenToLatLon(sx, sy) {
    const c = latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    return worldToLatLon(c.x + (sx - state.width * 0.5), c.y + (sy - state.height * 0.5), state.zoom);
  }

  function latLonToScreen(lat, lon) {
    const c = latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const p = latLonToWorld(lat, lon, state.zoom);
    return {
      x: state.width * 0.5 + (p.x - c.x),
      y: state.height * 0.5 + (p.y - c.y),
    };
  }

  function snapGridStep(rawSpan, intervals) {
    const target = rawSpan / Math.max(1, intervals);
    // Strictly nested power-of-2 Earth lattice so coarser grid points are exact
    // subsets of finer grid points (eliminates coordinate-shift morphing on zoom)
    const niceSteps = [0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0];
    for (let i = 0; i < niceSteps.length; i++) {
      if (niceSteps[i] >= target) {
        return niceSteps[i];
      }
    }
    return 32.0;
  }

  function getGridRequestBounds(isAq) {
    const rows = isAq ? 7 : 12;
    const cols = isAq ? 9 : 14;
    const c = latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const scale = TILE_SIZE * Math.pow(2, state.zoom);
    const halfH = state.height * 0.5;
    const tl = worldToLatLon(c.x, Math.max(0, c.y - halfH), state.zoom);
    const br = worldToLatLon(c.x, Math.min(scale, c.y + halfH), state.zoom);

    const rawLatSpan = Math.max(0.5, tl.lat - br.lat);
    const rawLonSpan = Math.max(0.5, (state.width / scale) * 360.0);

    // Slight 1.12x overscan on a power-of-2 geographic lattice keeps ~80%+ of
    // fetched sample points on-screen while staying locked to exact Earth coords
    const latStep = snapGridStep(rawLatSpan * 1.12, rows - 1);
    const lonStep = snapGridStep(rawLonSpan * 1.12, cols - 1);

    const maxLat = Math.floor(76.0 / latStep) * latStep;
    const minLat = -maxLat;

    let north = Math.ceil((state.centerLat + latStep * (rows - 1) * 0.5) / latStep) * latStep;
    let south = north - latStep * (rows - 1);
    if (north > maxLat) {
      north = maxLat;
      south = Math.max(minLat, north - latStep * (rows - 1));
    }
    if (south < minLat) {
      south = minLat;
      north = Math.min(maxLat, south + latStep * (rows - 1));
    }

    let west, east;
    const spanLon = lonStep * (cols - 1);
    if (spanLon >= 340.0 || rawLonSpan >= 300.0) {
      west = -180.0;
      east = 180.0;
    } else {
      west = Math.floor((state.centerLon - spanLon * 0.5) / lonStep) * lonStep;
      east = west + spanLon;
    }
    return { north, south, east, west, latStep, lonStep };
  }

  function gridCoversViewport(grid, targetBounds) {
    if (!grid || !grid.frames || grid.frames.length === 0) return false;

    const curLatStep = (grid.north - grid.south) / Math.max(1, grid.rows - 1);
    const curLonSpan = (typeof grid.lonSpan === "number" && grid.lonSpan > 0)
      ? grid.lonSpan : (grid.east - grid.west);
    const curLonStep = curLonSpan / Math.max(1, grid.cols - 1);

    // Only refetch when zooming IN if the current grid is at least ~2x coarser
    // than the target lattice step (and not already at max 0.25 deg resolution).
    // When zooming OUT, keep the finer grid as long as it still covers the viewport!
    if ((curLatStep > targetBounds.latStep * 1.9 && curLatStep > 0.26)
        || (curLonStep > targetBounds.lonStep * 1.9 && curLonStep > 0.26)) {
      return false;
    }

    const c = latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const scale = TILE_SIZE * Math.pow(2, state.zoom);
    const halfH = state.height * 0.5;
    const tl = worldToLatLon(c.x, Math.max(0, c.y - halfH), state.zoom);
    const br = worldToLatLon(c.x, Math.min(scale, c.y + halfH), state.zoom);
    const visNorth = Math.min(75.5, tl.lat);
    const visSouth = Math.max(-75.5, br.lat);
    if (visNorth > grid.north || visSouth < grid.south) return false;

    const rawLonSpan = (state.width / scale) * 360.0;
    if (curLonSpan >= 359.0) return true;
    const dCenter = ((state.centerLon - grid.west) % 360 + 360) % 360;
    return (dCenter - rawLonSpan * 0.5) >= 0 && (dCenter + rawLonSpan * 0.5) <= curLonSpan;
  }

  function tileToBbox3857(z, x, y) {
    const tileSpan = WORLD_SPAN / Math.pow(2, z);
    const minX = -ORIGIN_SHIFT + x * tileSpan;
    const maxX = minX + tileSpan;
    const maxY = ORIGIN_SHIFT - y * tileSpan;
    const minY = maxY - tileSpan;
    return minX.toFixed(3) + "," + minY.toFixed(3) + "," + maxX.toFixed(3) + "," + maxY.toFixed(3);
  }

  function isSingleImageWmsTemplate(tpl) {
    return typeof tpl === "string"
      && tpl.indexOf("{bbox3857}") !== -1
      && tpl.indexOf("{width}") !== -1
      && tpl.indexOf("{height}") !== -1;
  }

  function computeWmsView() {
    if (state.width <= 0 || state.height <= 0) return null;
    const scale = TILE_SIZE * Math.pow(2, state.zoom);
    const mpp = WORLD_SPAN / scale;
    const c = latLonToWorld(state.centerLat, state.centerLon, state.zoom);

    // 22% overscan on each side so short pans glide at 60 FPS with zero refetching
    const padX = Math.round(state.width * 0.22);
    const padY = Math.round(state.height * 0.22);
    const leftPx = c.x - state.width * 0.5 - padX;
    const rightPx = c.x + state.width * 0.5 + padX;
    const topPx = c.y - state.height * 0.5 - padY;
    const bottomPx = c.y + state.height * 0.5 + padY;

    let minX = -ORIGIN_SHIFT + (leftPx / scale) * WORLD_SPAN;
    let maxX = -ORIGIN_SHIFT + (rightPx / scale) * WORLD_SPAN;
    let maxY = ORIGIN_SHIFT - (topPx / scale) * WORLD_SPAN;
    let minY = ORIGIN_SHIFT - (bottomPx / scale) * WORLD_SPAN;

    minX = Math.max(-ORIGIN_SHIFT, Math.min(ORIGIN_SHIFT, minX));
    maxX = Math.max(-ORIGIN_SHIFT, Math.min(ORIGIN_SHIFT, maxX));
    minY = Math.max(-ORIGIN_SHIFT, Math.min(ORIGIN_SHIFT, minY));
    maxY = Math.max(-ORIGIN_SHIFT, Math.min(ORIGIN_SHIFT, maxY));

    if (maxX - minX < 100.0 || maxY - minY < 100.0) {
      minX = -ORIGIN_SHIFT;
      maxX = ORIGIN_SHIFT;
      minY = -ORIGIN_SHIFT;
      maxY = ORIGIN_SHIFT;
    }

    const rawW = (maxX - minX) / mpp;
    const rawH = (maxY - minY) / mpp;
    const maxDim = 1280;
    const fit = Math.min(1.0, maxDim / Math.max(1.0, rawW, rawH));
    const reqW = Math.max(64, Math.round(rawW * fit));
    const reqH = Math.max(64, Math.round(rawH * fit));
    const bbox = minX.toFixed(1) + "," + minY.toFixed(1) + "," + maxX.toFixed(1) + "," + maxY.toFixed(1);

    return { minX, minY, maxX, maxY, reqW, reqH, zoom: state.zoom, bbox };
  }

  function wmsViewCoversViewport(view) {
    if (!view || state.width <= 0 || state.height <= 0) return false;
    if (Math.abs(state.zoom - view.zoom) >= 0.35) return false;
    const scale = TILE_SIZE * Math.pow(2, state.zoom);
    const c = latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const visMinX = Math.max(-ORIGIN_SHIFT, -ORIGIN_SHIFT + ((c.x - state.width * 0.5) / scale) * WORLD_SPAN);
    const visMaxX = Math.min(ORIGIN_SHIFT, -ORIGIN_SHIFT + ((c.x + state.width * 0.5) / scale) * WORLD_SPAN);
    const visMaxY = Math.min(ORIGIN_SHIFT, ORIGIN_SHIFT - ((c.y - state.height * 0.5) / scale) * WORLD_SPAN);
    const visMinY = Math.max(-ORIGIN_SHIFT, ORIGIN_SHIFT - ((c.y + state.height * 0.5) / scale) * WORLD_SPAN);
    return visMinX >= view.minX && visMaxX <= view.maxX && visMinY >= view.minY && visMaxY <= view.maxY;
  }

  function scheduleWmsViewRefresh(immediate) {
    if (!isSingleImageWmsTemplate(state.radarTpl)) {
      return;
    }
    clearTimeout(wmsFetchTimer);
    if (immediate) {
      state.wmsView = computeWmsView();
      state.dirtyRadar = true;
      scheduleProgressUpdate();
      return;
    }
    if (wmsViewCoversViewport(state.wmsView)) {
      return;
    }
    wmsFetchTimer = setTimeout(() => {
      state.wmsView = computeWmsView();
      state.dirtyRadar = true;
      scheduleProgressUpdate();
    }, 200);
  }

  function resolveWmsUrl(tpl, view) {
    return tpl
      .replace("{bbox3857}", view.bbox)
      .replace("{width}", String(view.reqW))
      .replace("{height}", String(view.reqH));
  }

  function drawSingleImageWmsLayer(ctx, tpl, view, opacity, clearFirst, onReady) {
    if (!tpl || !view) {
      if (clearFirst && ctx) {
        ctx.clearRect(0, 0, state.width, state.height);
      }
      return true;
    }
    const url = resolveWmsUrl(tpl, view);
    const entry = getTileImage(url, onReady, true);
    if (clearFirst && ctx) {
      ctx.clearRect(0, 0, state.width, state.height);
    }
    if (entry.loaded && entry.img && entry.img.naturalWidth > 0) {
      if (ctx) {
        const scale = TILE_SIZE * Math.pow(2, state.zoom);
        const c = latLonToWorld(state.centerLat, state.centerLon, state.zoom);
        const leftPx = c.x - state.width * 0.5;
        const topPx = c.y - state.height * 0.5;
        const wx0 = ((view.minX + ORIGIN_SHIFT) / WORLD_SPAN) * scale;
        const wx1 = ((view.maxX + ORIGIN_SHIFT) / WORLD_SPAN) * scale;
        const wy0 = ((ORIGIN_SHIFT - view.maxY) / WORLD_SPAN) * scale;
        const wy1 = ((ORIGIN_SHIFT - view.minY) / WORLD_SPAN) * scale;
        const baseDx = wx0 - leftPx;
        const dy = wy0 - topPx;
        const dw = Math.max(1, wx1 - wx0);
        const dh = Math.max(1, wy1 - wy0);

        ctx.save();
        ctx.globalAlpha = opacity;
        ctx.imageSmoothingEnabled = true;
        for (let wrap = -1; wrap <= 1; wrap++) {
          const dx = baseDx + wrap * scale;
          if (dx + dw >= -2 && dx <= state.width + 2) {
            ctx.drawImage(entry.img, dx, dy, dw, dh);
          }
        }
        ctx.restore();
      }
      return true;
    }
    return !!entry.failed;
  }

  function resolveTileUrl(tpl, z, x, y) {
    const sub = String.fromCharCode(97 + ((x + y) & 3));
    let url = tpl
      .replace("{s}", sub)
      .replace("{z}", String(z))
      .replace("{x}", String(x))
      .replace("{y}", String(y));
    if (url.indexOf("{bbox3857}") !== -1) {
      url = url.replace("{bbox3857}", tileToBbox3857(z, x, y));
    }
    return url;
  }

  function tileTtlMsForUrl(url) {
    const low = String(url || "").toLowerCase();
    if (low.indexOf("arcgisonline.com") !== -1 || low.indexOf("tile.openstreetmap.org") !== -1) {
      return 30 * 24 * 3600 * 1000;
    }
    if (low.indexOf("geo.weather.gc.ca") !== -1 && low.indexOf("gdps_15km_") !== -1) {
      return 6 * 3600 * 1000;
    }
    if (low.indexOf("view.eumetsat.int") !== -1
        || low.indexOf("maps.dwd.de") !== -1
        || low.indexOf("tilecache.rainviewer.com") !== -1
        || (low.indexOf("geo.weather.gc.ca") !== -1 && low.indexOf("radar_1km_") !== -1)) {
      return 3 * 3600 * 1000;
    }
    if (low.indexOf("gibs.earthdata.nasa.gov") !== -1) {
      return low.indexOf("/default/default/") !== -1 ? (15 * 60 * 1000) : (3 * 3600 * 1000);
    }
    if (low.indexOf("mesonet.agron.iastate.edu") !== -1) {
      if (low.indexOf("-m") !== -1) return 3 * 3600 * 1000;
      if (low.indexOf("hrrr::refd") !== -1) return 15 * 60 * 1000;
      return 5 * 60 * 1000;
    }
    return 15 * 60 * 1000;
  }

  function encodeBase64Url(str) {
    const bytes = new TextEncoder().encode(str);
    let bin = "";
    for (let i = 0; i < bytes.length; i++) {
      bin += String.fromCharCode(bytes[i]);
    }
    return btoa(bin).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/g, "");
  }

  function toFetchSrc(rawUrl) {
    if (!USE_PERSISTENT_TILE_SCHEME) {
      return rawUrl;
    }
    return "plasmacast-tile://fetch/" + encodeBase64Url(rawUrl);
  }

  function getCachedEntryNoFetch(url) {
    const entry = tileCache.get(url);
    if (!entry) return null;
    if (entry.expiresAt && Date.now() > entry.expiresAt) {
      tileCache.delete(url);
      return null;
    }
    if (entry.loaded && entry.img && entry.img.naturalWidth > 0) {
      // Touch LRU
      tileCache.delete(url);
      tileCache.set(url, entry);
      return entry;
    }
    return null;
  }

  function getTileImage(url, onReady, isRadar) {
    const now = Date.now();
    let entry = tileCache.get(url);
    if (entry) {
      if (entry.expiresAt && now > entry.expiresAt) {
        tileCache.delete(url);
      } else {
        // Touch LRU so frequently-viewed zoom levels & animation frames stay hot
        tileCache.delete(url);
        tileCache.set(url, entry);
        return entry;
      }
    }
    if (isRadar && now < state.radarCooldownUntil) {
      return { img: null, loaded: false, failed: true, expiresAt: now + 5000 };
    }
    while (tileCache.size >= MAX_CACHE) {
      const oldestKey = tileCache.keys().next().value;
      tileCache.delete(oldestKey);
    }
    const img = new Image();
    entry = { img, loaded: false, failed: false, expiresAt: now + tileTtlMsForUrl(url) };
    tileCache.set(url, entry);

    let blobUrl = null;
    const cleanupBlob = () => {
      if (blobUrl) {
        URL.revokeObjectURL(blobUrl);
        blobUrl = null;
      }
    };

    img.onload = () => {
      cleanupBlob();
      entry.loaded = true;
      entry.expiresAt = Date.now() + tileTtlMsForUrl(url);
      if (isRadar) {
        state.radarConsecutiveErrors = 0;
        scheduleProgressUpdate();
      }
      if (onReady) onReady();
    };
    img.onerror = () => {
      cleanupBlob();
      entry.failed = true;
      entry.expiresAt = Date.now() + 30000;
      if (isRadar) {
        scheduleProgressUpdate();
      }
      if (isRadar && state.layerKind === "radar") {
        state.radarConsecutiveErrors++;
        if (state.radarConsecutiveErrors >= 3) {
          state.radarCooldownUntil = Date.now() + 65000;
          updateAttribution();
          if (bridge && bridge.reportRadarRateLimit) {
            bridge.reportRadarRateLimit(65);
          }
        }
      }
      setTimeout(() => {
        if (tileCache.get(url) === entry) {
          tileCache.delete(url);
          if (isRadar && Date.now() >= state.radarCooldownUntil) {
            state.radarConsecutiveErrors = 0;
            state.dirtyRadar = true;
            updateAttribution();
            scheduleProgressUpdate();
          }
        }
      }, 30000);
    };

    // Load radar tiles via same-origin Blob URL when using our persistent tile scheme so
    // HTML5 Canvas pixel readback (getImageData) for optical-flow advection is never CORS-tainted.
    if (isRadar && USE_PERSISTENT_TILE_SCHEME && typeof fetch === "function") {
      fetch(toFetchSrc(url))
        .then((resp) => {
          if (!resp.ok) throw new Error("HTTP " + resp.status);
          return resp.blob();
        })
        .then((blob) => {
          blobUrl = URL.createObjectURL(blob);
          img.src = blobUrl;
        })
        .catch(() => {
          img.onerror();
        });
    } else {
      if (isRadar) {
        img.crossOrigin = "anonymous";
      }
      img.src = toFetchSrc(url);
    }
    return entry;
  }

  function getVisibleTileCoords(maxNativeZoom) {
    const tileZ = Math.max(1, Math.min(18, Math.floor(state.zoom)));
    const scaleFactor = Math.pow(2, state.zoom - tileZ);
    const drawSize = TILE_SIZE * scaleFactor;
    const numTiles = 1 << tileZ;
    const c = latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const left = c.x - state.width * 0.5;
    const top = c.y - state.height * 0.5;
    const right = c.x + state.width * 0.5;
    const bottom = c.y + state.height * 0.5;
    const minX = Math.floor(left / drawSize);
    const maxX = Math.floor(right / drawSize);
    const minY = Math.max(0, Math.floor(top / drawSize));
    const maxY = Math.min(numTiles - 1, Math.floor(bottom / drawSize));
    const seen = new Set();
    const coords = [];
    for (let ty = minY; ty <= maxY; ty++) {
      for (let tx = minX; tx <= maxX; tx++) {
        const wx = ((tx % numTiles) + numTiles) % numTiles;
        let srcZ = tileZ, srcX = wx, srcY = ty;
        if (maxNativeZoom > 0 && tileZ > maxNativeZoom) {
          const delta = tileZ - maxNativeZoom;
          srcZ = maxNativeZoom;
          srcX = wx >> delta;
          srcY = ty >> delta;
        }
        const key = srcZ + "/" + srcX + "/" + srcY;
        if (!seen.has(key)) {
          seen.add(key);
          coords.push([srcZ, srcX, srcY]);
        }
      }
    }
    return coords;
  }

  function getOpticalFlowAnchorFrames() {
    const frames = Array.isArray(state.animFrames) ? state.animFrames : [];
    let nowIdx = -1;
    for (let i = 0; i < frames.length; i++) {
      if (frames[i] && !frames[i].isForecast && frames[i].tileUrlTemplate) {
        nowIdx = i;
      }
    }
    if (nowIdx < 1) return null;
    // Use 2 steps back when available (~10-20 min delta) for cleaner storm displacement vectors
    const prevIdx = Math.max(0, nowIdx - 2);
    const prevFrame = frames[prevIdx];
    const nowFrame = frames[nowIdx];
    if (!prevFrame || !nowFrame || !prevFrame.tileUrlTemplate || !nowFrame.tileUrlTemplate) return null;
    const dtMin = Math.max(5, Math.round(((nowFrame.timestamp || 0) - (prevFrame.timestamp || 0)) / 60) || 10);
    return { prevFrame, nowFrame, dtMin };
  }

  function buildIntensityField(imgData) {
    const d = imgData.data;
    const count = imgData.width * imgData.height;
    const out = new Float32Array(count);
    for (let i = 0; i < count; i++) {
      const a = d[i * 4 + 3];
      if (a < 18) continue;
      const lum = (d[i * 4] + d[i * 4 + 1] + d[i * 4 + 2]) / 765.0;
      out[i] = a * (0.45 + 0.55 * lum);
    }
    return out;
  }

  function searchBlockShift(w0, w1, aw, ah, x0, y0, x1, y1, cx, cy, radius, step) {
    let bestDx = cx;
    let bestDy = cy;
    let bestScore = 1e18;
    let activePixels = 0;

    for (let y = y0; y < y1; y += 2) {
      const row = y * aw;
      for (let x = x0; x < x1; x += 2) {
        if (w0[row + x] > 10 || w1[row + x] > 10) activePixels++;
      }
    }
    if (activePixels < 12) {
      return { dx: cx, dy: cy, valid: false };
    }

    const evalShift = (dx, dy) => {
      let sad = 0;
      let weight = 0;
      for (let y = y0; y < y1; y += 2) {
        const sy = y + dy;
        if (sy < 0 || sy >= ah) continue;
        const r0 = y * aw;
        const r1 = sy * aw;
        for (let x = x0; x < x1; x += 2) {
          const sx = x + dx;
          if (sx < 0 || sx >= aw) continue;
          const a = w0[r0 + x];
          const b = w1[r1 + sx];
          if (a < 10 && b < 10) continue;
          sad += Math.abs(a - b);
          weight += a + b;
        }
      }
      if (weight < 400) return 1e17;
      // Gentle regularization prefers smaller shifts when signal is flat
      const reg = 0.0025 * (dx * dx + dy * dy);
      return (sad / weight) + reg;
    };

    for (let dy = cy - radius; dy <= cy + radius; dy += step) {
      for (let dx = cx - radius; dx <= cx + radius; dx += step) {
        const sc = evalShift(dx, dy);
        if (sc < bestScore) {
          bestScore = sc;
          bestDx = dx;
          bestDy = dy;
        }
      }
    }

    if (step > 1) {
      const baseX = bestDx;
      const baseY = bestDy;
      for (let dy = baseY - 1; dy <= baseY + 1; dy++) {
        for (let dx = baseX - 1; dx <= baseX + 1; dx++) {
          const sc = evalShift(dx, dy);
          if (sc < bestScore) {
            bestScore = sc;
            bestDx = dx;
            bestDy = dy;
          }
        }
      }
    }
    return { dx: bestDx, dy: bestDy, valid: bestScore < 1.35 };
  }

  function computeOpticalFlowField(prevCanvas, nowCanvas, dtMin, cacheKey) {
    if (advFlowCache && advFlowCache.key === cacheKey) {
      return advFlowCache;
    }
    const aw = 220;
    const ah = Math.max(80, Math.round((state.height / Math.max(1, state.width)) * aw));
    if (advAna0Canvas.width !== aw || advAna0Canvas.height !== ah) {
      advAna0Canvas.width = aw;
      advAna0Canvas.height = ah;
      advAna1Canvas.width = aw;
      advAna1Canvas.height = ah;
    }
    advAna0Ctx.clearRect(0, 0, aw, ah);
    advAna1Ctx.clearRect(0, 0, aw, ah);
    advAna0Ctx.imageSmoothingEnabled = true;
    advAna1Ctx.imageSmoothingEnabled = true;
    advAna0Ctx.drawImage(prevCanvas, 0, 0, aw, ah);
    advAna1Ctx.drawImage(nowCanvas, 0, 0, aw, ah);

    let img0, img1;
    try {
      img0 = advAna0Ctx.getImageData(0, 0, aw, ah);
      img1 = advAna1Ctx.getImageData(0, 0, aw, ah);
    } catch (e) {
      return null;
    }

    const w0 = buildIntensityField(img0);
    const w1 = buildIntensityField(img1);

    // 1. Global storm translation (prev -> now)
    const glob = searchBlockShift(w0, w1, aw, ah, 12, 12, aw - 12, ah - 12, 0, 0, 14, 2);
    const gDx = glob.valid ? glob.dx : 0;
    const gDy = glob.valid ? glob.dy : 0;

    // 2. Coarse 6x4 local block refinement blended with global vector
    const cols = 6;
    const rows = 4;
    const vxGrid = new Float32Array(cols * rows);
    const vyGrid = new Float32Array(cols * rows);
    const scaleX = (prevCanvas.width / aw) / dtMin;
    const scaleY = (prevCanvas.height / ah) / dtMin;
    const bw = aw / cols;
    const bh = ah / rows;

    for (let r = 0; r < rows; r++) {
      for (let c = 0; c < cols; c++) {
        const x0 = Math.max(6, Math.floor((c - 0.25) * bw));
        const y0 = Math.max(6, Math.floor((r - 0.25) * bh));
        const x1 = Math.min(aw - 6, Math.ceil((c + 1.25) * bw));
        const y1 = Math.min(ah - 6, Math.ceil((r + 1.25) * bh));
        const loc = searchBlockShift(w0, w1, aw, ah, x0, y0, x1, y1, gDx, gDy, 5, 2);
        const fx = loc.valid ? (0.62 * loc.dx + 0.38 * gDx) : gDx;
        const fy = loc.valid ? (0.62 * loc.dy + 0.38 * gDy) : gDy;
        vxGrid[r * cols + c] = fx * scaleX;
        vyGrid[r * cols + c] = fy * scaleY;
      }
    }

    // Light 3x3 spatial smoothing of the velocity field to prevent tearing
    const sVx = new Float32Array(cols * rows);
    const sVy = new Float32Array(cols * rows);
    for (let r = 0; r < rows; r++) {
      for (let c = 0; c < cols; c++) {
        let sx = 0, sy = 0, cnt = 0;
        for (let dr = -1; dr <= 1; dr++) {
          const rr = r + dr;
          if (rr < 0 || rr >= rows) continue;
          for (let dc = -1; dc <= 1; dc++) {
            const cc = c + dc;
            if (cc < 0 || cc >= cols) continue;
            const wt = (dr === 0 && dc === 0) ? 2 : 1;
            sx += vxGrid[rr * cols + cc] * wt;
            sy += vyGrid[rr * cols + cc] * wt;
            cnt += wt;
          }
        }
        sVx[r * cols + c] = sx / cnt;
        sVy[r * cols + c] = sy / cnt;
      }
    }

    advFlowCache = {
      key: cacheKey,
      cols,
      rows,
      vxGrid: sVx,
      vyGrid: sVy,
      hasPrecip: glob.valid,
    };
    return advFlowCache;
  }

  function drawAdvectedRadarFrame(ctx, offsetMin, opacity, onReady) {
    const anchors = getOpticalFlowAnchorFrames();
    if (!anchors) {
      return drawTileLayer(ctx, state.radarTpl, state.radarMaxZoom, opacity, true, onReady, false, true);
    }

    const hw = Math.max(64, Math.round(state.width * 0.5));
    const hh = Math.max(64, Math.round(state.height * 0.5));
    if (advPrevCanvas.width !== hw || advPrevCanvas.height !== hh) {
      advPrevCanvas.width = hw;
      advPrevCanvas.height = hh;
      advNowCanvas.width = hw;
      advNowCanvas.height = hh;
      advOutCanvas.width = hw;
      advOutCanvas.height = hh;
    }

    // Render prev & now observed radar frames onto half-res offscreen canvases at full opacity
    advPrevCtx.setTransform(hw / Math.max(1, state.width), 0, 0, hh / Math.max(1, state.height), 0, 0);
    advNowCtx.setTransform(hw / Math.max(1, state.width), 0, 0, hh / Math.max(1, state.height), 0, 0);
    const prevReady = drawTileLayer(advPrevCtx, anchors.prevFrame.tileUrlTemplate, anchors.prevFrame.maxNativeZoom || state.radarMaxZoom, 1.0, true, onReady, false, true);
    const nowReady = drawTileLayer(advNowCtx, anchors.nowFrame.tileUrlTemplate, anchors.nowFrame.maxNativeZoom || state.radarMaxZoom, 1.0, true, onReady, false, true);

    if (!nowReady) {
      return false;
    }
    if (!prevReady) {
      // Show live radar while anchor frame finishes loading
      if (ctx) {
        ctx.clearRect(0, 0, state.width, state.height);
        ctx.save();
        ctx.globalAlpha = opacity;
        ctx.imageSmoothingEnabled = true;
        ctx.drawImage(advNowCanvas, 0, 0, state.width, state.height);
        ctx.restore();
      }
      return false;
    }

    const cacheKey = anchors.prevFrame.tileUrlTemplate + "|" + anchors.nowFrame.tileUrlTemplate
      + "|" + state.centerLat.toFixed(3) + "|" + state.centerLon.toFixed(3)
      + "|" + state.zoom.toFixed(2) + "|" + hw + "x" + hh;
    const flow = computeOpticalFlowField(advPrevCanvas, advNowCanvas, anchors.dtMin, cacheKey);

    if (!flow || !flow.hasPrecip) {
      if (ctx) {
        ctx.clearRect(0, 0, state.width, state.height);
        ctx.save();
        ctx.globalAlpha = opacity * Math.max(0.78, 1.0 - (offsetMin / 60.0) * 0.2);
        ctx.imageSmoothingEnabled = true;
        ctx.drawImage(advNowCanvas, 0, 0, state.width, state.height);
        ctx.restore();
      }
      return true;
    }

    let srcData;
    try {
      srcData = advNowCtx.getImageData(0, 0, hw, hh).data;
    } catch (e) {
      if (ctx) {
        ctx.clearRect(0, 0, state.width, state.height);
        ctx.save();
        ctx.globalAlpha = opacity;
        ctx.drawImage(advNowCanvas, 0, 0, state.width, state.height);
        ctx.restore();
      }
      return true;
    }

    const outImg = advOutCtx.createImageData(hw, hh);
    const dst = outImg.data;
    const cols = flow.cols;
    const rows = flow.rows;
    const vxGrid = flow.vxGrid;
    const vyGrid = flow.vyGrid;
    const invW = (cols - 1) / Math.max(1, hw - 1);
    const invH = (rows - 1) / Math.max(1, hh - 1);

    // Semi-Lagrangian backward bilinear advection
    for (let y = 0; y < hh; y++) {
      const gy = y * invH;
      const r0 = Math.min(rows - 2, Math.floor(gy));
      const fy = gy - r0;
      const r1 = r0 + 1;
      for (let x = 0; x < hw; x++) {
        const gx = x * invW;
        const c0 = Math.min(cols - 2, Math.floor(gx));
        const fx = gx - c0;
        const c1 = c0 + 1;

        const i00 = r0 * cols + c0;
        const i10 = r0 * cols + c1;
        const i01 = r1 * cols + c0;
        const i11 = r1 * cols + c1;

        const vx = (vxGrid[i00] * (1 - fx) + vxGrid[i10] * fx) * (1 - fy)
                 + (vxGrid[i01] * (1 - fx) + vxGrid[i11] * fx) * fy;
        const vy = (vyGrid[i00] * (1 - fx) + vyGrid[i10] * fx) * (1 - fy)
                 + (vyGrid[i01] * (1 - fx) + vyGrid[i11] * fx) * fy;

        const sx = x - vx * offsetMin;
        const sy = y - vy * offsetMin;
        if (sx < 0 || sy < 0 || sx >= hw - 1 || sy >= hh - 1) {
          continue;
        }
        const x0 = sx | 0;
        const y0 = sy | 0;
        const tx = sx - x0;
        const ty = sy - y0;
        const o00 = (y0 * hw + x0) * 4;
        const o10 = o00 + 4;
        const o01 = o00 + hw * 4;
        const o11 = o01 + 4;

        const a00 = srcData[o00 + 3];
        const a10 = srcData[o10 + 3];
        const a01 = srcData[o01 + 3];
        const a11 = srcData[o11 + 3];
        if ((a00 | a10 | a01 | a11) === 0) continue;

        const w00 = (1 - tx) * (1 - ty);
        const w10 = tx * (1 - ty);
        const w01 = (1 - tx) * ty;
        const w11 = tx * ty;

        const outA = a00 * w00 + a10 * w10 + a01 * w01 + a11 * w11;
        if (outA < 4) continue;

        // Premultiplied alpha interpolation prevents dark fringes around rain echoes
        const invA = 1.0 / outA;
        const pw00 = w00 * a00, pw10 = w10 * a10, pw01 = w01 * a01, pw11 = w11 * a11;
        const di = (y * hw + x) * 4;
        dst[di]     = (srcData[o00]     * pw00 + srcData[o10]     * pw10 + srcData[o01]     * pw01 + srcData[o11]     * pw11) * invA;
        dst[di + 1] = (srcData[o00 + 1] * pw00 + srcData[o10 + 1] * pw10 + srcData[o01 + 1] * pw01 + srcData[o11 + 1] * pw11) * invA;
        dst[di + 2] = (srcData[o00 + 2] * pw00 + srcData[o10 + 2] * pw10 + srcData[o01 + 2] * pw01 + srcData[o11 + 2] * pw11) * invA;
        dst[di + 3] = outA;
      }
    }

    advOutCtx.putImageData(outImg, 0, 0);
    if (ctx) {
      ctx.clearRect(0, 0, state.width, state.height);
      ctx.save();
      ctx.globalAlpha = opacity * Math.max(0.76, 1.0 - (offsetMin / 60.0) * 0.22);
      ctx.imageSmoothingEnabled = true;
      ctx.drawImage(advOutCanvas, 0, 0, state.width, state.height);
      ctx.restore();
    }
    return true;
  }

  function isFrameFullyCached(frame, coords) {
    if (!frame || !frame.tileUrlTemplate) return true;
    if (frame.forecastKind === "advect") {
      const anchors = getOpticalFlowAnchorFrames();
      if (!anchors) return true;
      return isFrameFullyCached(anchors.prevFrame, coords) && isFrameFullyCached(anchors.nowFrame, coords);
    }
    const tpls = [frame.tileUrlTemplate];
    if (Array.isArray(frame.extraTileUrlTemplates)) {
      for (let i = 0; i < frame.extraTileUrlTemplates.length; i++) {
        if (frame.extraTileUrlTemplates[i]) tpls.push(frame.extraTileUrlTemplates[i]);
      }
    }
    if (isSingleImageWmsTemplate(frame.tileUrlTemplate)) {
      const view = state.wmsView || computeWmsView();
      if (!view) return true;
      for (let t = 0; t < tpls.length; t++) {
        const url = resolveWmsUrl(tpls[t], view);
        const entry = tileCache.get(url);
        if (!entry || (!entry.loaded && !entry.failed)) {
          return false;
        }
      }
      return true;
    }
    for (let t = 0; t < tpls.length; t++) {
      for (let k = 0; k < coords.length; k++) {
        const url = resolveTileUrl(tpls[t], coords[k][0], coords[k][1], coords[k][2]);
        const entry = tileCache.get(url);
        if (!entry || (!entry.loaded && !entry.failed)) {
          return false;
        }
      }
    }
    return true;
  }

  function prefetchFrame(frame, coords) {
    if (!frame || !frame.tileUrlTemplate) return;
    if (Date.now() < state.radarCooldownUntil) return;
    if (frame.forecastKind === "advect") {
      const anchors = getOpticalFlowAnchorFrames();
      if (anchors) {
        prefetchFrame(anchors.prevFrame, coords);
        prefetchFrame(anchors.nowFrame, coords);
      }
      return;
    }
    const tpls = [frame.tileUrlTemplate];
    if (Array.isArray(frame.extraTileUrlTemplates)) {
      for (let i = 0; i < frame.extraTileUrlTemplates.length; i++) {
        if (frame.extraTileUrlTemplates[i]) tpls.push(frame.extraTileUrlTemplates[i]);
      }
    }
    if (isSingleImageWmsTemplate(frame.tileUrlTemplate)) {
      const view = state.wmsView || computeWmsView();
      if (!view) return;
      for (let t = 0; t < tpls.length; t++) {
        const url = resolveWmsUrl(tpls[t], view);
        if (!tileCache.has(url)) {
          getTileImage(url, null, true);
        }
      }
      return;
    }
    for (let t = 0; t < tpls.length; t++) {
      for (let k = 0; k < coords.length; k++) {
        const url = resolveTileUrl(tpls[t], coords[k][0], coords[k][1], coords[k][2]);
        if (!tileCache.has(url)) {
          getTileImage(url, null, true);
        }
      }
    }
  }

  function updateFrameDownloadProgress() {
    if (!bridge || !bridge.reportFrameDownloadProgress) return;
    const usesTiles = (state.layerKind === "radar" || state.layerKind === "overlay");
    const frames = Array.isArray(state.animFrames) ? state.animFrames : [];
    if (!state.mapVisible || !usesTiles || frames.length <= 1) {
      if (state.lastReportedLoaded !== 0 || state.lastReportedTotal !== 0) {
        state.lastReportedLoaded = 0;
        state.lastReportedTotal = 0;
        bridge.reportFrameDownloadProgress(0, 0);
      }
      return;
    }

    const maxZ = frames[0].maxNativeZoom || state.radarMaxZoom || 10;
    const coords = getVisibleTileCoords(maxZ);
    if (coords.length === 0) return;

    let loaded = 0;
    const uncachedIndices = [];
    for (let i = 0; i < frames.length; i++) {
      if (isFrameFullyCached(frames[i], coords)) {
        loaded++;
      } else {
        uncachedIndices.push(i);
      }
    }

    if (loaded !== state.lastReportedLoaded || frames.length !== state.lastReportedTotal) {
      state.lastReportedLoaded = loaded;
      state.lastReportedTotal = frames.length;
      bridge.reportFrameDownloadProgress(loaded, frames.length);
    }

    // While playing, actively prefetch up to 2 uncached frames at a time
    // (limit RainViewer to 1 frame ahead to respect its rate limit)
    if (state.animPlaying && uncachedIndices.length > 0 && Date.now() >= state.radarCooldownUntil) {
      const firstUrl = frames[0].tileUrlTemplate || "";
      const maxConcurrentFrames = firstUrl.indexOf("rainviewer") !== -1 ? 1 : 2;
      let started = 0;
      for (let i = 0; i < uncachedIndices.length && started < maxConcurrentFrames; i++) {
        prefetchFrame(frames[uncachedIndices[i]], coords);
        started++;
      }
    }
  }

  function scheduleProgressUpdate() {
    clearTimeout(progressTimer);
    progressTimer = setTimeout(updateFrameDownloadProgress, 90);
  }

  function drawTileLayer(ctx, tpl, maxNativeZoom, opacity, clearFirst, onTileLoaded, padTiles, isRadar) {
    if (!tpl) {
      if (clearFirst && ctx) {
        ctx.clearRect(0, 0, state.width, state.height);
      }
      return true;
    }

    const tileZ = Math.max(1, Math.min(18, Math.floor(state.zoom)));
    const scaleFactor = Math.pow(2, state.zoom - tileZ);
    const drawSize = TILE_SIZE * scaleFactor;
    const numTiles = 1 << tileZ;

    const c = latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const left = c.x - state.width * 0.5;
    const top = c.y - state.height * 0.5;
    const right = c.x + state.width * 0.5;
    const bottom = c.y + state.height * 0.5;

    const pad = padTiles ? 1 : 0;
    const minX = Math.floor(left / drawSize) - pad;
    const maxX = Math.floor(right / drawSize) + pad;
    const minY = Math.max(0, Math.floor(top / drawSize) - pad);
    const maxY = Math.min(numTiles - 1, Math.floor(bottom / drawSize) + pad);

    const drawList = [];
    let allLoaded = true;

    for (let ty = minY; ty <= maxY; ty++) {
      for (let tx = minX; tx <= maxX; tx++) {
        const wx = ((tx % numTiles) + numTiles) % numTiles;
        const dx = Math.round(tx * drawSize - left);
        const dy = Math.round(ty * drawSize - top);
        const nextDx = Math.round((tx + 1) * drawSize - left);
        const nextDy = Math.round((ty + 1) * drawSize - top);
        const dw = Math.max(1, nextDx - dx);
        const dh = Math.max(1, nextDy - dy);

        let srcZ = tileZ;
        let srcX = wx;
        let srcY = ty;
        let sx = 0, sy = 0, sw = 1, sh = 1;

        if (maxNativeZoom > 0 && tileZ > maxNativeZoom) {
          const delta = tileZ - maxNativeZoom;
          const div = 1 << delta;
          srcZ = maxNativeZoom;
          srcX = wx >> delta;
          srcY = ty >> delta;
          sx = (wx - (srcX << delta)) / div;
          sy = (ty - (srcY << delta)) / div;
          sw = 1 / div;
          sh = 1 / div;
        }

        const url = resolveTileUrl(tpl, srcZ, srcX, srcY);
        const entry = getTileImage(url, onTileLoaded, !!isRadar);
        if (entry.loaded && entry.img && entry.img.naturalWidth > 0) {
          drawList.push({ entry, sx, sy, sw, sh, dx, dy, dw, dh });
        } else {
          if (!entry.failed) {
            allLoaded = false;
          }
          // Pyramidal fallback: walk UP to cached ancestor tiles (zero blank flash on zoom-in
          // or tile server errors), else composite cached z+1 children (zero flash on zoom-out).
          let foundAncestor = false;
          for (let ancZ = srcZ - 1; ancZ >= 1; ancZ--) {
            const d = srcZ - ancZ;
            const div = 1 << d;
            const ancX = srcX >> d;
            const ancY = srcY >> d;
            const ancUrl = resolveTileUrl(tpl, ancZ, ancX, ancY);
            const ancEntry = getCachedEntryNoFetch(ancUrl);
            if (ancEntry) {
              const ancSx = ((srcX - (ancX << d)) + sx) / div;
              const ancSy = ((srcY - (ancY << d)) + sy) / div;
              const ancSw = sw / div;
              const ancSh = sh / div;
              drawList.push({ entry: ancEntry, sx: ancSx, sy: ancSy, sw: ancSw, sh: ancSh, dx, dy, dw, dh });
              foundAncestor = true;
              break;
            }
          }
          if (!foundAncestor && sw >= 0.999 && sh >= 0.999 && srcZ < 18) {
            const childZ = srcZ + 1;
            const halfW = dw * 0.5;
            const halfH = dh * 0.5;
            for (let cy = 0; cy < 2; cy++) {
              for (let cx = 0; cx < 2; cx++) {
                const childUrl = resolveTileUrl(tpl, childZ, (srcX << 1) + cx, (srcY << 1) + cy);
                const childEntry = getCachedEntryNoFetch(childUrl);
                if (childEntry) {
                  drawList.push({
                    entry: childEntry,
                    sx: 0, sy: 0, sw: 1, sh: 1,
                    dx: dx + cx * halfW,
                    dy: dy + cy * halfH,
                    dw: Math.ceil(halfW),
                    dh: Math.ceil(halfH),
                  });
                }
              }
            }
          }
        }
      }
    }

    if (clearFirst && ctx) {
      ctx.clearRect(0, 0, state.width, state.height);
    }

    if (drawList.length > 0 && ctx) {
      if (opacity < 0.999) {
        // Composite tiles onto an opaque offscreen canvas first, then blit once at `opacity`
        // so adjacent tile boundaries never double-blend into visible 1px grid seams.
        const pw = Math.max(1, Math.floor(state.width * state.dpr));
        const ph = Math.max(1, Math.floor(state.height * state.dpr));
        if (tileScratchCanvas.width !== pw || tileScratchCanvas.height !== ph) {
          tileScratchCanvas.width = pw;
          tileScratchCanvas.height = ph;
        }
        tileScratchCtx.setTransform(state.dpr, 0, 0, state.dpr, 0, 0);
        tileScratchCtx.clearRect(0, 0, state.width, state.height);
        tileScratchCtx.imageSmoothingEnabled = true;

        for (let i = 0; i < drawList.length; i++) {
          const t = drawList[i];
          if (t.entry.loaded && t.entry.img.naturalWidth > 0) {
            const iw = t.entry.img.naturalWidth;
            const ih = t.entry.img.naturalHeight;
            tileScratchCtx.drawImage(t.entry.img, t.sx * iw, t.sy * ih, t.sw * iw, t.sh * ih, t.dx, t.dy, t.dw, t.dh);
          }
        }

        ctx.save();
        ctx.globalAlpha = opacity;
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.drawImage(tileScratchCanvas, 0, 0);
        ctx.restore();
      } else {
        ctx.save();
        ctx.globalAlpha = 1.0;
        ctx.imageSmoothingEnabled = true;

        for (let i = 0; i < drawList.length; i++) {
          const t = drawList[i];
          if (t.entry.loaded && t.entry.img.naturalWidth > 0) {
            const iw = t.entry.img.naturalWidth;
            const ih = t.entry.img.naturalHeight;
            ctx.drawImage(t.entry.img, t.sx * iw, t.sy * ih, t.sw * iw, t.sh * ih, t.dx, t.dy, t.dw, t.dh);
          }
        }
        ctx.restore();
      }
    }
    return allLoaded;
  }

  function cubic1D(p0, p1, p2, p3, t) {
    const t2 = t * t;
    const t3 = t2 * t;
    const val = 0.5 * (
      (2 * p1) +
      (-p0 + p2) * t +
      (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 +
      (-p0 + 3 * p1 - 3 * p2 + p3) * t3
    );
    const lo = Math.min(p1, p2);
    const hi = Math.max(p1, p2);
    return Math.max(lo, Math.min(hi, val));
  }

  function sampleGrid(grid, arr, lat, lon) {
    if (!grid || !arr || arr.length === 0) return null;
    const rows = grid.rows;
    const cols = grid.cols;
    const latSpan = grid.north - grid.south;
    if (latSpan <= 0) return null;

    const lonSpan = (typeof grid.lonSpan === "number" && grid.lonSpan > 0)
      ? grid.lonSpan
      : ((grid.east - grid.west) > 0 ? (grid.east - grid.west) : (grid.east - grid.west + 360));
    let dLon = ((lon - grid.west) % 360 + 360) % 360;
    if (lonSpan >= 359.5) {
      dLon = ((lon + 180) % 360 + 360) % 360;
    }

    const u = dLon / lonSpan;
    const v = (grid.north - lat) / latSpan;
    if (u < 0 || u > 1 || v < 0 || v > 1) return null;

    const fx = u * (cols - 1);
    const fy = v * (rows - 1);
    const c1 = Math.min(cols - 1, Math.floor(fx));
    const r1 = Math.min(rows - 1, Math.floor(fy));
    const tx = fx - c1;
    const ty = fy - r1;

    const clampR = (r) => Math.max(0, Math.min(rows - 1, r));
    const clampC = (c) => Math.max(0, Math.min(cols - 1, c));
    const at = (r, c) => arr[clampR(r) * cols + clampC(c)];

    const rVals = [0, 0, 0, 0];
    for (let j = -1; j <= 2; j++) {
      rVals[j + 1] = cubic1D(
        at(r1 + j, c1 - 1),
        at(r1 + j, c1),
        at(r1 + j, c1 + 1),
        at(r1 + j, c1 + 2),
        tx
      );
    }
    return cubic1D(rVals[0], rVals[1], rVals[2], rVals[3], ty);
  }

  function lerpColor(stops, val) {
    if (val <= stops[0][0]) return stops[0][1];
    for (let i = 1; i < stops.length; i++) {
      if (val <= stops[i][0]) {
        const t = (val - stops[i - 1][0]) / (stops[i][0] - stops[i - 1][0]);
        const a = stops[i - 1][1];
        const b = stops[i][1];
        return [
          Math.round(a[0] + (b[0] - a[0]) * t),
          Math.round(a[1] + (b[1] - a[1]) * t),
          Math.round(a[2] + (b[2] - a[2]) * t),
          Math.round(a[3] + (b[3] - a[3]) * t),
        ];
      }
    }
    return stops[stops.length - 1][1];
  }

  const TEMP_STOPS = [
    [-20, [59, 40, 178, 195]],
    [-5, [48, 130, 245, 190]],
    [5, [46, 204, 219, 175]],
    [15, [62, 206, 118, 175]],
    [24, [250, 204, 21, 185]],
    [32, [249, 115, 22, 195]],
    [42, [220, 38, 38, 210]],
  ];

  const PRECIP_STOPS = [
    [0.0, [76, 201, 240, 0]],
    [0.15, [76, 201, 240, 105]],
    [1.0, [58, 134, 255, 160]],
    [4.0, [255, 190, 11, 185]],
    [10.0, [251, 86, 7, 205]],
    [20.0, [217, 4, 41, 220]],
  ];

  const SNOW_STOPS = [
    [0.0, [186, 230, 253, 0]],
    [0.05, [186, 230, 253, 95]],
    [0.25, [96, 165, 250, 155]],
    [0.7, [129, 140, 248, 185]],
    [1.5, [192, 132, 252, 205]],
    [3.0, [232, 121, 249, 225]],
  ];

  const CLOUD_STOPS = [
    [0, [200, 215, 235, 0]],
    [25, [200, 215, 235, 50]],
    [60, [215, 225, 240, 130]],
    [100, [235, 240, 248, 205]],
  ];

  const WIND_BG_STOPS = [
    [0, [14, 165, 233, 25]],
    [3.5, [34, 197, 94, 70]],
    [7, [250, 204, 21, 110]],
    [12, [249, 115, 22, 145]],
    [18, [236, 72, 153, 180]],
  ];

  const GUST_STOPS = [
    [0, [14, 165, 233, 25]],
    [20, [34, 197, 94, 110]],
    [45, [250, 204, 21, 160]],
    [70, [249, 115, 22, 190]],
    [100, [236, 72, 153, 215]],
  ];

  const PRESSURE_STOPS = [
    [975, [109, 40, 217, 195]],
    [995, [59, 130, 246, 170]],
    [1010, [20, 184, 166, 145]],
    [1020, [132, 204, 22, 155]],
    [1030, [245, 158, 11, 175]],
    [1042, [220, 38, 38, 195]],
  ];

  const HUMIDITY_STOPS = [
    [10, [217, 119, 6, 160]],
    [35, [250, 204, 21, 145]],
    [60, [45, 212, 191, 150]],
    [80, [56, 189, 248, 175]],
    [100, [37, 99, 235, 200]],
  ];

  const UV_STOPS = [
    [0, [34, 197, 94, 0]],
    [1, [34, 197, 94, 105]],
    [3, [250, 204, 21, 155]],
    [6, [249, 115, 22, 185]],
    [8, [239, 68, 68, 200]],
    [11, [168, 85, 247, 215]],
  ];

  const AQI_STOPS = [
    [0, [34, 197, 94, 115]],
    [20, [132, 204, 22, 140]],
    [40, [250, 204, 21, 165]],
    [60, [249, 115, 22, 185]],
    [80, [239, 68, 68, 205]],
    [100, [147, 51, 234, 220]],
  ];

  const DUST_STOPS = [
    [0, [253, 224, 71, 0]],
    [15, [253, 224, 71, 95]],
    [50, [245, 158, 11, 155]],
    [120, [217, 119, 6, 190]],
    [250, [154, 52, 18, 215]],
  ];

  const POLLEN_STOPS = [
    [0, [134, 239, 172, 0]],
    [5, [134, 239, 172, 105]],
    [25, [250, 204, 21, 155]],
    [80, [249, 115, 22, 190]],
    [200, [220, 38, 38, 210]],
  ];

  function drawIsobarContours(grid, pressureArr) {
    const cell = 28;
    const cols = Math.ceil(state.width / cell);
    const rows = Math.ceil(state.height / cell);
    const vals = new Float32Array((rows + 1) * (cols + 1));

    let minP = 2000, maxP = 0;

    for (let r = 0; r <= rows; r++) {
      const sy = r * cell;
      for (let c = 0; c <= cols; c++) {
        const sx = c * cell;
        const ll = screenToLatLon(sx, sy);
        const v = sampleGrid(grid, pressureArr, ll.lat, ll.lon);
        const val = v !== null ? v : NaN;
        vals[r * (cols + 1) + c] = val;
        if (!Number.isNaN(val)) {
          if (val < minP) minP = val;
          if (val > maxP) maxP = val;
        }
      }
    }

    if (minP > maxP) return;

    const startLevel = Math.ceil(minP / 4) * 4;
    const endLevel = Math.floor(maxP / 4) * 4;

    heatCtx.save();
    heatCtx.strokeStyle = "rgba(255, 255, 255, 0.72)";
    heatCtx.lineWidth = 1.4;
    heatCtx.font = "600 11px system-ui, sans-serif";

    const interp = (a, b, lvl) => {
      const d = b - a;
      return Math.abs(d) < 1e-6 ? 0.5 : (lvl - a) / d;
    };

    for (let lvl = startLevel; lvl <= endLevel; lvl += 4) {
      let labelPlaced = false;
      heatCtx.beginPath();
      for (let r = 0; r < rows; r++) {
        for (let c = 0; c < cols; c++) {
          const tl = vals[r * (cols + 1) + c];
          const tr = vals[r * (cols + 1) + c + 1];
          const br = vals[(r + 1) * (cols + 1) + c + 1];
          const bl = vals[(r + 1) * (cols + 1) + c];
          if (Number.isNaN(tl) || Number.isNaN(tr) || Number.isNaN(br) || Number.isNaN(bl)) continue;

          const x0 = c * cell, y0 = r * cell;
          const pts = [];
          if ((tl < lvl) !== (tr < lvl)) pts.push([x0 + interp(tl, tr, lvl) * cell, y0]);
          if ((tr < lvl) !== (br < lvl)) pts.push([x0 + cell, y0 + interp(tr, br, lvl) * cell]);
          if ((bl < lvl) !== (br < lvl)) pts.push([x0 + interp(bl, br, lvl) * cell, y0 + cell]);
          if ((tl < lvl) !== (bl < lvl)) pts.push([x0, y0 + interp(tl, bl, lvl) * cell]);

          if (pts.length >= 2) {
            heatCtx.moveTo(pts[0][0], pts[0][1]);
            heatCtx.lineTo(pts[1][0], pts[1][1]);
            if (!labelPlaced && pts[0][0] > 90 && pts[0][0] < state.width - 90 && pts[0][1] > 110 && pts[0][1] < state.height - 110) {
              labelPlaced = true;
              const txt = String(lvl);
              heatCtx.fillStyle = "rgba(15, 23, 42, 0.72)";
              heatCtx.fillRect(pts[0][0] - 16, pts[0][1] - 8, 32, 15);
              heatCtx.fillStyle = "#ffffff";
              heatCtx.fillText(txt, pts[0][0] - 13, pts[0][1] + 3);
            }
          }
        }
      }
      heatCtx.stroke();
    }

    // Detect true synoptic High (H) and Low (L) pressure centers on the geographic grid
    // (strict interior local extrema only — never fake-pin H/L to a sloping viewport edge!)
    const gRows = grid.rows;
    const gCols = grid.cols;
    const latSpan = grid.north - grid.south;
    const lonSpan = (typeof grid.lonSpan === "number" && grid.lonSpan > 0)
      ? grid.lonSpan : (grid.east - grid.west);

    const centers = [];
    if (gRows >= 3 && gCols >= 3 && latSpan > 0 && lonSpan > 0) {
      const atG = (r, c) => pressureArr[r * gCols + c];
      for (let gr = 1; gr < gRows - 1; gr++) {
        for (let gc = 1; gc < gCols - 1; gc++) {
          const p = atG(gr, gc);
          if (!Number.isFinite(p)) continue;
          let isMax = true;
          let isMin = true;
          let nSum = 0;
          let nMin = 9999;
          let nMax = -9999;
          for (let dr = -1; dr <= 1; dr++) {
            for (let dc = -1; dc <= 1; dc++) {
              if (dr === 0 && dc === 0) continue;
              const nv = atG(gr + dr, gc + dc);
              if (!Number.isFinite(nv)) { isMax = false; isMin = false; continue; }
              if (nv >= p) isMax = false;
              if (nv <= p) isMin = false;
              nSum += nv;
              if (nv < nMin) nMin = nv;
              if (nv > nMax) nMax = nv;
            }
          }
          const nAvg = nSum / 8.0;
          if (!isMax && !isMin) continue;
          const prominence = isMax ? (p - nAvg) : (nAvg - p);
          if (prominence < 0.35) continue;

          // Sub-grid quadratic peak refinement to exact Earth (lat, lon)
          const pUp = atG(gr - 1, gc), pDn = atG(gr + 1, gc);
          const pLt = atG(gr, gc - 1), pRt = atG(gr, gc + 1);
          const denomR = (pUp - 2 * p + pDn);
          const denomC = (pLt - 2 * p + pRt);
          const offR = Math.abs(denomR) > 1e-4 ? Math.max(-0.5, Math.min(0.5, 0.5 * (pUp - pDn) / denomR)) : 0;
          const offC = Math.abs(denomC) > 1e-4 ? Math.max(-0.5, Math.min(0.5, 0.5 * (pLt - pRt) / denomC)) : 0;

          const lat = grid.north - ((gr + offR) / (gRows - 1)) * latSpan;
          const lon = wrapLon(grid.west + ((gc + offC) / (gCols - 1)) * lonSpan);
          const pos = latLonToScreen(lat, lon);
          if (pos.x < 70 || pos.x > state.width - 70 || pos.y < 115 || pos.y > state.height - 95) {
            continue;
          }
          centers.push({ type: isMax ? "H" : "L", p, x: pos.x, y: pos.y, prominence });
        }
      }
    }

    // Keep strongest well-separated synoptic centers (no overlapping H/L labels)
    centers.sort((a, b) => b.prominence - a.prominence);
    const drawn = [];
    for (let i = 0; i < centers.length && drawn.length < 4; i++) {
      const c = centers[i];
      let tooClose = false;
      for (let j = 0; j < drawn.length; j++) {
        const dx = c.x - drawn[j].x;
        const dy = c.y - drawn[j].y;
        if (dx * dx + dy * dy < 140 * 140) { tooClose = true; break; }
      }
      if (tooClose) continue;
      drawn.push(c);

      heatCtx.font = "800 22px system-ui, sans-serif";
      heatCtx.fillStyle = c.type === "H" ? "#38bdf8" : "#fb7185";
      heatCtx.strokeStyle = "rgba(15,23,42,0.85)";
      heatCtx.lineWidth = 3;
      heatCtx.strokeText(c.type, c.x - 8, c.y + 8);
      heatCtx.fillText(c.type, c.x - 8, c.y + 8);
      heatCtx.font = "600 11px system-ui, sans-serif";
      heatCtx.fillStyle = "#e2e8f0";
      heatCtx.fillText(Math.round(c.p) + " hPa", c.x - 22, c.y + 22);
    }
    heatCtx.restore();
  }

  function drawHeatmapLayer() {
    heatCtx.clearRect(0, 0, state.width, state.height);
    if (state.layerKind === "radar" || state.layerKind === "overlay") {
      return;
    }

    const activeGrid = state.layerKind === "aqGrid" ? state.aqGridData : state.gridData;
    if (!activeGrid || !activeGrid.frames || activeGrid.frames.length === 0) {
      return;
    }

    const mode = state.layerMode;
    const idx = Math.max(0, Math.min(activeGrid.frames.length - 1, state.forecastFrameIndex));
    const frame = activeGrid.frames[idx];
    const step = 6;
    const gw = Math.max(1, Math.ceil(state.width / step));
    const gh = Math.max(1, Math.ceil(state.height / step));

    const off = document.createElement("canvas");
    off.width = gw;
    off.height = gh;
    const octx = off.getContext("2d");
    const imgData = octx.createImageData(gw, gh);
    const data = imgData.data;

    for (let py = 0; py < gh; py++) {
      const sy = py * step + step * 0.5;
      for (let px = 0; px < gw; px++) {
        const sx = px * step + step * 0.5;
        const ll = screenToLatLon(sx, sy);
        let rgba = [0, 0, 0, 0];

        if (mode === "temp") {
          const val = sampleGrid(activeGrid, frame.tempC, ll.lat, ll.lon);
          if (val !== null) rgba = lerpColor(TEMP_STOPS, val);
        } else if (mode === "precip") {
          const val = sampleGrid(activeGrid, frame.precip, ll.lat, ll.lon);
          if (val !== null) rgba = lerpColor(PRECIP_STOPS, val);
        } else if (mode === "snow") {
          const val = sampleGrid(activeGrid, frame.snowfall, ll.lat, ll.lon);
          if (val !== null) rgba = lerpColor(SNOW_STOPS, val);
        } else if (mode === "clouds") {
          const val = sampleGrid(activeGrid, frame.cloud, ll.lat, ll.lon);
          if (val !== null) rgba = lerpColor(CLOUD_STOPS, val);
        } else if (mode === "gusts") {
          const val = sampleGrid(activeGrid, frame.gustKmh, ll.lat, ll.lon);
          if (val !== null) rgba = lerpColor(GUST_STOPS, val);
        } else if (mode === "pressure") {
          const val = sampleGrid(activeGrid, frame.pressure, ll.lat, ll.lon);
          if (val !== null) rgba = lerpColor(PRESSURE_STOPS, val);
        } else if (mode === "humidity") {
          const val = sampleGrid(activeGrid, frame.humidity, ll.lat, ll.lon);
          if (val !== null) rgba = lerpColor(HUMIDITY_STOPS, val);
        } else if (mode === "uv") {
          const val = sampleGrid(activeGrid, frame.uv, ll.lat, ll.lon);
          if (val !== null) rgba = lerpColor(UV_STOPS, val);
        } else if (mode === "aqi") {
          const val = sampleGrid(activeGrid, frame.aqi, ll.lat, ll.lon);
          if (val !== null) rgba = lerpColor(AQI_STOPS, val);
        } else if (mode === "dust") {
          const val = sampleGrid(activeGrid, frame.dust, ll.lat, ll.lon);
          if (val !== null) rgba = lerpColor(DUST_STOPS, val);
        } else if (mode === "pollen") {
          const val = sampleGrid(activeGrid, frame.pollen, ll.lat, ll.lon);
          if (val !== null) rgba = lerpColor(POLLEN_STOPS, val);
        } else if (mode === "wind") {
          const u = sampleGrid(activeGrid, frame.u, ll.lat, ll.lon);
          const v = sampleGrid(activeGrid, frame.v, ll.lat, ll.lon);
          if (u !== null && v !== null) {
            rgba = lerpColor(WIND_BG_STOPS, Math.hypot(u, v));
          }
        }

        const offIdx = (py * gw + px) * 4;
        data[offIdx] = rgba[0];
        data[offIdx + 1] = rgba[1];
        data[offIdx + 2] = rgba[2];
        data[offIdx + 3] = rgba[3];
      }
    }

    octx.putImageData(imgData, 0, 0);
    heatCtx.save();
    heatCtx.globalAlpha = state.overlayOpacity;
    heatCtx.imageSmoothingEnabled = true;
    heatCtx.drawImage(off, 0, 0, state.width, state.height);
    heatCtx.restore();

    if (mode === "pressure" && frame.pressure) {
      drawIsobarContours(activeGrid, frame.pressure);
    }
  }

  // Animated Wind Particle Engine
  const particles = [];
  function resetParticle(p) {
    p.x = Math.random() * state.width;
    p.y = Math.random() * state.height;
    p.age = Math.floor(Math.random() * 80);
    p.maxAge = 65 + Math.floor(Math.random() * 65);
  }
  for (let i = 0; i < PARTICLE_COUNT; i++) {
    const p = { x: 0, y: 0, age: 0, maxAge: 90 };
    resetParticle(p);
    particles.push(p);
  }

  function stepWindParticles() {
    if (state.layerMode !== "wind" || !state.gridData || !state.gridData.frames || state.gridData.frames.length === 0) {
      partCtx.clearRect(0, 0, state.width, state.height);
      return;
    }

    const idx = Math.max(0, Math.min(state.gridData.frames.length - 1, state.forecastFrameIndex));
    const frame = state.gridData.frames[idx];

    partCtx.save();
    partCtx.globalCompositeOperation = "destination-in";
    partCtx.fillStyle = "rgba(0, 0, 0, 0.91)";
    partCtx.fillRect(0, 0, state.width, state.height);
    partCtx.restore();

    partCtx.lineWidth = 1.45;
    partCtx.lineCap = "round";

    const speedFactor = 0.24;
    for (let i = 0; i < particles.length; i++) {
      const p = particles[i];
      p.age++;
      if (p.age > p.maxAge || p.x < 0 || p.x > state.width || p.y < 0 || p.y > state.height) {
        resetParticle(p);
        continue;
      }

      const ll = screenToLatLon(p.x, p.y);
      const u = sampleGrid(state.gridData, frame.u, ll.lat, ll.lon);
      const v = sampleGrid(state.gridData, frame.v, ll.lat, ll.lon);
      if (u === null || v === null) {
        resetParticle(p);
        continue;
      }

      const speed = Math.hypot(u, v);
      const nx = p.x + u * speedFactor;
      const ny = p.y - v * speedFactor;

      let strokeColor = "rgba(125, 211, 252, 0.85)";
      if (speed > 18) strokeColor = "rgba(244, 114, 182, 0.95)";
      else if (speed > 12) strokeColor = "rgba(251, 146, 60, 0.92)";
      else if (speed > 7) strokeColor = "rgba(250, 204, 21, 0.9)";
      else if (speed > 3.5) strokeColor = "rgba(74, 222, 128, 0.88)";

      partCtx.strokeStyle = strokeColor;
      partCtx.beginPath();
      partCtx.moveTo(p.x, p.y);
      partCtx.lineTo(nx, ny);
      partCtx.stroke();

      p.x = nx;
      p.y = ny;
    }
  }

  function drawCityBadge(x, y, name, tempShort, isActive) {
    const label = tempShort ? (name + "  " + tempShort) : name;
    if (isActive) {
      hudCtx.beginPath();
      hudCtx.arc(x, y, 11, 0, Math.PI * 2);
      hudCtx.fillStyle = "rgba(61, 174, 233, 0.34)";
      hudCtx.fill();

      hudCtx.beginPath();
      hudCtx.arc(x, y, 5.5, 0, Math.PI * 2);
      hudCtx.fillStyle = "#3daee9";
      hudCtx.fill();
      hudCtx.lineWidth = 2;
      hudCtx.strokeStyle = "#ffffff";
      hudCtx.stroke();
    } else {
      hudCtx.beginPath();
      hudCtx.arc(x, y, 4.5, 0, Math.PI * 2);
      hudCtx.fillStyle = "#14b8a6";
      hudCtx.fill();
      hudCtx.lineWidth = 1.8;
      hudCtx.strokeStyle = "#ffffff";
      hudCtx.stroke();
    }

    if (!label) return null;

    hudCtx.font = isActive ? "600 12px system-ui, sans-serif" : "500 11px system-ui, sans-serif";
    const nameW = hudCtx.measureText(name).width;
    const tempW = tempShort ? hudCtx.measureText("  " + tempShort).width : 0;
    const padX = isActive ? 14 : 12;
    const boxW = nameW + tempW + padX;
    const boxH = isActive ? 22 : 20;
    const rx = x + (isActive ? 14 : 10);
    const ry = y - boxH * 0.5;

    hudCtx.fillStyle = isActive
      ? (state.isDark ? "rgba(18, 22, 31, 0.88)" : "rgba(255, 255, 255, 0.92)")
      : (state.isDark ? "rgba(18, 24, 34, 0.78)" : "rgba(255, 255, 255, 0.84)");
    hudCtx.beginPath();
    hudCtx.roundRect(rx, ry, boxW, boxH, 6);
    hudCtx.fill();
    hudCtx.strokeStyle = isActive
      ? (state.isDark ? "rgba(61, 174, 233, 0.55)" : "rgba(61, 174, 233, 0.65)")
      : (state.isDark ? "rgba(255,255,255,0.16)" : "rgba(0,0,0,0.14)");
    hudCtx.lineWidth = 1;
    hudCtx.stroke();

    hudCtx.fillStyle = state.isDark ? "#f3f4f6" : "#111827";
    const textY = ry + (isActive ? 15 : 14);
    hudCtx.fillText(name, rx + padX * 0.5, textY);

    if (tempShort) {
      hudCtx.font = isActive ? "700 12px system-ui, sans-serif" : "700 11px system-ui, sans-serif";
      hudCtx.fillStyle = isActive ? "#38bdf8" : "#2dd4bf";
      hudCtx.fillText("  " + tempShort, rx + padX * 0.5 + nameW, textY);
    }

    return { x: rx, y: ry, w: boxW, h: boxH, cx: x, cy: y };
  }

  function findHitSavedCity(mx, my) {
    for (let i = state.savedCityHitboxes.length - 1; i >= 0; i--) {
      const h = state.savedCityHitboxes[i];
      if (Math.hypot(mx - h.cx, my - h.cy) <= 13) return h;
      if (mx >= h.x && mx <= h.x + h.w && my >= h.y && my <= h.y + h.h) return h;
    }
    return null;
  }

  function drawHudLayer() {
    hudCtx.clearRect(0, 0, state.width, state.height);
    state.savedCityHitboxes = [];

    // 1. Draw all non-active saved cities first
    let activeTempShort = "";
    const pins = Array.isArray(state.savedCities) ? state.savedCities : [];
    for (let i = 0; i < pins.length; i++) {
      const p = pins[i];
      if (!p || typeof p.lat !== "number" || typeof p.lon !== "number") continue;
      if (p.isActive) {
        activeTempShort = p.tempShort || "";
        continue;
      }
      const sp = latLonToScreen(p.lat, p.lon);
      if (sp.x < -120 || sp.x > state.width + 120 || sp.y < -40 || sp.y > state.height + 40) {
        continue;
      }
      const box = drawCityBadge(sp.x, sp.y, p.name || "", p.tempShort || "", false);
      if (box) {
        box.index = p.index;
        state.savedCityHitboxes.push(box);
      }
    }

    // 2. Draw active city marker on top
    const pos = latLonToScreen(state.cityLat, state.cityLon);
    if (pos.x >= -40 && pos.x <= state.width + 40 && pos.y >= -40 && pos.y <= state.height + 40) {
      drawCityBadge(pos.x, pos.y, state.cityName || "", activeTempShort, true);
    }

    // 3. Draw Pin & Inspect marker if active
    if (state.inspectPin) {
      const pin = latLonToScreen(state.inspectPin.lat, state.inspectPin.lon);
      if (pin.x >= -40 && pin.x <= state.width + 40 && pin.y >= -40 && pin.y <= state.height + 40) {
        hudCtx.beginPath();
        hudCtx.arc(pin.x, pin.y, 13, 0, Math.PI * 2);
        hudCtx.fillStyle = "rgba(249, 115, 22, 0.28)";
        hudCtx.fill();

        // Teardrop pin above the point
        hudCtx.beginPath();
        hudCtx.arc(pin.x, pin.y - 14, 8, Math.PI * 0.8, Math.PI * 2.2);
        hudCtx.lineTo(pin.x, pin.y);
        hudCtx.closePath();
        hudCtx.fillStyle = "#f97316";
        hudCtx.fill();
        hudCtx.lineWidth = 2;
        hudCtx.strokeStyle = "#ffffff";
        hudCtx.stroke();

        hudCtx.beginPath();
        hudCtx.arc(pin.x, pin.y - 14, 3, 0, Math.PI * 2);
        hudCtx.fillStyle = "#ffffff";
        hudCtx.fill();
      }
    }
  }

  function updateAttribution() {
    const parts = [state.basemapAttr];
    if (state.layerKind === "radar" || state.layerKind === "overlay") {
      if (state.radarAttr) parts.push(state.radarAttr);
      if (state.layerKind === "radar" && Date.now() < state.radarCooldownUntil) {
        parts.push("Rate-limit cooldown (retrying in ~60s)");
      }
    } else if (state.layerKind === "aqGrid") {
      parts.push("Air Quality / Dust / Pollen: Open-Meteo CAMS (CC-BY 4.0)");
    } else {
      parts.push("Forecast Grid: Open-Meteo (CC-BY 4.0)");
    }
    attrEl.textContent = parts.join(" • ");
    attrEl.className = state.isDark ? "" : "light";
  }

  function scheduleGridFetch(immediate) {
    if (!bridge || (state.layerKind !== "weatherGrid" && state.layerKind !== "aqGrid")) {
      return;
    }
    clearTimeout(gridFetchTimer);
    const delay = immediate ? 0 : 320;
    gridFetchTimer = setTimeout(() => {
      const isAq = (state.layerKind === "aqGrid");
      const b = getGridRequestBounds(isAq);
      const activeGrid = isAq ? state.aqGridData : state.gridData;
      // Skip redundant fetch if existing fixed-lattice grid already covers the viewport at this zoom
      if (!immediate && gridCoversViewport(activeGrid, b)) {
        return;
      }
      const cacheKey = (isAq ? "aq:" : "wx:") + b.north.toFixed(2) + "," + b.south.toFixed(2)
        + "," + b.east.toFixed(2) + "," + b.west.toFixed(2);
      if (!immediate) {
        const hit = gridCache.get(cacheKey);
        if (hit && Date.now() < hit.expiresAt) {
          if (isAq) {
            state.aqGridData = hit.grid;
          } else {
            state.gridData = hit.grid;
          }
          state.dirtyHeat = true;
          return;
        }
      }
      if (isAq) {
        bridge.requestAirQualityGrid(b.north, b.south, b.east, b.west);
      } else {
        bridge.requestGrid(b.north, b.south, b.east, b.west);
      }
    }, delay);
  }

  function markAllDirty() {
    state.dirtyBase = true;
    state.dirtyRadar = true;
    state.dirtyHeat = true;
    state.dirtyHud = true;
    partCtx.clearRect(0, 0, state.width, state.height);
  }

  function resizeCanvases() {
    state.width = window.innerWidth;
    state.height = window.innerHeight;
    state.dpr = Math.min(window.devicePixelRatio || 1, 2);

    const canvases = [baseCanvas, heatmapCanvas, radarCanvas, particleCanvas, hudCanvas];
    for (const c of canvases) {
      c.width = Math.floor(state.width * state.dpr);
      c.height = Math.floor(state.height * state.dpr);
      const ctx = c.getContext("2d");
      ctx.setTransform(state.dpr, 0, 0, state.dpr, 0, 0);
    }
    markAllDirty();
    scheduleGridFetch(false);
    scheduleWmsViewRefresh(false);
    scheduleProgressUpdate();
    clearTimeout(zoomSaveTimer);
    zoomSaveTimer = setTimeout(() => {
      if (bridge && bridge.reportZoomChanged) {
        bridge.reportZoomChanged(state.zoom);
      }
    }, 600);
  }

  function renderLoop() {
    if (state.dirtyBase) {
      state.dirtyBase = false;
      baseCtx.fillStyle = state.isDark ? "#12161f" : "#dde5ee";
      baseCtx.fillRect(0, 0, state.width, state.height);
      drawTileLayer(baseCtx, state.basemapTpl, 16, 1.0, false, () => {
        state.dirtyBase = true;
      }, true, false);
      if (state.basemapOverlayTpl) {
        drawTileLayer(baseCtx, state.basemapOverlayTpl, 16, 0.9, false, () => {
          state.dirtyBase = true;
        }, true, false);
      }
    }

    if (state.dirtyRadar) {
      state.dirtyRadar = false;
      const usesTileOverlay = (state.layerKind === "radar" || state.layerKind === "overlay");
      if (state.mapVisible && usesTileOverlay && state.radarTpl) {
        const extras = Array.isArray(state.radarExtraTpls) ? state.radarExtraTpls : [];
        const extraAlpha = Math.min(1.0, state.radarOpacity + 0.25);

        if (state.layerKind === "radar" && state.radarForecastKind === "advect" && state.radarForecastOffsetMinutes > 0) {
          drawAdvectedRadarFrame(radarCtx, state.radarForecastOffsetMinutes, state.radarOpacity, () => {
            state.dirtyRadar = true;
          });
        } else if (isSingleImageWmsTemplate(state.radarTpl)) {
          if (!state.wmsView) {
            state.wmsView = computeWmsView();
          }
          const view = state.wmsView;
          const onReady = () => { state.dirtyRadar = true; };
          const baseReady = drawSingleImageWmsLayer(null, state.radarTpl, view, state.radarOpacity, false, onReady);
          let extrasReady = true;
          for (let i = 0; i < extras.length; i++) {
            if (!drawSingleImageWmsLayer(null, extras[i], view, extraAlpha, false, onReady)) {
              extrasReady = false;
            }
          }
          const allReady = baseReady && extrasReady;
          if (allReady) {
            drawSingleImageWmsLayer(radarCtx, state.radarTpl, view, state.radarOpacity, true, onReady);
            for (let i = 0; i < extras.length; i++) {
              drawSingleImageWmsLayer(radarCtx, extras[i], view, extraAlpha, false, onReady);
            }
            state.lastReadyWms = { tpl: state.radarTpl, extraTpls: extras.slice(), view };
          } else if (state.lastReadyWms) {
            const prev = state.lastReadyWms;
            drawSingleImageWmsLayer(radarCtx, prev.tpl, prev.view, state.radarOpacity, true, () => {});
            for (let i = 0; i < prev.extraTpls.length; i++) {
              drawSingleImageWmsLayer(radarCtx, prev.extraTpls[i], prev.view, extraAlpha, false, () => {});
            }
          } else {
            drawSingleImageWmsLayer(radarCtx, state.radarTpl, view, state.radarOpacity, true, onReady);
            for (let i = 0; i < extras.length; i++) {
              drawSingleImageWmsLayer(radarCtx, extras[i], view, extraAlpha, false, onReady);
            }
          }
        } else {
          const ready = drawTileLayer(null, state.radarTpl, state.radarMaxZoom, state.radarOpacity, false, () => {
            state.dirtyRadar = true;
          }, false, true);
          let extrasReady = true;
          for (let i = 0; i < extras.length; i++) {
            if (!drawTileLayer(null, extras[i], state.radarMaxZoom, 1.0, false, () => {
              state.dirtyRadar = true;
            }, false, true)) {
              extrasReady = false;
            }
          }
          const allReady = ready && extrasReady;
          const switchingFrame = Boolean(state.lastReadyRadarTpl) && state.lastReadyRadarTpl !== state.radarTpl;
          if (allReady || !switchingFrame) {
            drawTileLayer(radarCtx, state.radarTpl, state.radarMaxZoom, state.radarOpacity, true, () => {
              state.dirtyRadar = true;
            }, false, true);
            for (let i = 0; i < extras.length; i++) {
              drawTileLayer(radarCtx, extras[i], state.radarMaxZoom, extraAlpha, false, () => {
                state.dirtyRadar = true;
              }, false, true);
            }
            if (allReady) {
              state.lastReadyRadarTpl = state.radarTpl;
              state.lastReadyExtraTpls = extras.slice();
            }
          } else {
            drawTileLayer(radarCtx, state.lastReadyRadarTpl, state.radarMaxZoom, state.radarOpacity, true, () => {}, false, true);
            const prevExtras = Array.isArray(state.lastReadyExtraTpls) ? state.lastReadyExtraTpls : [];
            for (let i = 0; i < prevExtras.length; i++) {
              drawTileLayer(radarCtx, prevExtras[i], state.radarMaxZoom, extraAlpha, false, () => {}, false, true);
            }
          }
        }
      } else if (!state.mapVisible) {
        // Skip fetching while hidden
      } else {
        radarCtx.clearRect(0, 0, state.width, state.height);
        state.lastReadyRadarTpl = "";
        state.lastReadyExtraTpls = [];
        state.lastReadyWms = null;
      }
    }

    if (state.dirtyHeat) {
      state.dirtyHeat = false;
      drawHeatmapLayer();
    }

    if (state.dirtyHud) {
      state.dirtyHud = false;
      drawHudLayer();
    }

    if (state.layerMode === "wind") {
      stepWindParticles();
    }

    requestAnimationFrame(renderLoop);
  }

  // Pan / Zoom / Click-to-Inspect interactions
  let dragging = false;
  let lastX = 0;
  let lastY = 0;
  let downX = 0;
  let downY = 0;
  let clickInspectTimer = null;

  container.addEventListener("mousedown", (e) => {
    if (e.button !== 0) return;
    dragging = true;
    lastX = e.clientX;
    lastY = e.clientY;
    downX = e.clientX;
    downY = e.clientY;
    container.classList.add("dragging");
  });

  window.addEventListener("mousemove", (e) => {
    if (!dragging) {
      const hit = findHitSavedCity(e.clientX, e.clientY);
      container.style.cursor = hit ? "pointer" : "";
      return;
    }
    const dx = e.clientX - lastX;
    const dy = e.clientY - lastY;
    lastX = e.clientX;
    lastY = e.clientY;
    const c = latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const next = worldToLatLon(c.x - dx, c.y - dy, state.zoom);
    state.centerLat = next.lat;
    state.centerLon = next.lon;
    markAllDirty();
  });

  window.addEventListener("mouseup", (e) => {
    if (!dragging) return;
    dragging = false;
    container.classList.remove("dragging");
    const moved = Math.hypot(e.clientX - downX, e.clientY - downY);
    if (moved < 5 && e.button === 0 && e.detail <= 1) {
      const hit = findHitSavedCity(e.clientX, e.clientY);
      if (hit && typeof hit.index === "number") {
        clearTimeout(clickInspectTimer);
        if (bridge && bridge.reportSavedCityClicked) {
          bridge.reportSavedCityClicked(hit.index);
        }
        return;
      }
      const clickX = e.clientX;
      const clickY = e.clientY;
      clearTimeout(clickInspectTimer);
      clickInspectTimer = setTimeout(() => {
        const ll = screenToLatLon(clickX, clickY);
        state.inspectPin = { lat: ll.lat, lon: ll.lon };
        state.dirtyHud = true;
        if (bridge && bridge.reportMapClicked) {
          bridge.reportMapClicked(ll.lat, ll.lon);
        }
      }, 210);
      return;
    }
    scheduleGridFetch(false);
    scheduleWmsViewRefresh(false);
    scheduleProgressUpdate();
  });

  function zoomAround(delta, sx, sy) {
    const nextZoom = Math.max(state.minZoom, Math.min(state.maxZoom, state.zoom + delta));
    if (Math.abs(nextZoom - state.zoom) < 0.001) return;
    const anchor = screenToLatLon(sx, sy);
    state.zoom = nextZoom;
    const newAnchor = latLonToWorld(anchor.lat, anchor.lon, state.zoom);
    const nextCenter = worldToLatLon(
      newAnchor.x - (sx - state.width * 0.5),
      newAnchor.y - (sy - state.height * 0.5),
      state.zoom
    );
    state.centerLat = nextCenter.lat;
    state.centerLon = nextCenter.lon;
    markAllDirty();
    scheduleGridFetch(false);
    scheduleWmsViewRefresh(false);
    scheduleProgressUpdate();
    clearTimeout(zoomSaveTimer);
    zoomSaveTimer = setTimeout(() => {
      if (bridge && bridge.reportZoomChanged) {
        bridge.reportZoomChanged(state.zoom);
      }
    }, 600);
  }

  container.addEventListener("wheel", (e) => {
    e.preventDefault();
    const delta = e.deltaY < 0 ? 0.65 : -0.65;
    zoomAround(delta, e.clientX, e.clientY);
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
    updateAttribution();
    markAllDirty();
    scheduleProgressUpdate();
  }

  function initWebChannel() {
    if (typeof QWebChannel === "undefined" || typeof qt === "undefined") {
      resizeCanvases();
      renderLoop();
      return;
    }

    new QWebChannel(qt.webChannelTransport, (channel) => {
      bridge = channel.objects.mapBridge;
      state.centerLat = bridge.cityLat;
      state.centerLon = bridge.cityLon;
      if (Array.isArray(bridge.savedCityPins)) {
        state.savedCities = bridge.savedCityPins;
      }
      if (typeof bridge.initialZoom === "number" && Number.isFinite(bridge.initialZoom)) {
        state.zoom = Math.max(state.minZoom, Math.min(state.maxZoom, bridge.initialZoom));
      }
      applyConfig(bridge);

      bridge.savedCitiesUpdated.connect((pins) => {
        state.savedCities = Array.isArray(pins) ? pins : [];
        state.dirtyHud = true;
      });

      bridge.cityChanged.connect((lat, lon, name) => {
        state.cityLat = lat;
        state.cityLon = lon;
        state.cityName = name;
        state.centerLat = lat;
        state.centerLon = lon;
        state.inspectPin = null;
        state.gridData = null;
        state.aqGridData = null;
        state.lastReadyRadarTpl = "";
        state.lastReadyExtraTpls = [];
        state.wmsView = null;
        state.lastReadyWms = null;
        markAllDirty();
        scheduleGridFetch(true);
        scheduleWmsViewRefresh(true);
      });

      bridge.visualConfigChanged.connect((cfg) => {
        const prevMode = state.layerMode;
        const prevKind = state.layerKind;
        const prevAttr = state.radarAttr;
        applyConfig(cfg || bridge);
        if (prevMode !== state.layerMode || prevAttr !== state.radarAttr) {
          state.lastReadyRadarTpl = "";
          state.lastReadyExtraTpls = [];
          state.wmsView = null;
          state.lastReadyWms = null;
          state.radarCooldownUntil = 0;
          state.radarConsecutiveErrors = 0;
        }
        if (state.layerKind === "weatherGrid" && (prevKind !== "weatherGrid" || !state.gridData)) {
          scheduleGridFetch(true);
        } else if (state.layerKind === "aqGrid" && (prevKind !== "aqGrid" || !state.aqGridData)) {
          scheduleGridFetch(true);
        }
      });

      bridge.radarFrameChanged.connect((tpl, extraTpls, maxZ, opacity, attr, forecastKind, forecastOffsetMinutes) => {
        if (state.radarAttr !== attr && !forecastKind && !state.radarForecastKind) {
          state.radarCooldownUntil = 0;
          state.radarConsecutiveErrors = 0;
          state.lastReadyRadarTpl = "";
          state.lastReadyExtraTpls = [];
          state.wmsView = null;
          state.lastReadyWms = null;
        }
        state.radarTpl = tpl;
        state.radarExtraTpls = Array.isArray(extraTpls) ? extraTpls : [];
        state.radarMaxZoom = maxZ;
        state.radarOpacity = opacity;
        state.radarAttr = attr;
        state.radarForecastKind = forecastKind || "";
        state.radarForecastOffsetMinutes = forecastOffsetMinutes || 0;
        updateAttribution();
        state.dirtyRadar = true;
      });

      bridge.forecastFrameChanged.connect((idx) => {
        state.forecastFrameIndex = idx;
        state.dirtyHeat = true;
      });

      bridge.gridPayloadReceived.connect((grid) => {
        state.gridData = grid;
        if (grid && typeof grid.north === "number") {
          const k = "wx:" + grid.north.toFixed(2) + "," + grid.south.toFixed(2)
            + "," + grid.east.toFixed(2) + "," + grid.west.toFixed(2);
          gridCache.set(k, { grid, expiresAt: Date.now() + GRID_TTL_MS });
        }
        state.dirtyHeat = true;
      });

      bridge.aqGridPayloadReceived.connect((grid) => {
        state.aqGridData = grid;
        if (grid && typeof grid.north === "number") {
          const k = "aq:" + grid.north.toFixed(2) + "," + grid.south.toFixed(2)
            + "," + grid.east.toFixed(2) + "," + grid.west.toFixed(2);
          gridCache.set(k, { grid, expiresAt: Date.now() + GRID_TTL_MS });
        }
        state.dirtyHeat = true;
      });

      bridge.zoomStepRequested.connect((delta) => {
        zoomAround(delta, state.width * 0.5, state.height * 0.5);
      });

      bridge.recenterRequested.connect(() => {
        state.centerLat = state.cityLat;
        state.centerLon = state.cityLon;
        state.wmsView = null;
        markAllDirty();
        scheduleGridFetch(true);
        scheduleWmsViewRefresh(true);
      });

      bridge.gridRefreshRequested.connect(() => {
        if (state.layerKind === "weatherGrid" || state.layerKind === "aqGrid") {
          scheduleGridFetch(true);
        }
      });

      bridge.clearInspectPinRequested.connect(() => {
        state.inspectPin = null;
        state.dirtyHud = true;
      });

      resizeCanvases();
      if (state.layerKind === "weatherGrid" || state.layerKind === "aqGrid") {
        scheduleGridFetch(true);
      }
      renderLoop();
    });
  }

  initWebChannel();
})();
