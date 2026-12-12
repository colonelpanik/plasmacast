(function () {
  "use strict";

  const M = (window.PlasmaCastMap = window.PlasmaCastMap || {});

  M.TILE_SIZE = 256;
  M.MAX_LAT = 85.05112878;
  M.ORIGIN_SHIFT = 20037508.342789244;
  M.WORLD_SPAN = 2 * M.ORIGIN_SHIFT;
  M.PARTICLE_COUNT = 1600;
  M.MAX_CACHE = 3000;
  M.GRID_TTL_MS = 20 * 60 * 1000;
  M.STEERING_TTL_MS = 30 * 60 * 1000;
  M.USE_PERSISTENT_TILE_SCHEME = (window.location && window.location.protocol === "qrc:");

  M.container = document.getElementById("mapContainer");
  M.baseCanvas = document.getElementById("baseCanvas");
  M.heatmapCanvas = document.getElementById("heatmapCanvas");
  M.radarCanvas = document.getElementById("radarCanvas");
  M.particleCanvas = document.getElementById("particleCanvas");
  M.hudCanvas = document.getElementById("hudCanvas");

  M.baseCtx = M.baseCanvas.getContext("2d");
  M.heatCtx = M.heatmapCanvas.getContext("2d");
  M.radarCtx = M.radarCanvas.getContext("2d");
  M.partCtx = M.particleCanvas.getContext("2d");
  M.hudCtx = M.hudCanvas.getContext("2d");

  M.tileScratchCanvas = document.createElement("canvas");
  M.tileScratchCtx = M.tileScratchCanvas.getContext("2d");

  // Offscreen canvases for smooth ~180ms frame playback crossfades
  M.radarPrevCanvas = document.createElement("canvas");
  M.radarPrevCtx = M.radarPrevCanvas.getContext("2d");
  M.radarNextCanvas = document.createElement("canvas");
  M.radarNextCtx = M.radarNextCanvas.getContext("2d");

  const prefersReducedMotion = Boolean(
    window.matchMedia && window.matchMedia("(prefers-reduced-motion: reduce)").matches
  );

  M.state = {
    width: window.innerWidth,
    height: window.innerHeight,
    dpr: Math.min(window.devicePixelRatio || 1, 2),
    centerLat: 40.71427,
    centerLon: -74.00597,
    zoom: 6.0,
    targetZoom: 6.0,
    zoomAnchor: null, // { lat, lon, sx, sy }
    panVx: 0,
    panVy: 0,
    minZoom: 2.0,
    maxZoom: 13.0,
    cityLat: 40.71427,
    cityLon: -74.00597,
    cityName: "New York",
    isDark: true,
    isImperial: false,
    reducedMotion: prefersReducedMotion,
    basemapTpl: "https://server.arcgisonline.com/ArcGIS/rest/services/Canvas/World_Dark_Gray_Base/MapServer/tile/{z}/{y}/{x}",
    basemapOverlayTpl: "https://server.arcgisonline.com/ArcGIS/rest/services/Canvas/World_Dark_Gray_Reference/MapServer/tile/{z}/{y}/{x}",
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
    radarNwpTpl: "",
    radarNwpNextTpl: "",
    radarNwpHourFrac: 0.0,
    radarNwpMaxZoom: 6,
    steeringWindGrid: null,
    steeringWindFetchedAt: 0,
    fadeActive: false,
    fadeStartMs: 0,
    fadeDurationMs: 180,
    overlayOpacity: 0.76,
    forecastFrameIndex: 0,
    animFrames: [],
    animPlaying: false,
    lastReportedLoaded: -1,
    lastReportedTotal: -1,
    gridData: null,
    aqGridData: null,
    inspectPin: null,
    hoverReadout: null, // { x, y, text }
    savedCities: [],
    savedCityHitboxes: [],
    dirtyBase: true,
    dirtyRadar: true,
    dirtyHeat: true,
    dirtyHud: true,
  };

  M.bridge = null;
  M.tileCache = new Map();
  M.gridCache = new Map();

  M.markAllDirty = function () {
    M.state.dirtyBase = true;
    M.state.dirtyRadar = true;
    M.state.dirtyHeat = true;
    M.state.dirtyHud = true;
    M.state.fadeActive = false;
    M.partCtx.clearRect(0, 0, M.state.width, M.state.height);
  };
})();
