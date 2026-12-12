(function () {
  "use strict";

  const M = window.PlasmaCastMap;
  const { state } = M;

  const MAX_ANCHORS = 4;
  const anchorCanvases = [];
  const anchorCtxs = [];
  const anaCanvases = [];
  const anaCtxs = [];
  for (let i = 0; i < MAX_ANCHORS; i++) {
    const c = document.createElement("canvas");
    anchorCanvases.push(c);
    anchorCtxs.push(c.getContext("2d", { willReadFrequently: true }));
    const a = document.createElement("canvas");
    anaCanvases.push(a);
    anaCtxs.push(a.getContext("2d", { willReadFrequently: true }));
  }

  const advOutCanvas = document.createElement("canvas");
  const advOutCtx = advOutCanvas.getContext("2d");
  const nwpH0Canvas = document.createElement("canvas");
  const nwpH0Ctx = nwpH0Canvas.getContext("2d", { willReadFrequently: true });
  const nwpH1Canvas = document.createElement("canvas");
  const nwpH1Ctx = nwpH1Canvas.getContext("2d", { willReadFrequently: true });
  const nwpRefCanvas = document.createElement("canvas");
  const nwpRefCtx = nwpRefCanvas.getContext("2d", { willReadFrequently: true });
  const nwpCalCanvas = document.createElement("canvas");
  const nwpCalCtx = nwpCalCanvas.getContext("2d");
  const nwpInitCanvas = document.createElement("canvas");
  const nwpInitCtx = nwpInitCanvas.getContext("2d");

  let advFlowCache = null;
  let nwpFloorCache = { key: "", floor: 0.36 };
  let domainMaskCache = { key: "", mask: null };

  // Harmonized radar-style color ramps for calibrated NWP precipitation (intensity 0..1)
  const HARMONIZED_NWP_STOPS = [
    [0.00, [125, 211, 252]], // light sky blue
    [0.25, [56, 189, 248]],  // rain blue
    [0.48, [34, 197, 94]],   // moderate green
    [0.68, [250, 204, 21]],  // moderate-heavy yellow
    [0.84, [249, 115, 22]],  // heavy orange
    [1.00, [239, 68, 68]],   // intense red
  ];

  // EUMETSAT H40B-harmonized ramp (pale mint green -> green -> blue -> violet -> magenta)
  const EUMETSAT_NWP_STOPS = [
    [0.00, [168, 226, 168]], // light mint green
    [0.32, [96, 202, 112]],  // steady green
    [0.58, [56, 152, 236]],  // moderate-heavy blue
    [0.80, [128, 86, 232]],  // heavy violet
    [1.00, [224, 56, 178]],  // intense magenta
  ];

  // Return up to 4 most recent observed radar frames (oldest -> newest) for multi-frame flow
  M.getOpticalFlowAnchorFrames = function () {
    const frames = Array.isArray(state.animFrames) ? state.animFrames : [];
    const obs = [];
    for (let i = 0; i < frames.length; i++) {
      if (frames[i] && !frames[i].isForecast && frames[i].tileUrlTemplate) {
        obs.push(frames[i]);
      }
    }
    if (obs.length < 2) return null;
    const picked = obs.slice(Math.max(0, obs.length - MAX_ANCHORS));
    const prevFrame = picked[Math.max(0, picked.length - 3)];
    const nowFrame = picked[picked.length - 1];
    const dtMin = Math.max(5, Math.round(((nowFrame.timestamp || 0) - (prevFrame.timestamp || 0)) / 60) || 10);
    return { frames: picked, prevFrame, nowFrame, dtMin };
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

  // Decode GeoMet GDPS_15km_PrecipRate / HRDPS.CONTINENTAL_RT color bins into normalized intensity [0..1]
  // Trace virga bins (<0.1 mm/h dark/royal blue) map to <= 0.16 so they are cleanly stripped.
  function decodeGeoMetPrecipIntensity(r, g, b, a) {
    if (a < 24) return 0.0;
    // Heavy crimson/red (>= 15 mm/h)
    if (r >= 110 && g < 75 && b < 80) return 0.96;
    // Orange (5..15 mm/h)
    if (r >= 200 && g >= 65 && g < 190 && b < 90) return 0.86;
    // Yellow (2.5..5 mm/h)
    if (r >= 195 && g >= 190 && b < 120) return 0.75;
    // Green / yellow-green (1.0..2.5 mm/h)
    if (g >= 185 && b < 175 && r >= 60) return 0.62;
    // Cyan (0.5..1.0 mm/h)
    if (g >= 190 && b >= 175 && r < 110) return 0.48;
    // Medium sky blue (0.1..0.5 mm/h — very light precip)
    if (b >= 170 && g >= 85 && g < 190 && r < 80) return 0.32;
    // Royal blue (0.05..0.1 mm/h — trace drizzle)
    if (b >= 155 && g < 85 && r < 60) return 0.16;
    // Dark navy (0.01..0.05 mm/h — trace mist/virga)
    if (b >= 60 && g < 60 && r < 50) return 0.08;

    // Smooth HSV fallback for any anti-aliased edge pixels
    const maxC = Math.max(r, g, b);
    const minC = Math.min(r, g, b);
    const delta = maxC - minC;
    if (maxC < 45 || delta < 25) return 0.0;
    let hue = 0;
    if (maxC === r) hue = 60 * (((g - b) / delta) % 6);
    else if (maxC === g) hue = 60 * ((b - r) / delta + 2);
    else hue = 60 * ((r - g) / delta + 4);
    if (hue < 0) hue += 360;
    if (hue >= 225 && hue <= 260) return maxC > 180 ? 0.16 : 0.08;
    if (hue > 195 && hue < 225) return 0.32;
    if (hue >= 155 && hue <= 195) return 0.48;
    if (hue >= 75 && hue < 155) return 0.62;
    if (hue >= 42 && hue < 75) return 0.75;
    if (hue >= 15 && hue < 42) return 0.86;
    if (hue < 15 || hue > 330) return 0.96;
    return 0.0;
  }

  function sampleHarmonizedColor(normIntensity, stops) {
    const ramp = stops || HARMONIZED_NWP_STOPS;
    const t = Math.max(0, Math.min(1, normIntensity));
    for (let i = 1; i < ramp.length; i++) {
      if (t <= ramp[i][0]) {
        const s0 = ramp[i - 1];
        const s1 = ramp[i];
        const u = (t - s0[0]) / Math.max(1e-4, s1[0] - s0[0]);
        return [
          Math.round(s0[1][0] + (s1[1][0] - s0[1][0]) * u),
          Math.round(s0[1][1] + (s1[1][1] - s0[1][1]) * u),
          Math.round(s0[1][2] + (s1[1][2] - s0[1][2]) * u),
        ];
      }
    }
    return ramp[ramp.length - 1][1];
  }

  // Smooth footprint weight [0..1] matching the active observed radar's geographic coverage
  // so global NWP never pops in outside regional radar footprints (EUMETSAT disk, FMI, DWD, Canada).
  function sourceDomainWeight(radarTpl, lat, lon) {
    if (!radarTpl) return 1.0;
    const smoothstep = (edge0, edge1, x) => {
      const t = Math.max(0, Math.min(1, (x - edge0) / Math.max(1e-5, edge1 - edge0)));
      return t * t * (3 - 2 * t);
    };
    const boxWeight = (minLat, maxLat, minLon, maxLon, pad) => {
      const wLat = smoothstep(minLat - pad, minLat + pad, lat) * (1 - smoothstep(maxLat - pad, maxLat + pad, lat));
      const wLon = smoothstep(minLon - pad, minLon + pad, lon) * (1 - smoothstep(maxLon - pad, maxLon + pad, lon));
      return wLat * wLon;
    };
    if (radarTpl.indexOf("eumetsat.int") !== -1) {
      // Meteosat-0deg geostationary disk (~67 deg great-circle radius from 0N, 0E)
      const rad = Math.PI / 180.0;
      const cosAng = Math.cos(lat * rad) * Math.cos(lon * rad);
      return smoothstep(0.32, 0.42, cosAng);
    }
    if (radarTpl.indexOf("openwms.fmi.fi") !== -1) {
      return boxWeight(58.5, 70.5, 18.5, 32.5, 1.4);
    }
    if (radarTpl.indexOf("dwd.de") !== -1) {
      return boxWeight(45.5, 56.0, 3.5, 17.0, 1.5);
    }
    if (radarTpl.indexOf("RADAR_1KM") !== -1) {
      return boxWeight(40.5, 67.5, -141.0, -51.0, 2.0);
    }
    return 1.0;
  }

  function searchBlockShift(w0, w1, aw, ah, x0, y0, x1, y1, cx, cy, radius, step) {
    let bestDx = cx, bestDy = cy, bestScore = 1e18, activePixels = 0;
    for (let y = y0; y < y1; y += 2) {
      const row = y * aw;
      for (let x = x0; x < x1; x += 2) {
        if (w0[row + x] > 10 || w1[row + x] > 10) activePixels++;
      }
    }
    if (activePixels < 10) return { dx: cx, dy: cy, valid: false, conf: 0, ratio: 1.0 };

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
      if (weight < 360) return 1e17;
      return (sad / weight) + 0.0022 * (dx * dx + dy * dy);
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

    const valid = bestScore < 1.35;
    // Compute true Lagrangian intensity ratio following the shifted parcel (x+bestDx, y+bestDy)
    let lagSum0 = 0, lagSum1 = 0;
    if (valid) {
      for (let y = y0; y < y1; y += 2) {
        const sy = y + bestDy;
        if (sy < 0 || sy >= ah) continue;
        const r0 = y * aw, r1 = sy * aw;
        for (let x = x0; x < x1; x += 2) {
          const sx = x + bestDx;
          if (sx < 0 || sx >= aw) continue;
          const a = w0[r0 + x], b = w1[r1 + sx];
          if (a > 10 || b > 10) {
            lagSum0 += a;
            lagSum1 += b;
          }
        }
      }
    }

    const covConf = Math.min(1.0, activePixels / 85.0);
    const qualConf = valid ? Math.max(0.0, Math.min(1.0, 1.0 - (bestScore / 1.35))) : 0.0;
    const conf = covConf * qualConf;
    const rawRatio = lagSum0 > 400 ? (lagSum1 / lagSum0) : 1.0;
    const ratio = Math.max(0.85, Math.min(1.12, rawRatio));
    return { dx: bestDx, dy: bestDy, valid, conf, ratio };
  }

  function sampleSteeringVelocityPxPerMin(cellX, cellY, hw, hh) {
    const sg = state.steeringWindGrid;
    if (!sg || !sg.frames || sg.frames.length === 0) return null;
    const f0 = sg.frames[0];
    if (!f0 || !f0.u || !f0.v) return null;

    const sx = (cellX / Math.max(1, hw)) * state.width;
    const sy = (cellY / Math.max(1, hh)) * state.height;
    const ll = M.screenToLatLon(sx, sy);
    const u = M.sampleGrid(sg, f0.u, ll.lat, ll.lon);
    const v = M.sampleGrid(sg, f0.v, ll.lat, ll.lon);
    if (u === null || v === null) return null;

    const cosLat = Math.max(0.15, Math.cos(ll.lat * Math.PI / 180.0));
    const metersPerScreenPx = (40075016.686 * cosLat) / (M.TILE_SIZE * Math.pow(2, state.zoom));
    const metersPerAdvPx = metersPerScreenPx * (state.width / Math.max(1, hw));
    const factor = (60.0 * 0.85) / Math.max(1.0, metersPerAdvPx);
    return { vx: u * factor, vy: -v * factor };
  }

  function computeMultiFrameFlowField(count, frames, hw, hh, cacheKey) {
    if (advFlowCache && advFlowCache.key === cacheKey) return advFlowCache;

    const aw = 240;
    const ah = Math.max(90, Math.round((state.height / Math.max(1, state.width)) * aw));
    const fields = [];
    for (let i = 0; i < count; i++) {
      if (anaCanvases[i].width !== aw || anaCanvases[i].height !== ah) {
        anaCanvases[i].width = aw;
        anaCanvases[i].height = ah;
      }
      anaCtxs[i].clearRect(0, 0, aw, ah);
      anaCtxs[i].imageSmoothingEnabled = true;
      anaCtxs[i].drawImage(anchorCanvases[i], 0, 0, aw, ah);
      try {
        fields.push(buildIntensityField(anaCtxs[i].getImageData(0, 0, aw, ah)));
      } catch (e) {
        return null;
      }
    }

    const cols = 8, rows = 6;
    const cellCount = cols * rows;
    const vxAcc = new Float32Array(cellCount);
    const vyAcc = new Float32Array(cellCount);
    const wtAcc = new Float32Array(cellCount);
    const confGrid = new Float32Array(cellCount);
    const trendGrid = new Float32Array(cellCount);
    trendGrid.fill(1.0);

    const bw = aw / cols, bh = ah / rows;
    const scaleX = hw / aw;
    const scaleY = hh / ah;

    const pairCount = count - 1;
    const recencyWeights = pairCount === 3 ? [0.15, 0.30, 0.55]
      : (pairCount === 2 ? [0.35, 0.65] : [1.0]);

    let anyGlobalPrecip = false;
    let gVxSum = 0, gVySum = 0, gWtSum = 0;

    for (let p = 0; p < pairCount; p++) {
      const f0 = frames[p];
      const f1 = frames[p + 1];
      const dtMin = Math.max(3, Math.round(((f1.timestamp || 0) - (f0.timestamp || 0)) / 60) || 5);
      const pw = recencyWeights[p];

      const glob = searchBlockShift(fields[p], fields[p + 1], aw, ah, 12, 12, aw - 12, ah - 12, 0, 0, 14, 2);
      const gDx = glob.valid ? glob.dx : 0;
      const gDy = glob.valid ? glob.dy : 0;
      if (glob.valid) {
        anyGlobalPrecip = true;
        gVxSum += (gDx * scaleX / dtMin) * pw;
        gVySum += (gDy * scaleY / dtMin) * pw;
        gWtSum += pw;
      }

      for (let r = 0; r < rows; r++) {
        for (let c = 0; c < cols; c++) {
          const idx = r * cols + c;
          const x0 = Math.max(6, Math.floor((c - 0.3) * bw));
          const y0 = Math.max(6, Math.floor((r - 0.3) * bh));
          const x1 = Math.min(aw - 6, Math.ceil((c + 1.3) * bw));
          const y1 = Math.min(ah - 6, Math.ceil((r + 1.3) * bh));
          const loc = searchBlockShift(fields[p], fields[p + 1], aw, ah, x0, y0, x1, y1, gDx, gDy, 5, 2);
          if (loc.valid) {
            const vx = ((0.68 * loc.dx + 0.32 * gDx) * scaleX) / dtMin;
            const vy = ((0.68 * loc.dy + 0.32 * gDy) * scaleY) / dtMin;
            const w = pw * Math.max(0.2, loc.conf);
            vxAcc[idx] += vx * w;
            vyAcc[idx] += vy * w;
            wtAcc[idx] += w;
            confGrid[idx] = Math.max(confGrid[idx], loc.conf);
            if (p === pairCount - 1) {
              trendGrid[idx] = loc.ratio;
            }
          }
        }
      }
    }

    const globalVx = gWtSum > 0 ? (gVxSum / gWtSum) : 0;
    const globalVy = gWtSum > 0 ? (gVySum / gWtSum) : 0;

    const vxFused = new Float32Array(cellCount);
    const vyFused = new Float32Array(cellCount);
    let hasSteering = false;

    for (let r = 0; r < rows; r++) {
      for (let c = 0; c < cols; c++) {
        const idx = r * cols + c;
        const optVx = wtAcc[idx] > 0 ? (vxAcc[idx] / wtAcc[idx]) : globalVx;
        const optVy = wtAcc[idx] > 0 ? (vyAcc[idx] / wtAcc[idx]) : globalVy;
        const conf = wtAcc[idx] > 0 ? confGrid[idx] : 0;

        const cellX = ((c + 0.5) / cols) * hw;
        const cellY = ((r + 0.5) / rows) * hh;
        const steer = sampleSteeringVelocityPxPerMin(cellX, cellY, hw, hh);
        if (steer) {
          hasSteering = true;
          const flowWeight = 0.80 * conf;
          vxFused[idx] = flowWeight * optVx + (1.0 - flowWeight) * steer.vx;
          vyFused[idx] = flowWeight * optVy + (1.0 - flowWeight) * steer.vy;
        } else {
          vxFused[idx] = optVx;
          vyFused[idx] = optVy;
        }
      }
    }

    const sVx = new Float32Array(cellCount);
    const sVy = new Float32Array(cellCount);
    const sTrend = new Float32Array(cellCount);
    for (let r = 0; r < rows; r++) {
      for (let c = 0; c < cols; c++) {
        let sx = 0, sy = 0, st = 0, cnt = 0;
        for (let dr = -1; dr <= 1; dr++) {
          const rr = r + dr;
          if (rr < 0 || rr >= rows) continue;
          for (let dc = -1; dc <= 1; dc++) {
            const cc = c + dc;
            if (cc < 0 || cc >= cols) continue;
            const wt = (dr === 0 && dc === 0) ? 4 : ((dr === 0 || dc === 0) ? 2 : 1);
            const k = rr * cols + cc;
            sx += vxFused[k] * wt;
            sy += vyFused[k] * wt;
            st += trendGrid[k] * wt;
            cnt += wt;
          }
        }
        const idx = r * cols + c;
        sVx[idx] = sx / cnt;
        sVy[idx] = sy / cnt;
        sTrend[idx] = st / cnt;
      }
    }

    advFlowCache = {
      key: cacheKey,
      cols,
      rows,
      vxGrid: sVx,
      vyGrid: sVy,
      trendGrid: sTrend,
      hasMotion: anyGlobalPrecip || hasSteering,
    };
    return advFlowCache;
  }

  function sampleBilinear(grid, cols, rows, gx, gy) {
    const c0 = Math.max(0, Math.min(cols - 2, Math.floor(gx)));
    const r0 = Math.max(0, Math.min(rows - 2, Math.floor(gy)));
    const fx = Math.max(0, Math.min(1, gx - c0));
    const fy = Math.max(0, Math.min(1, gy - r0));
    const i00 = r0 * cols + c0;
    const i10 = i00 + 1;
    const i01 = i00 + cols;
    const i11 = i01 + 1;
    return (grid[i00] * (1 - fx) + grid[i10] * fx) * (1 - fy)
      + (grid[i01] * (1 - fx) + grid[i11] * fx) * fy;
  }

  function renderAdvectedCanvas(anchors, offsetMin, onReady) {
    const hw = Math.max(64, Math.round(state.width * 0.5));
    const hh = Math.max(64, Math.round(state.height * 0.5));
    const count = anchors.frames.length;

    for (let i = 0; i < count; i++) {
      if (anchorCanvases[i].width !== hw || anchorCanvases[i].height !== hh) {
        anchorCanvases[i].width = hw;
        anchorCanvases[i].height = hh;
      }
      anchorCtxs[i].setTransform(hw / Math.max(1, state.width), 0, 0, hh / Math.max(1, state.height), 0, 0);
    }
    if (advOutCanvas.width !== hw || advOutCanvas.height !== hh) {
      advOutCanvas.width = hw;
      advOutCanvas.height = hh;
    }

    let allReady = true;
    let nowReady = false;
    for (let i = 0; i < count; i++) {
      const f = anchors.frames[i];
      let ready = false;
      if (M.isSingleImageWmsTemplate(f.tileUrlTemplate)) {
        if (!state.wmsView) state.wmsView = M.computeWmsView();
        ready = M.drawSingleImageWmsLayer(
          anchorCtxs[i], f.tileUrlTemplate, state.wmsView,
          1.0, true, onReady, 0
        );
      } else {
        ready = M.drawTileLayer(
          anchorCtxs[i], f.tileUrlTemplate, f.maxNativeZoom || state.radarMaxZoom,
          1.0, true, onReady, false, true, 0
        );
      }
      if (!ready) allReady = false;
      if (i === count - 1) nowReady = ready;
    }

    const nowIdx = count - 1;
    if (!nowReady) return { ready: false, canvas: null, nowCanvas: null };
    if (!allReady) {
      return { ready: false, canvas: anchorCanvases[nowIdx], nowCanvas: anchorCanvases[nowIdx] };
    }

    const steeringKey = state.steeringWindGrid ? String(state.steeringWindFetchedAt) : "none";
    const cacheKey = anchors.frames.map((f) => f.tileUrlTemplate).join("|")
      + "|" + state.centerLat.toFixed(3) + "|" + state.centerLon.toFixed(3)
      + "|" + state.zoom.toFixed(2) + "|" + hw + "x" + hh + "|" + steeringKey;
    const flow = computeMultiFrameFlowField(count, anchors.frames, hw, hh, cacheKey);

    let srcData;
    try {
      srcData = anchorCtxs[nowIdx].getImageData(0, 0, hw, hh).data;
    } catch (e) {
      return { ready: true, canvas: anchorCanvases[nowIdx], nowCanvas: anchorCanvases[nowIdx], advData: null, oobMask: null };
    }

    if (!flow || !flow.hasMotion) {
      return { ready: true, canvas: anchorCanvases[nowIdx], nowCanvas: anchorCanvases[nowIdx], advData: srcData, oobMask: null };
    }

    const outImg = advOutCtx.createImageData(hw, hh);
    const dst = outImg.data;
    const oobMask = new Uint8Array(hw * hh);
    const { cols, rows, vxGrid, vyGrid, trendGrid } = flow;
    const invW = (cols - 1) / Math.max(1, hw - 1);
    const invH = (rows - 1) / Math.max(1, hh - 1);

    const steps = Math.max(2, Math.min(6, Math.ceil(offsetMin / 15)));
    const dtStep = offsetMin / steps;
    const trendDecay = Math.exp(-offsetMin / 25.0);

    for (let y = 0; y < hh; y++) {
      for (let x = 0; x < hw; x++) {
        let px = x;
        let py = y;
        let outOfBounds = false;

        for (let s = 0; s < steps; s++) {
          const gx1 = px * invW;
          const gy1 = py * invH;
          const vx1 = sampleBilinear(vxGrid, cols, rows, gx1, gy1);
          const vy1 = sampleBilinear(vyGrid, cols, rows, gx1, gy1);

          const mx = px - vx1 * (dtStep * 0.5);
          const my = py - vy1 * (dtStep * 0.5);
          if (mx < 0 || my < 0 || mx >= hw - 1 || my >= hh - 1) {
            outOfBounds = true;
            break;
          }
          const gx2 = mx * invW;
          const gy2 = my * invH;
          const vx2 = sampleBilinear(vxGrid, cols, rows, gx2, gy2);
          const vy2 = sampleBilinear(vyGrid, cols, rows, gx2, gy2);

          px -= vx2 * dtStep;
          py -= vy2 * dtStep;
          if (px < 0 || py < 0 || px >= hw - 1 || py >= hh - 1) {
            outOfBounds = true;
            break;
          }
        }
        if (outOfBounds) {
          oobMask[y * hw + x] = 1;
          continue;
        }

        const x0 = px | 0, y0 = py | 0;
        const tx = px - x0, ty = py - y0;
        const o00 = (y0 * hw + x0) * 4, o10 = o00 + 4;
        const o01 = o00 + hw * 4, o11 = o01 + 4;

        const a00 = srcData[o00 + 3], a10 = srcData[o10 + 3];
        const a01 = srcData[o01 + 3], a11 = srcData[o11 + 3];
        if ((a00 | a10 | a01 | a11) === 0) continue;

        const w00 = (1 - tx) * (1 - ty), w10 = tx * (1 - ty);
        const w01 = (1 - tx) * ty, w11 = tx * ty;
        const rawA = a00 * w00 + a10 * w10 + a01 * w01 + a11 * w11;
        if (rawA < 4) continue;

        const tr = sampleBilinear(trendGrid, cols, rows, px * invW, py * invH);
        const trendFactor = 1.0 + (tr - 1.0) * trendDecay;
        const outA = Math.min(255, Math.max(0, rawA * trendFactor));

        const invA = 1.0 / rawA;
        const pw00 = w00 * a00, pw10 = w10 * a10, pw01 = w01 * a01, pw11 = w11 * a11;
        const di = (y * hw + x) * 4;
        dst[di]     = (srcData[o00]     * pw00 + srcData[o10]     * pw10 + srcData[o01]     * pw01 + srcData[o11]     * pw11) * invA;
        dst[di + 1] = (srcData[o00 + 1] * pw00 + srcData[o10 + 1] * pw10 + srcData[o01 + 1] * pw01 + srcData[o11 + 1] * pw11) * invA;
        dst[di + 2] = (srcData[o00 + 2] * pw00 + srcData[o10 + 2] * pw10 + srcData[o01 + 2] * pw01 + srcData[o11 + 2] * pw11) * invA;
        dst[di + 3] = outA;
      }
    }

    advOutCtx.putImageData(outImg, 0, 0);
    return { ready: true, canvas: advOutCanvas, nowCanvas: anchorCanvases[nowIdx], advData: dst, oobMask };
  }

  // Self-calibrate the NWP initiation floor against live observed radar wet area at t=0
  // (evaluated strictly inside the active radar's geographic footprint).
  // Minimum floor 0.46 ensures trace drizzle (<0.5 mm/h) never blooms over dry sky.
  function computeCalibratedNwpFloor(nowRadarCanvas, nwpData, domainMask, hw, hh) {
    const key = state.radarTpl + "|" + state.centerLat.toFixed(2) + "|" + state.centerLon.toFixed(2)
      + "|" + state.zoom.toFixed(1);
    if (nwpFloorCache.key === key) return nwpFloorCache.floor;

    let radarWet = 0;
    let domainPixels = 0;
    const total = hw * hh;
    let rd = null;
    if (nowRadarCanvas && nowRadarCanvas.width === hw && nowRadarCanvas.height === hh) {
      try {
        rd = nowRadarCanvas.getContext("2d", { willReadFrequently: true }).getImageData(0, 0, hw, hh).data;
      } catch (e) {
        return 0.46;
      }
    }

    const bins = new Int32Array(20);
    for (let i = 0; i < total; i += 2) {
      if (domainMask && domainMask[i] < 0.25) continue;
      domainPixels++;
      if (rd && rd[i * 4 + 3] >= 24) radarWet++;
      const o = i * 4;
      const inten = decodeGeoMetPrecipIntensity(nwpData[o], nwpData[o + 1], nwpData[o + 2], nwpData[o + 3]);
      const b = Math.min(19, Math.floor(inten * 19.99));
      bins[b]++;
    }
    if (domainPixels < 50) return 0.46;

    const targetWetFrac = Math.max(0.015, Math.min(0.45, (radarWet / domainPixels) * 1.05));

    let cum = 0;
    let calibratedFloor = 0.46;
    for (let b = 19; b >= 0; b--) {
      cum += bins[b];
      if ((cum / domainPixels) >= targetWetFrac) {
        calibratedFloor = Math.max(0.46, Math.min(0.58, b / 20.0));
        break;
      }
    }

    nwpFloorCache = { key, floor: calibratedFloor };
    return calibratedFloor;
  }

  function buildDomainMask(radarTpl, hw, hh) {
    if (!radarTpl) return null;
    const isRegional = radarTpl.indexOf("eumetsat.int") !== -1
      || radarTpl.indexOf("openwms.fmi.fi") !== -1
      || radarTpl.indexOf("dwd.de") !== -1
      || radarTpl.indexOf("RADAR_1KM") !== -1;
    if (!isRegional) return null;

    const mKey = radarTpl + "|" + state.centerLat.toFixed(3) + "|" + state.centerLon.toFixed(3)
      + "|" + state.zoom.toFixed(2) + "|" + hw + "x" + hh;
    if (domainMaskCache.key === mKey) return domainMaskCache.mask;

    const mask = new Float32Array(hw * hh);
    const scaleX = state.width / Math.max(1, hw);
    const scaleY = state.height / Math.max(1, hh);
    const step = 4;
    for (let y = 0; y < hh; y += step) {
      const sy = (y + step * 0.5) * scaleY;
      for (let x = 0; x < hw; x += step) {
        const sx = (x + step * 0.5) * scaleX;
        const ll = M.screenToLatLon(sx, sy);
        const w = sourceDomainWeight(radarTpl, ll.lat, ll.lon);
        const yEnd = Math.min(hh, y + step);
        const xEnd = Math.min(hw, x + step);
        for (let yy = y; yy < yEnd; yy++) {
          const row = yy * hw;
          for (let xx = x; xx < xEnd; xx++) {
            mask[row + xx] = w;
          }
        }
      }
    }
    domainMaskCache = { key: mKey, mask };
    return mask;
  }

  function getT0NwpTemplate() {
    const frames = Array.isArray(state.animFrames) ? state.animFrames : [];
    for (let i = 0; i < frames.length; i++) {
      if (frames[i] && frames[i].isForecast && frames[i].nwpTileUrlTemplate) {
        return frames[i].nwpTileUrlTemplate;
      }
    }
    return state.radarNwpTpl || "";
  }

  // Pixel-coupled radar + NWP physics compositor:
  // 1) Preserves crisp advected radar echoes where NWP confirms >=0.1 mm/h rain (no fading away!)
  // 2) Modulates advected echoes gently using NWP growth/decay tendency (dissipates drying cells)
  // 3) Introduces new harmonized precipitation ONLY where NWP predicts real >=0.5 mm/h
  //    developing/moving rain or off-screen inflow (no 90%-coverage trace-drizzle flooding!)
  function renderPhysicsCoupledBlend(advRes, offsetMin, onReady) {
    const tpl0 = state.radarNwpTpl;
    const tpl1 = state.radarNwpNextTpl;
    if (!tpl0 || !advRes || !advRes.advData) return { ready: false, canvas: null };

    const frac = Math.max(0, Math.min(1, state.radarNwpHourFrac || 0));
    const maxZ = state.radarNwpMaxZoom || 6;
    const hw = Math.max(64, Math.round(state.width * 0.5));
    const hh = Math.max(64, Math.round(state.height * 0.5));

    if (nwpH0Canvas.width !== hw || nwpH0Canvas.height !== hh) {
      nwpH0Canvas.width = hw; nwpH0Canvas.height = hh;
      nwpH1Canvas.width = hw; nwpH1Canvas.height = hh;
      nwpRefCanvas.width = hw; nwpRefCanvas.height = hh;
      nwpCalCanvas.width = hw; nwpCalCanvas.height = hh;
      nwpInitCanvas.width = hw; nwpInitCanvas.height = hh;
    }

    const sx = hw / Math.max(1, state.width);
    const sy = hh / Math.max(1, state.height);
    nwpH0Ctx.setTransform(sx, 0, 0, sy, 0, 0);
    const r0 = M.drawTileLayer(nwpH0Ctx, tpl0, maxZ, 1.0, true, onReady, false, true, 0, true);

    let r1 = true;
    const useNext = Boolean(tpl1) && tpl1 !== tpl0 && frac > 0.03;
    if (useNext) {
      nwpH1Ctx.setTransform(sx, 0, 0, sy, 0, 0);
      r1 = M.drawTileLayer(nwpH1Ctx, tpl1, maxZ, 1.0, true, onReady, false, true, 0, true);
    }

    if (!r0 && !(useNext && r1)) return { ready: false, canvas: null };

    let d0 = null, d1 = null;
    try {
      if (r0) d0 = nwpH0Ctx.getImageData(0, 0, hw, hh).data;
      if (useNext && r1) d1 = nwpH1Ctx.getImageData(0, 0, hw, hh).data;
    } catch (e) {
      return { ready: false, canvas: null };
    }

    const refTpl = getT0NwpTemplate();
    let refData = (refTpl === tpl0) ? d0 : null;
    if (!refData && refTpl) {
      nwpRefCtx.setTransform(sx, 0, 0, sy, 0, 0);
      const rRef = M.drawTileLayer(nwpRefCtx, refTpl, maxZ, 1.0, true, onReady, false, true, 0, true);
      if (rRef) {
        try { refData = nwpRefCtx.getImageData(0, 0, hw, hh).data; } catch (e) { refData = d0; }
      }
    }

    const domainMask = buildDomainMask(state.radarTpl, hw, hh);
    const initFloor = (refData || d0)
      ? computeCalibratedNwpFloor(advRes.nowCanvas, refData || d0, domainMask, hw, hh)
      : 0.46;
    const paletteStops = (state.radarTpl && state.radarTpl.indexOf("eumetsat.int") !== -1)
      ? EUMETSAT_NWP_STOPS
      : HARMONIZED_NWP_STOPS;

    // Smooth lead-time physics influence: ~0.08 at +10m, ~0.17 at +30m, ~0.44 at +60m, ~0.76 at +90m, ~0.92 at +120m
    const nwpInfluence = 1.0 / (1.0 + Math.exp(-(offsetMin - 65.0) / 22.0));
    const advData = advRes.advData;
    const oobMask = advRes.oobMask;
    const outImg = nwpCalCtx.createImageData(hw, hh);
    const dst = outImg.data;
    const initImg = nwpInitCtx.createImageData(hw, hh);
    const initDst = initImg.data;
    const total = hw * hh;
    const initSpan = Math.max(0.18, 1.0 - initFloor);
    let hasInit = false;

    for (let i = 0; i < total; i++) {
      const o = i * 4;
      const advA = advData[o + 3];
      const dw = domainMask ? domainMask[i] : 1.0;

      const i0 = d0 ? decodeGeoMetPrecipIntensity(d0[o], d0[o + 1], d0[o + 2], d0[o + 3]) : 0.0;
      const i1 = d1 ? decodeGeoMetPrecipIntensity(d1[o], d1[o + 1], d1[o + 2], d1[o + 3]) : i0;
      const nwpFut = d0 && d1 ? (i0 * (1.0 - frac) + i1 * frac) : (d0 ? i0 : i1);
      const nwpNow = refData
        ? decodeGeoMetPrecipIntensity(refData[o], refData[o + 1], refData[o + 2], refData[o + 3])
        : nwpFut;

      // (A) Advected observed radar modulated by NWP confirmation & tendency
      let modAdvA = 0;
      if (advA > 0) {
        let nwpMod = 1.0;
        if (nwpFut >= 0.30) {
          // Confirmed precipitation (>=0.1 mm/h): keep full vividness, gently apply NWP tendency
          const delta = nwpFut - nwpNow;
          nwpMod = 1.0 + Math.max(-0.18, Math.min(0.14, delta * 0.70)) * nwpInfluence;
        } else if (nwpFut >= 0.12) {
          // Light trace in NWP: very gentle attenuation
          nwpMod = 1.0 - 0.12 * nwpInfluence;
        } else {
          // Dry in NWP: realistic gradual dissipation (never erases to zero)
          nwpMod = 1.0 - 0.30 * nwpInfluence;
        }
        modAdvA = Math.min(255, Math.max(0, Math.round(advA * nwpMod)));
        if (modAdvA > 0) {
          dst[o] = advData[o];
          dst[o + 1] = advData[o + 1];
          dst[o + 2] = advData[o + 2];
          dst[o + 3] = modAdvA;
        }
      }

      // (B) Genuine new developing/moving NWP precipitation or off-screen inflow (>=0.5 mm/h)
      // Written to separate canvas so coarse 15km GDPS initiation cells get smooth Gaussian feathering
      if (dw > 0.01 && nwpFut > initFloor) {
        const isDevelopingOrInflow = (nwpFut > nwpNow + 0.08)
          || (nwpFut >= 0.58)
          || (oobMask && oobMask[i] === 1);
        if (isDevelopingOrInflow) {
          const norm = Math.max(0, Math.min(1, (nwpFut - initFloor) / initSpan));
          const newAlpha = Math.round(Math.min(210, 68 + 142 * Math.pow(norm, 0.72)) * nwpInfluence * 0.78 * dw);
          if (newAlpha > 4 && newAlpha > modAdvA * 0.85) {
            const rgb = sampleHarmonizedColor(norm, paletteStops);
            initDst[o] = rgb[0];
            initDst[o + 1] = rgb[1];
            initDst[o + 2] = rgb[2];
            initDst[o + 3] = newAlpha;
            hasInit = true;
          }
        }
      }
    }

    nwpCalCtx.putImageData(outImg, 0, 0);
    if (hasInit) {
      nwpInitCtx.putImageData(initImg, 0, 0);
    }
    return { ready: r0 && r1, canvas: nwpCalCanvas, initCanvas: hasInit ? nwpInitCanvas : null, maxZ };
  }

  // Hybrid future radar renderer:
  // Combines curved multi-frame + 700 hPa steered radar advection with pixel-coupled NWP
  // confirmation, tendency modulation, and softly feathered new-storm initiation.
  M.drawBlendedFutureRadarFrame = function (ctx, offsetMin, opacity, onReady) {
    const isBlend = (state.radarForecastKind === "blend") && Boolean(state.radarNwpTpl);
    const anchors = M.getOpticalFlowAnchorFrames();
    let advRes = { ready: true, canvas: null, nowCanvas: null, advData: null, oobMask: null };
    if (anchors) {
      advRes = renderAdvectedCanvas(anchors, offsetMin, onReady);
    }

    if (ctx) ctx.clearRect(0, 0, state.width, state.height);

    let outCanvas = advRes.canvas;
    let initCanvas = null;
    let nwpMaxZ = 6;
    let nwpReady = true;
    if (isBlend && advRes.advData) {
      const coupled = renderPhysicsCoupledBlend(advRes, offsetMin, onReady);
      nwpReady = coupled.ready;
      if (coupled.canvas) {
        outCanvas = coupled.canvas;
        initCanvas = coupled.initCanvas;
        nwpMaxZ = coupled.maxZ || 6;
      }
    }

    if (ctx && initCanvas) {
      const initBlur = nwpMaxZ >= 8 ? 1.8 : 3.2;
      ctx.save();
      ctx.globalAlpha = opacity;
      ctx.imageSmoothingEnabled = true;
      ctx.filter = "blur(" + initBlur.toFixed(1) + "px)";
      ctx.drawImage(initCanvas, 0, 0, state.width, state.height);
      ctx.restore();
    }

    if (ctx && outCanvas) {
      // Zoom-aware S-PROG smoothing: stays crisp (<=0.45px) on continental views so thin bands never wash out
      const maxBlur = Math.max(0.45, Math.min(1.6, (state.zoom - 2.5) * 0.25));
      const sprogBlur = Math.min(maxBlur, (offsetMin / 120.0) * maxBlur);
      const decayFactor = isBlend ? 1.0 : Math.max(0.80, 1.0 - (offsetMin / 120.0) * 0.18);
      ctx.save();
      ctx.globalAlpha = opacity * decayFactor;
      ctx.imageSmoothingEnabled = true;
      if (sprogBlur > 0.25) {
        ctx.filter = "blur(" + sprogBlur.toFixed(2) + "px)";
      }
      ctx.drawImage(outCanvas, 0, 0, state.width, state.height);
      ctx.restore();
    } else if (ctx && !anchors && !isBlend) {
      if (M.isSingleImageWmsTemplate(state.radarTpl)) {
        if (!state.wmsView) state.wmsView = M.computeWmsView();
        return M.drawSingleImageWmsLayer(ctx, state.radarTpl, state.wmsView, opacity, true, onReady, 0);
      }
      return M.drawTileLayer(ctx, state.radarTpl, state.radarMaxZoom, opacity, true, onReady, false, true, 0);
    }

    return advRes.ready && (!isBlend || nwpReady);
  };

  M.drawAdvectedRadarFrame = M.drawBlendedFutureRadarFrame;
})();
