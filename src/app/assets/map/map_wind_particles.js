(function () {
  "use strict";

  const M = window.PlasmaCastMap;
  const { state, heatCtx, partCtx, PARTICLE_COUNT } = M;

  const WIND_BG_STOPS = [
    [0, [14, 165, 233, 25]],
    [3.5, [34, 197, 94, 70]],
    [7, [250, 204, 21, 110]],
    [12, [249, 115, 22, 145]],
    [18, [236, 72, 153, 180]],
  ];

  const POLLEN_STOPS = [
    [0, [134, 239, 172, 0]],
    [5, [134, 239, 172, 105]],
    [25, [250, 204, 21, 155]],
    [80, [249, 115, 22, 190]],
    [200, [220, 38, 38, 210]],
  ];

  const COMPASS_DIRS = [
    "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
    "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW",
  ];

  function cubic1D(p0, p1, p2, p3, t) {
    const t2 = t * t;
    const t3 = t2 * t;
    const val = 0.5 * (
      (2 * p1) +
      (-p0 + p2) * t +
      (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 +
      (-p0 + 3 * p1 - 3 * p2 + p3) * t3
    );
    return Math.max(Math.min(p1, p2), Math.min(Math.max(p1, p2), val));
  }

  M.sampleGrid = function (grid, arr, lat, lon) {
    if (!grid || !arr || arr.length === 0) return null;
    const { rows, cols } = grid;
    const latSpan = grid.north - grid.south;
    if (latSpan <= 0) return null;

    const lonSpan = (typeof grid.lonSpan === "number" && grid.lonSpan > 0)
      ? grid.lonSpan
      : ((grid.east - grid.west) > 0 ? (grid.east - grid.west) : (grid.east - grid.west + 360));
    let dLon = ((lon - grid.west) % 360 + 360) % 360;
    if (lonSpan >= 359.5) dLon = ((lon + 180) % 360 + 360) % 360;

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
      rVals[j + 1] = cubic1D(at(r1 + j, c1 - 1), at(r1 + j, c1), at(r1 + j, c1 + 1), at(r1 + j, c1 + 2), tx);
    }
    return cubic1D(rVals[0], rVals[1], rVals[2], rVals[3], ty);
  };

  M.sampleHoverReadout = function (sx, sy) {
    if (state.layerKind !== "weatherGrid" && state.layerKind !== "aqGrid") return null;
    const activeGrid = state.layerKind === "aqGrid" ? state.aqGridData : state.gridData;
    if (!activeGrid || !activeGrid.frames || activeGrid.frames.length === 0) return null;

    const idx = Math.max(0, Math.min(activeGrid.frames.length - 1, state.forecastFrameIndex));
    const frame = activeGrid.frames[idx];
    const ll = M.screenToLatLon(sx, sy);

    if (state.layerMode === "wind") {
      const u = M.sampleGrid(activeGrid, frame.u, ll.lat, ll.lon);
      const v = M.sampleGrid(activeGrid, frame.v, ll.lat, ll.lon);
      if (u === null || v === null) return null;
      const speedMs = Math.hypot(u, v);
      const speedVal = state.isImperial ? Math.round(speedMs * 2.236936) : Math.round(speedMs * 3.6);
      const unit = state.isImperial ? "mph" : "km/h";
      // Meteorological "from" direction in degrees
      const fromDeg = (Math.atan2(-u, -v) * 180 / Math.PI + 360) % 360;
      const compass = COMPASS_DIRS[Math.round(fromDeg / 22.5) % 16];
      return { x: sx, y: sy, text: speedVal + " " + unit + " " + compass };
    }

    if (state.layerMode === "pollen") {
      const val = M.sampleGrid(activeGrid, frame.pollen, ll.lat, ll.lon);
      if (val === null) return null;
      const rounded = Math.max(0, Math.round(val));
      const cat = rounded >= 150 ? "Very High" : (rounded >= 60 ? "High" : (rounded >= 15 ? "Moderate" : "Low"));
      return { x: sx, y: sy, text: rounded + " grains/m³ • " + cat };
    }
    return null;
  };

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

  M.drawHeatmapLayer = function () {
    heatCtx.clearRect(0, 0, state.width, state.height);
    if (state.layerKind === "radar" || state.layerKind === "overlay") return;

    const activeGrid = state.layerKind === "aqGrid" ? state.aqGridData : state.gridData;
    if (!activeGrid || !activeGrid.frames || activeGrid.frames.length === 0) return;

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
        const ll = M.screenToLatLon(sx, sy);
        let rgba = [0, 0, 0, 0];

        if (mode === "pollen") {
          const val = M.sampleGrid(activeGrid, frame.pollen, ll.lat, ll.lon);
          if (val !== null) rgba = lerpColor(POLLEN_STOPS, val);
        } else if (mode === "wind") {
          const u = M.sampleGrid(activeGrid, frame.u, ll.lat, ll.lon);
          const v = M.sampleGrid(activeGrid, frame.v, ll.lat, ll.lon);
          if (u !== null && v !== null) rgba = lerpColor(WIND_BG_STOPS, Math.hypot(u, v));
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
  };

  // Animated Wind Particle Engine (silky lifecycle-tapered, speed-weighted streamlines)
  const particles = [];
  function resetParticle(p) {
    p.x = Math.random() * state.width;
    p.y = Math.random() * state.height;
    p.age = 0;
    p.maxAge = 65 + Math.floor(Math.random() * 65);
  }
  for (let i = 0; i < PARTICLE_COUNT; i++) {
    const p = { x: 0, y: 0, age: 0, maxAge: 90 };
    resetParticle(p);
    p.age = Math.floor(Math.random() * p.maxAge);
    particles.push(p);
  }

  M.stepWindParticles = function () {
    if (state.layerMode !== "wind" || !state.gridData || !state.gridData.frames || state.gridData.frames.length === 0) {
      partCtx.clearRect(0, 0, state.width, state.height);
      return;
    }

    const idx = Math.max(0, Math.min(state.gridData.frames.length - 1, state.forecastFrameIndex));
    const frame = state.gridData.frames[idx];

    partCtx.save();
    partCtx.globalCompositeOperation = "destination-in";
    partCtx.fillStyle = "rgba(0, 0, 0, 0.92)";
    partCtx.fillRect(0, 0, state.width, state.height);
    partCtx.restore();

    partCtx.lineCap = "round";

    const speedFactor = 0.24;
    for (let i = 0; i < particles.length; i++) {
      const p = particles[i];
      p.age++;
      if (p.age >= p.maxAge || p.x < 0 || p.x > state.width || p.y < 0 || p.y > state.height) {
        resetParticle(p);
        continue;
      }

      const ll = M.screenToLatLon(p.x, p.y);
      const u = M.sampleGrid(state.gridData, frame.u, ll.lat, ll.lon);
      const v = M.sampleGrid(state.gridData, frame.v, ll.lat, ll.lon);
      if (u === null || v === null) {
        resetParticle(p);
        continue;
      }

      const speed = Math.hypot(u, v);
      const nx = p.x + u * speedFactor;
      const ny = p.y - v * speedFactor;

      // Smooth fade-in and fade-out across particle lifecycle
      const lifeAlpha = Math.sin(Math.PI * (p.age / p.maxAge));
      let rgb = "125, 211, 252";
      let baseAlpha = 0.85;
      if (speed > 18) { rgb = "244, 114, 182"; baseAlpha = 0.96; }
      else if (speed > 12) { rgb = "251, 146, 60"; baseAlpha = 0.94; }
      else if (speed > 7) { rgb = "250, 204, 21"; baseAlpha = 0.92; }
      else if (speed > 3.5) { rgb = "74, 222, 128"; baseAlpha = 0.90; }

      partCtx.lineWidth = 1.05 + Math.min(1.05, speed / 18.0);
      partCtx.strokeStyle = "rgba(" + rgb + ", " + (baseAlpha * lifeAlpha).toFixed(3) + ")";
      partCtx.beginPath();
      partCtx.moveTo(p.x, p.y);
      partCtx.lineTo(nx, ny);
      partCtx.stroke();

      p.x = nx;
      p.y = ny;
    }
  };
})();
