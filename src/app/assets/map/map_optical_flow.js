(function () {
  "use strict";

  const M = window.PlasmaCastMap;
  const { state } = M;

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
  let advFlowCache = null;

  M.getOpticalFlowAnchorFrames = function () {
    const frames = Array.isArray(state.animFrames) ? state.animFrames : [];
    let nowIdx = -1;
    for (let i = 0; i < frames.length; i++) {
      if (frames[i] && !frames[i].isForecast && frames[i].tileUrlTemplate) {
        nowIdx = i;
      }
    }
    if (nowIdx < 1) return null;
    const prevIdx = Math.max(0, nowIdx - 2);
    const prevFrame = frames[prevIdx];
    const nowFrame = frames[nowIdx];
    if (!prevFrame || !nowFrame || !prevFrame.tileUrlTemplate || !nowFrame.tileUrlTemplate) return null;
    const dtMin = Math.max(5, Math.round(((nowFrame.timestamp || 0) - (prevFrame.timestamp || 0)) / 60) || 10);
    return { prevFrame, nowFrame, dtMin };
  };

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
    let bestDx = cx, bestDy = cy, bestScore = 1e18, activePixels = 0;
    for (let y = y0; y < y1; y += 2) {
      const row = y * aw;
      for (let x = x0; x < x1; x += 2) {
        if (w0[row + x] > 10 || w1[row + x] > 10) activePixels++;
      }
    }
    if (activePixels < 12) return { dx: cx, dy: cy, valid: false };

    const evalShift = (dx, dy) => {
      let sad = 0, weight = 0;
      for (let y = y0; y < y1; y += 2) {
        const sy = y + dy;
        if (sy < 0 || sy >= ah) continue;
        const r0 = y * aw, r1 = sy * aw;
        for (let x = x0; x < x1; x += 2) {
          const sx = x + dx;
          if (sx < 0 || sx >= aw) continue;
          const a = w0[r0 + x], b = w1[r1 + sx];
          if (a < 10 && b < 10) continue;
          sad += Math.abs(a - b);
          weight += a + b;
        }
      }
      if (weight < 400) return 1e17;
      return (sad / weight) + 0.0025 * (dx * dx + dy * dy);
    };

    for (let dy = cy - radius; dy <= cy + radius; dy += step) {
      for (let dx = cx - radius; dx <= cx + radius; dx += step) {
        const sc = evalShift(dx, dy);
        if (sc < bestScore) { bestScore = sc; bestDx = dx; bestDy = dy; }
      }
    }
    if (step > 1) {
      const baseX = bestDx, baseY = bestDy;
      for (let dy = baseY - 1; dy <= baseY + 1; dy++) {
        for (let dx = baseX - 1; dx <= baseX + 1; dx++) {
          const sc = evalShift(dx, dy);
          if (sc < bestScore) { bestScore = sc; bestDx = dx; bestDy = dy; }
        }
      }
    }
    return { dx: bestDx, dy: bestDy, valid: bestScore < 1.35 };
  }

  function computeOpticalFlowField(prevCanvas, nowCanvas, dtMin, cacheKey) {
    if (advFlowCache && advFlowCache.key === cacheKey) return advFlowCache;

    const aw = 220;
    const ah = Math.max(80, Math.round((state.height / Math.max(1, state.width)) * aw));
    if (advAna0Canvas.width !== aw || advAna0Canvas.height !== ah) {
      advAna0Canvas.width = aw; advAna0Canvas.height = ah;
      advAna1Canvas.width = aw; advAna1Canvas.height = ah;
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
    const glob = searchBlockShift(w0, w1, aw, ah, 12, 12, aw - 12, ah - 12, 0, 0, 14, 2);
    const gDx = glob.valid ? glob.dx : 0;
    const gDy = glob.valid ? glob.dy : 0;

    const cols = 6, rows = 4;
    const vxGrid = new Float32Array(cols * rows);
    const vyGrid = new Float32Array(cols * rows);
    const scaleX = (prevCanvas.width / aw) / dtMin;
    const scaleY = (prevCanvas.height / ah) / dtMin;
    const bw = aw / cols, bh = ah / rows;

    for (let r = 0; r < rows; r++) {
      for (let c = 0; c < cols; c++) {
        const x0 = Math.max(6, Math.floor((c - 0.25) * bw));
        const y0 = Math.max(6, Math.floor((r - 0.25) * bh));
        const x1 = Math.min(aw - 6, Math.ceil((c + 1.25) * bw));
        const y1 = Math.min(ah - 6, Math.ceil((r + 1.25) * bh));
        const loc = searchBlockShift(w0, w1, aw, ah, x0, y0, x1, y1, gDx, gDy, 5, 2);
        vxGrid[r * cols + c] = (loc.valid ? (0.62 * loc.dx + 0.38 * gDx) : gDx) * scaleX;
        vyGrid[r * cols + c] = (loc.valid ? (0.62 * loc.dy + 0.38 * gDy) : gDy) * scaleY;
      }
    }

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

    advFlowCache = { key: cacheKey, cols, rows, vxGrid: sVx, vyGrid: sVy, hasPrecip: glob.valid };
    return advFlowCache;
  }

  M.drawAdvectedRadarFrame = function (ctx, offsetMin, opacity, onReady) {
    const anchors = M.getOpticalFlowAnchorFrames();
    if (!anchors) {
      return M.drawTileLayer(ctx, state.radarTpl, state.radarMaxZoom, opacity, true, onReady, false, true);
    }

    const hw = Math.max(64, Math.round(state.width * 0.5));
    const hh = Math.max(64, Math.round(state.height * 0.5));
    if (advPrevCanvas.width !== hw || advPrevCanvas.height !== hh) {
      advPrevCanvas.width = hw; advPrevCanvas.height = hh;
      advNowCanvas.width = hw; advNowCanvas.height = hh;
      advOutCanvas.width = hw; advOutCanvas.height = hh;
    }

    advPrevCtx.setTransform(hw / Math.max(1, state.width), 0, 0, hh / Math.max(1, state.height), 0, 0);
    advNowCtx.setTransform(hw / Math.max(1, state.width), 0, 0, hh / Math.max(1, state.height), 0, 0);
    const prevReady = M.drawTileLayer(advPrevCtx, anchors.prevFrame.tileUrlTemplate, anchors.prevFrame.maxNativeZoom || state.radarMaxZoom, 1.0, true, onReady, false, true);
    const nowReady = M.drawTileLayer(advNowCtx, anchors.nowFrame.tileUrlTemplate, anchors.nowFrame.maxNativeZoom || state.radarMaxZoom, 1.0, true, onReady, false, true);

    if (!nowReady) return false;
    if (!prevReady) {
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
    const { cols, rows, vxGrid, vyGrid } = flow;
    const invW = (cols - 1) / Math.max(1, hw - 1);
    const invH = (rows - 1) / Math.max(1, hh - 1);

    for (let y = 0; y < hh; y++) {
      const gy = y * invH;
      const r0 = Math.min(rows - 2, Math.floor(gy));
      const fy = gy - r0, r1 = r0 + 1;
      for (let x = 0; x < hw; x++) {
        const gx = x * invW;
        const c0 = Math.min(cols - 2, Math.floor(gx));
        const fx = gx - c0, c1 = c0 + 1;

        const i00 = r0 * cols + c0, i10 = r0 * cols + c1;
        const i01 = r1 * cols + c0, i11 = r1 * cols + c1;
        const vx = (vxGrid[i00] * (1 - fx) + vxGrid[i10] * fx) * (1 - fy) + (vxGrid[i01] * (1 - fx) + vxGrid[i11] * fx) * fy;
        const vy = (vyGrid[i00] * (1 - fx) + vyGrid[i10] * fx) * (1 - fy) + (vyGrid[i01] * (1 - fx) + vyGrid[i11] * fx) * fy;

        const sx = x - vx * offsetMin;
        const sy = y - vy * offsetMin;
        if (sx < 0 || sy < 0 || sx >= hw - 1 || sy >= hh - 1) continue;

        const x0 = sx | 0, y0 = sy | 0;
        const tx = sx - x0, ty = sy - y0;
        const o00 = (y0 * hw + x0) * 4, o10 = o00 + 4;
        const o01 = o00 + hw * 4, o11 = o01 + 4;

        const a00 = srcData[o00 + 3], a10 = srcData[o10 + 3];
        const a01 = srcData[o01 + 3], a11 = srcData[o11 + 3];
        if ((a00 | a10 | a01 | a11) === 0) continue;

        const w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty);
        const w01 = (1 - tx) * ty, w11 = tx * ty;
        const outA = a00 * w00 + a10 * w10 + a01 * w01 + a11 * w11;
        if (outA < 4) continue;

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
  };
})();
