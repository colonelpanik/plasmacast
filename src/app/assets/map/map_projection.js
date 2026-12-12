(function () {
  "use strict";

  const M = window.PlasmaCastMap;
  const { state, TILE_SIZE, MAX_LAT, ORIGIN_SHIFT, WORLD_SPAN } = M;

  M.clampLat = function (lat) {
    return Math.max(-MAX_LAT, Math.min(MAX_LAT, lat));
  };

  M.wrapLon = function (lon) {
    return ((lon + 180) % 360 + 360) % 360 - 180;
  };

  M.latLonToWorld = function (lat, lon, zoom) {
    const scale = TILE_SIZE * Math.pow(2, zoom);
    const x = ((M.wrapLon(lon) + 180) / 360) * scale;
    const sinLat = Math.sin((M.clampLat(lat) * Math.PI) / 180);
    const y = (0.5 - Math.log((1 + sinLat) / (1 - sinLat)) / (4 * Math.PI)) * scale;
    return { x, y };
  };

  M.worldToLatLon = function (px, py, zoom) {
    const scale = TILE_SIZE * Math.pow(2, zoom);
    const lon = M.wrapLon((px / scale) * 360 - 180);
    const cy = Math.max(0, Math.min(scale, py));
    const n = Math.PI - (2 * Math.PI * cy) / scale;
    const lat = M.clampLat((Math.atan(Math.sinh(n)) * 180) / Math.PI);
    return { lat, lon };
  };

  M.screenToLatLon = function (sx, sy) {
    const c = M.latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    return M.worldToLatLon(c.x + (sx - state.width * 0.5), c.y + (sy - state.height * 0.5), state.zoom);
  };

  M.latLonToScreen = function (lat, lon) {
    const c = M.latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const p = M.latLonToWorld(lat, lon, state.zoom);
    return {
      x: state.width * 0.5 + (p.x - c.x),
      y: state.height * 0.5 + (p.y - c.y),
    };
  };

  function snapGridStep(rawSpan, intervals) {
    const target = rawSpan / Math.max(1, intervals);
    const niceSteps = [0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0];
    for (let i = 0; i < niceSteps.length; i++) {
      if (niceSteps[i] >= target) return niceSteps[i];
    }
    return 32.0;
  }

  M.getGridRequestBounds = function (isAq) {
    const rows = isAq ? 7 : 12;
    const cols = isAq ? 9 : 14;
    const c = M.latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const scale = TILE_SIZE * Math.pow(2, state.zoom);
    const halfH = state.height * 0.5;
    const tl = M.worldToLatLon(c.x, Math.max(0, c.y - halfH), state.zoom);
    const br = M.worldToLatLon(c.x, Math.min(scale, c.y + halfH), state.zoom);

    const rawLatSpan = Math.max(0.5, tl.lat - br.lat);
    const rawLonSpan = Math.max(0.5, (state.width / scale) * 360.0);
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
  };

  M.gridCoversViewport = function (grid, targetBounds) {
    if (!grid || !grid.frames || grid.frames.length === 0) return false;
    const curLatStep = (grid.north - grid.south) / Math.max(1, grid.rows - 1);
    const curLonSpan = (typeof grid.lonSpan === "number" && grid.lonSpan > 0)
      ? grid.lonSpan : (grid.east - grid.west);
    const curLonStep = curLonSpan / Math.max(1, grid.cols - 1);

    if ((curLatStep > targetBounds.latStep * 1.9 && curLatStep > 0.26)
        || (curLonStep > targetBounds.lonStep * 1.9 && curLonStep > 0.26)) {
      return false;
    }

    const c = M.latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const scale = TILE_SIZE * Math.pow(2, state.zoom);
    const halfH = state.height * 0.5;
    const tl = M.worldToLatLon(c.x, Math.max(0, c.y - halfH), state.zoom);
    const br = M.worldToLatLon(c.x, Math.min(scale, c.y + halfH), state.zoom);
    const visNorth = Math.min(75.5, tl.lat);
    const visSouth = Math.max(-75.5, br.lat);
    if (visNorth > grid.north || visSouth < grid.south) return false;

    const rawLonSpan = (state.width / scale) * 360.0;
    if (curLonSpan >= 359.0) return true;
    const dCenter = ((state.centerLon - grid.west) % 360 + 360) % 360;
    return (dCenter - rawLonSpan * 0.5) >= 0 && (dCenter + rawLonSpan * 0.5) <= curLonSpan;
  };

  M.tileToBbox3857 = function (z, x, y) {
    const tileSpan = WORLD_SPAN / Math.pow(2, z);
    const minX = -ORIGIN_SHIFT + x * tileSpan;
    const maxX = minX + tileSpan;
    const maxY = ORIGIN_SHIFT - y * tileSpan;
    const minY = maxY - tileSpan;
    return minX.toFixed(3) + "," + minY.toFixed(3) + "," + maxX.toFixed(3) + "," + maxY.toFixed(3);
  };

  M.isSingleImageWmsTemplate = function (tpl) {
    return typeof tpl === "string"
      && tpl.indexOf("{bbox3857}") !== -1
      && tpl.indexOf("{width}") !== -1
      && tpl.indexOf("{height}") !== -1;
  };

  M.computeWmsView = function () {
    if (state.width <= 0 || state.height <= 0) return null;
    const scale = TILE_SIZE * Math.pow(2, state.zoom);
    const mpp = WORLD_SPAN / scale;
    const c = M.latLonToWorld(state.centerLat, state.centerLon, state.zoom);

    const padX = Math.round(state.width * 0.22);
    const padY = Math.round(state.height * 0.22);
    const leftPx = c.x - state.width * 0.5 - padX;
    const rightPx = c.x + state.width * 0.5 + padX;
    const topPx = c.y - state.height * 0.5 - padY;
    const bottomPx = c.y + state.height * 0.5 + padY;

    let minX = Math.max(-ORIGIN_SHIFT, Math.min(ORIGIN_SHIFT, -ORIGIN_SHIFT + (leftPx / scale) * WORLD_SPAN));
    let maxX = Math.max(-ORIGIN_SHIFT, Math.min(ORIGIN_SHIFT, -ORIGIN_SHIFT + (rightPx / scale) * WORLD_SPAN));
    let maxY = Math.max(-ORIGIN_SHIFT, Math.min(ORIGIN_SHIFT, ORIGIN_SHIFT - (topPx / scale) * WORLD_SPAN));
    let minY = Math.max(-ORIGIN_SHIFT, Math.min(ORIGIN_SHIFT, ORIGIN_SHIFT - (bottomPx / scale) * WORLD_SPAN));

    if (maxX - minX < 100.0 || maxY - minY < 100.0) {
      minX = -ORIGIN_SHIFT;
      maxX = ORIGIN_SHIFT;
      minY = -ORIGIN_SHIFT;
      maxY = ORIGIN_SHIFT;
    }

    const rawW = (maxX - minX) / mpp;
    const rawH = (maxY - minY) / mpp;
    const fit = Math.min(1.0, 1280 / Math.max(1.0, rawW, rawH));
    const reqW = Math.max(64, Math.round(rawW * fit));
    const reqH = Math.max(64, Math.round(rawH * fit));
    const bbox = minX.toFixed(1) + "," + minY.toFixed(1) + "," + maxX.toFixed(1) + "," + maxY.toFixed(1);

    return { minX, minY, maxX, maxY, reqW, reqH, zoom: state.zoom, bbox };
  };

  M.wmsViewCoversViewport = function (view) {
    if (!view || state.width <= 0 || state.height <= 0) return false;
    if (Math.abs(state.zoom - view.zoom) >= 0.35) return false;
    const scale = TILE_SIZE * Math.pow(2, state.zoom);
    const c = M.latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const visMinX = Math.max(-ORIGIN_SHIFT, -ORIGIN_SHIFT + ((c.x - state.width * 0.5) / scale) * WORLD_SPAN);
    const visMaxX = Math.min(ORIGIN_SHIFT, -ORIGIN_SHIFT + ((c.x + state.width * 0.5) / scale) * WORLD_SPAN);
    const visMaxY = Math.min(ORIGIN_SHIFT, ORIGIN_SHIFT - ((c.y - state.height * 0.5) / scale) * WORLD_SPAN);
    const visMinY = Math.max(-ORIGIN_SHIFT, ORIGIN_SHIFT - ((c.y + state.height * 0.5) / scale) * WORLD_SPAN);
    return visMinX >= view.minX && visMaxX <= view.maxX && visMinY >= view.minY && visMaxY <= view.maxY;
  };
})();
