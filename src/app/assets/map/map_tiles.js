(function () {
  "use strict";

  const M = window.PlasmaCastMap;
  const { state, tileCache, tileScratchCanvas, tileScratchCtx, TILE_SIZE, ORIGIN_SHIFT, WORLD_SPAN, MAX_CACHE, USE_PERSISTENT_TILE_SCHEME } = M;

  let wmsFetchTimer = null;
  let progressTimer = null;

  function encodeBase64Url(str) {
    const bytes = new TextEncoder().encode(str);
    let bin = "";
    for (let i = 0; i < bytes.length; i++) {
      bin += String.fromCharCode(bytes[i]);
    }
    return btoa(bin).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/g, "");
  }

  function toFetchSrc(rawUrl) {
    return USE_PERSISTENT_TILE_SCHEME ? ("plasmacast-tile://fetch/" + encodeBase64Url(rawUrl)) : rawUrl;
  }

  // Exact per-provider disk/RAM TTLs are enforced by C++ TileCache;
  // JS keeps a lightweight memory TTL (60m basemaps, 15m overlays).
  function memoryTtlMs(isRadar) {
    return isRadar ? (15 * 60 * 1000) : (60 * 60 * 1000);
  }

  M.resolveWmsUrl = function (tpl, view) {
    return tpl
      .replace("{bbox3857}", view.bbox)
      .replace("{width}", String(view.reqW))
      .replace("{height}", String(view.reqH));
  };

  M.resolveTileUrl = function (tpl, z, x, y) {
    const sub = String.fromCharCode(97 + ((x + y) & 3));
    let url = tpl
      .replace("{s}", sub)
      .replace("{z}", String(z))
      .replace("{x}", String(x))
      .replace("{y}", String(y));
    if (url.indexOf("{bbox3857}") !== -1) {
      url = url.replace("{bbox3857}", M.tileToBbox3857(z, x, y));
    }
    return url;
  };

  function getCachedEntryNoFetch(url) {
    const entry = tileCache.get(url);
    if (!entry) return null;
    if (entry.expiresAt && Date.now() > entry.expiresAt) {
      tileCache.delete(url);
      return null;
    }
    if (entry.loaded && entry.img && entry.img.naturalWidth > 0) {
      tileCache.delete(url);
      tileCache.set(url, entry);
      return entry;
    }
    return null;
  }

  M.getTileImage = function (url, onReady, isRadar) {
    const now = Date.now();
    let entry = tileCache.get(url);
    if (entry) {
      if (entry.expiresAt && now > entry.expiresAt) {
        tileCache.delete(url);
      } else {
        tileCache.delete(url);
        tileCache.set(url, entry);
        return entry;
      }
    }
    if (isRadar && now < state.radarCooldownUntil) {
      return { img: null, loaded: false, failed: true, expiresAt: now + 5000 };
    }
    while (tileCache.size >= MAX_CACHE) {
      tileCache.delete(tileCache.keys().next().value);
    }
    const img = new Image();
    const ttl = memoryTtlMs(!!isRadar);
    entry = { img, loaded: false, failed: false, expiresAt: now + ttl };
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
      entry.expiresAt = Date.now() + ttl;
      if (isRadar) {
        state.radarConsecutiveErrors = 0;
        M.scheduleProgressUpdate();
      }
      if (onReady) onReady();
    };
    img.onerror = () => {
      cleanupBlob();
      entry.failed = true;
      entry.expiresAt = Date.now() + 30000;
      if (isRadar) M.scheduleProgressUpdate();
      if (isRadar && state.layerKind === "radar") {
        state.radarConsecutiveErrors++;
        if (state.radarConsecutiveErrors >= 3) {
          state.radarCooldownUntil = Date.now() + 65000;
          if (M.bridge && M.bridge.reportRadarRateLimit) {
            M.bridge.reportRadarRateLimit(65);
          }
        }
      }
      setTimeout(() => {
        if (tileCache.get(url) === entry) {
          tileCache.delete(url);
          if (isRadar && Date.now() >= state.radarCooldownUntil) {
            state.radarConsecutiveErrors = 0;
            state.dirtyRadar = true;
            M.scheduleProgressUpdate();
          }
        }
      }, 30000);
    };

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
        .catch(() => img.onerror());
    } else {
      if (isRadar) img.crossOrigin = "anonymous";
      img.src = toFetchSrc(url);
    }
    return entry;
  };

  M.scheduleWmsViewRefresh = function (immediate) {
    if (!M.isSingleImageWmsTemplate(state.radarTpl)) return;
    clearTimeout(wmsFetchTimer);
    if (immediate) {
      state.wmsView = M.computeWmsView();
      state.dirtyRadar = true;
      M.scheduleProgressUpdate();
      return;
    }
    if (M.wmsViewCoversViewport(state.wmsView)) return;
    wmsFetchTimer = setTimeout(() => {
      state.wmsView = M.computeWmsView();
      state.dirtyRadar = true;
      M.scheduleProgressUpdate();
    }, 200);
  };

  M.drawSingleImageWmsLayer = function (ctx, tpl, view, opacity, clearFirst, onReady, blurPx) {
    if (!tpl || !view) {
      if (clearFirst && ctx) ctx.clearRect(0, 0, state.width, state.height);
      return true;
    }
    const url = M.resolveWmsUrl(tpl, view);
    const entry = M.getTileImage(url, onReady, true);
    if (clearFirst && ctx) ctx.clearRect(0, 0, state.width, state.height);
    if (entry.loaded && entry.img && entry.img.naturalWidth > 0) {
      if (ctx) {
        const scale = TILE_SIZE * Math.pow(2, state.zoom);
        const c = M.latLonToWorld(state.centerLat, state.centerLon, state.zoom);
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
        if (blurPx && blurPx > 0) {
          ctx.filter = "blur(" + blurPx + "px)";
        }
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
  };

  function getVisibleTileCoords(maxNativeZoom) {
    const tileZ = Math.max(1, Math.min(18, Math.floor(state.zoom)));
    const drawSize = TILE_SIZE * Math.pow(2, state.zoom - tileZ);
    const numTiles = 1 << tileZ;
    const c = M.latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const minX = Math.floor((c.x - state.width * 0.5) / drawSize);
    const maxX = Math.floor((c.x + state.width * 0.5) / drawSize);
    const minY = Math.max(0, Math.floor((c.y - state.height * 0.5) / drawSize));
    const maxY = Math.min(numTiles - 1, Math.floor((c.y + state.height * 0.5) / drawSize));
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

  function isFrameFullyCached(frame, coords) {
    if (!frame || !frame.tileUrlTemplate) return true;
    if (frame.forecastKind === "advect" || frame.forecastKind === "blend") {
      const anchors = M.getOpticalFlowAnchorFrames();
      let ok = true;
      if (anchors && Array.isArray(anchors.frames)) {
        for (let i = 0; i < anchors.frames.length; i++) {
          if (!isFrameFullyCached(anchors.frames[i], coords)) ok = false;
        }
      }
      if (frame.forecastKind === "blend" && frame.nwpTileUrlTemplate) {
        const nwpCoords = getVisibleTileCoords(frame.nwpMaxNativeZoom || 6);
        const nwpTpls = [frame.nwpTileUrlTemplate];
        if (frame.nwpNextTileUrlTemplate && frame.nwpNextTileUrlTemplate !== frame.nwpTileUrlTemplate && (frame.nwpHourFraction || 0) > 0.03) {
          nwpTpls.push(frame.nwpNextTileUrlTemplate);
        }
        for (let t = 0; t < nwpTpls.length; t++) {
          for (let k = 0; k < nwpCoords.length; k++) {
            const entry = tileCache.get(M.resolveTileUrl(nwpTpls[t], nwpCoords[k][0], nwpCoords[k][1], nwpCoords[k][2]));
            if (!entry || (!entry.loaded && !entry.failed)) ok = false;
          }
        }
      }
      return ok;
    }
    const tpls = [frame.tileUrlTemplate];
    if (Array.isArray(frame.extraTileUrlTemplates)) {
      for (let i = 0; i < frame.extraTileUrlTemplates.length; i++) {
        if (frame.extraTileUrlTemplates[i]) tpls.push(frame.extraTileUrlTemplates[i]);
      }
    }
    if (M.isSingleImageWmsTemplate(frame.tileUrlTemplate)) {
      const view = state.wmsView || M.computeWmsView();
      if (!view) return true;
      for (let t = 0; t < tpls.length; t++) {
        const entry = tileCache.get(M.resolveWmsUrl(tpls[t], view));
        if (!entry || (!entry.loaded && !entry.failed)) return false;
      }
      return true;
    }
    for (let t = 0; t < tpls.length; t++) {
      for (let k = 0; k < coords.length; k++) {
        const entry = tileCache.get(M.resolveTileUrl(tpls[t], coords[k][0], coords[k][1], coords[k][2]));
        if (!entry || (!entry.loaded && !entry.failed)) return false;
      }
    }
    return true;
  }

  function prefetchFrame(frame, coords) {
    if (!frame || !frame.tileUrlTemplate || Date.now() < state.radarCooldownUntil) return;
    if (frame.forecastKind === "advect" || frame.forecastKind === "blend") {
      const anchors = M.getOpticalFlowAnchorFrames();
      if (anchors && Array.isArray(anchors.frames)) {
        for (let i = 0; i < anchors.frames.length; i++) {
          prefetchFrame(anchors.frames[i], coords);
        }
      }
      if (frame.forecastKind === "blend" && frame.nwpTileUrlTemplate) {
        const nwpCoords = getVisibleTileCoords(frame.nwpMaxNativeZoom || 6);
        const nwpTpls = [frame.nwpTileUrlTemplate];
        if (frame.nwpNextTileUrlTemplate && frame.nwpNextTileUrlTemplate !== frame.nwpTileUrlTemplate && (frame.nwpHourFraction || 0) > 0.03) {
          nwpTpls.push(frame.nwpNextTileUrlTemplate);
        }
        for (let t = 0; t < nwpTpls.length; t++) {
          for (let k = 0; k < nwpCoords.length; k++) {
            const url = M.resolveTileUrl(nwpTpls[t], nwpCoords[k][0], nwpCoords[k][1], nwpCoords[k][2]);
            if (!tileCache.has(url)) M.getTileImage(url, null, true);
          }
        }
      }
      return;
    }
    const tpls = [frame.tileUrlTemplate];
    if (Array.isArray(frame.extraTileUrlTemplates)) {
      for (let i = 0; i < frame.extraTileUrlTemplates.length; i++) {
        if (frame.extraTileUrlTemplates[i]) tpls.push(frame.extraTileUrlTemplates[i]);
      }
    }
    if (M.isSingleImageWmsTemplate(frame.tileUrlTemplate)) {
      const view = state.wmsView || M.computeWmsView();
      if (!view) return;
      for (let t = 0; t < tpls.length; t++) {
        const url = M.resolveWmsUrl(tpls[t], view);
        if (!tileCache.has(url)) M.getTileImage(url, null, true);
      }
      return;
    }
    for (let t = 0; t < tpls.length; t++) {
      for (let k = 0; k < coords.length; k++) {
        const url = M.resolveTileUrl(tpls[t], coords[k][0], coords[k][1], coords[k][2]);
        if (!tileCache.has(url)) M.getTileImage(url, null, true);
      }
    }
  }

  function updateFrameDownloadProgress() {
    if (!M.bridge || !M.bridge.reportFrameDownloadProgress) return;
    const usesTiles = (state.layerKind === "radar" || state.layerKind === "overlay");
    const frames = Array.isArray(state.animFrames) ? state.animFrames : [];
    if (!state.mapVisible || !usesTiles || frames.length <= 1) {
      if (state.lastReportedLoaded !== 0 || state.lastReportedTotal !== 0) {
        state.lastReportedLoaded = 0;
        state.lastReportedTotal = 0;
        M.bridge.reportFrameDownloadProgress(0, 0);
      }
      return;
    }

    const coords = getVisibleTileCoords(frames[0].maxNativeZoom || state.radarMaxZoom || 10);
    if (coords.length === 0) return;

    let loaded = 0;
    const uncachedIndices = [];
    for (let i = 0; i < frames.length; i++) {
      if (isFrameFullyCached(frames[i], coords)) loaded++;
      else uncachedIndices.push(i);
    }

    if (loaded !== state.lastReportedLoaded || frames.length !== state.lastReportedTotal) {
      state.lastReportedLoaded = loaded;
      state.lastReportedTotal = frames.length;
      M.bridge.reportFrameDownloadProgress(loaded, frames.length);
    }

    if (state.animPlaying && uncachedIndices.length > 0 && Date.now() >= state.radarCooldownUntil) {
      const firstUrl = frames[0].tileUrlTemplate || "";
      const maxConcurrentFrames = firstUrl.indexOf("rainviewer") !== -1 ? 1 : 2;
      for (let i = 0; i < uncachedIndices.length && i < maxConcurrentFrames; i++) {
        prefetchFrame(frames[uncachedIndices[i]], coords);
      }
    }
  }

  M.scheduleProgressUpdate = function () {
    clearTimeout(progressTimer);
    progressTimer = setTimeout(updateFrameDownloadProgress, 90);
  };

  M.drawTileLayer = function (ctx, tpl, maxNativeZoom, opacity, clearFirst, onTileLoaded, padTiles, isRadar, blurPx, noSmooth) {
    if (!tpl) {
      if (clearFirst && ctx) ctx.clearRect(0, 0, state.width, state.height);
      return true;
    }

    const tileZ = Math.max(1, Math.min(18, Math.floor(state.zoom)));
    const drawSize = TILE_SIZE * Math.pow(2, state.zoom - tileZ);
    const numTiles = 1 << tileZ;
    const c = M.latLonToWorld(state.centerLat, state.centerLon, state.zoom);
    const left = c.x - state.width * 0.5;
    const top = c.y - state.height * 0.5;
    const pad = padTiles ? 1 : 0;
    const minX = Math.floor(left / drawSize) - pad;
    const maxX = Math.floor((c.x + state.width * 0.5) / drawSize) + pad;
    const minY = Math.max(0, Math.floor(top / drawSize) - pad);
    const maxY = Math.min(numTiles - 1, Math.floor((c.y + state.height * 0.5) / drawSize) + pad);

    const drawList = [];
    let allLoaded = true;

    for (let ty = minY; ty <= maxY; ty++) {
      for (let tx = minX; tx <= maxX; tx++) {
        const wx = ((tx % numTiles) + numTiles) % numTiles;
        const dx = Math.round(tx * drawSize - left);
        const dy = Math.round(ty * drawSize - top);
        const dw = Math.max(1, Math.round((tx + 1) * drawSize - left) - dx);
        const dh = Math.max(1, Math.round((ty + 1) * drawSize - top) - dy);

        let srcZ = tileZ, srcX = wx, srcY = ty;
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

        const url = M.resolveTileUrl(tpl, srcZ, srcX, srcY);
        const entry = M.getTileImage(url, onTileLoaded, !!isRadar);
        if (entry.loaded && entry.img && entry.img.naturalWidth > 0) {
          drawList.push({ entry, sx, sy, sw, sh, dx, dy, dw, dh });
        } else {
          if (!entry.failed) allLoaded = false;
          let foundAncestor = false;
          for (let ancZ = srcZ - 1; ancZ >= 1; ancZ--) {
            const d = srcZ - ancZ;
            const div = 1 << d;
            const ancX = srcX >> d;
            const ancY = srcY >> d;
            const ancEntry = getCachedEntryNoFetch(M.resolveTileUrl(tpl, ancZ, ancX, ancY));
            if (ancEntry) {
              drawList.push({
                entry: ancEntry,
                sx: ((srcX - (ancX << d)) + sx) / div,
                sy: ((srcY - (ancY << d)) + sy) / div,
                sw: sw / div,
                sh: sh / div,
                dx, dy, dw, dh,
              });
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
                const childEntry = getCachedEntryNoFetch(M.resolveTileUrl(tpl, childZ, (srcX << 1) + cx, (srcY << 1) + cy));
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

    if (clearFirst && ctx) ctx.clearRect(0, 0, state.width, state.height);

    if (drawList.length > 0 && ctx) {
      if (opacity < 0.999) {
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
        if (blurPx && blurPx > 0) {
          ctx.filter = "blur(" + (blurPx * state.dpr).toFixed(2) + "px)";
        }
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.drawImage(tileScratchCanvas, 0, 0);
        ctx.restore();
      } else {
        ctx.save();
        ctx.globalAlpha = 1.0;
        ctx.imageSmoothingEnabled = !noSmooth;
        if (blurPx && blurPx > 0) {
          ctx.filter = "blur(" + blurPx + "px)";
        }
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
  };
})();
