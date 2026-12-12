(function () {
  "use strict";

  const M = window.PlasmaCastMap;
  const { state, hudCtx } = M;

  function drawCityBadge(x, y, name, tempShort, isActive, nowMs) {
    const label = tempShort ? (name + "  " + tempShort) : name;
    if (isActive) {
      // Subtle pulsing outer halo around active city pin
      const pulse = state.reducedMotion ? 0.5 : (0.5 + 0.5 * Math.sin((nowMs || 0) * 0.0022));
      const haloR = 9.5 + pulse * 5.5;
      const haloA = 0.34 - pulse * 0.20;

      hudCtx.beginPath();
      hudCtx.arc(x, y, haloR, 0, Math.PI * 2);
      hudCtx.fillStyle = "rgba(61, 174, 233, " + haloA.toFixed(3) + ")";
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

    // Soft drop shadow for legibility over bright radar / temperature / dust overlays
    hudCtx.save();
    hudCtx.shadowColor = "rgba(0, 0, 0, 0.44)";
    hudCtx.shadowBlur = 8;
    hudCtx.shadowOffsetX = 0;
    hudCtx.shadowOffsetY = 2;
    hudCtx.fillStyle = isActive
      ? (state.isDark ? "rgba(18, 22, 31, 0.90)" : "rgba(255, 255, 255, 0.94)")
      : (state.isDark ? "rgba(18, 24, 34, 0.80)" : "rgba(255, 255, 255, 0.88)");
    hudCtx.beginPath();
    hudCtx.roundRect(rx, ry, boxW, boxH, 6);
    hudCtx.fill();
    hudCtx.restore();

    hudCtx.strokeStyle = isActive
      ? (state.isDark ? "rgba(61, 174, 233, 0.55)" : "rgba(61, 174, 233, 0.65)")
      : (state.isDark ? "rgba(255,255,255,0.18)" : "rgba(0,0,0,0.16)");
    hudCtx.lineWidth = 1;
    hudCtx.beginPath();
    hudCtx.roundRect(rx, ry, boxW, boxH, 6);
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

  function drawHoverReadoutPill(readout) {
    if (!readout || !readout.text) return;
    hudCtx.font = "600 11.5px system-ui, sans-serif";
    const textW = hudCtx.measureText(readout.text).width;
    const padX = 14;
    const boxW = textW + padX;
    const boxH = 24;

    let bx = readout.x + 14;
    let by = readout.y - boxH - 10;
    if (bx + boxW > state.width - 12) bx = readout.x - boxW - 14;
    if (by < 56) by = readout.y + 16;

    hudCtx.save();
    hudCtx.shadowColor = "rgba(0, 0, 0, 0.4)";
    hudCtx.shadowBlur = 10;
    hudCtx.shadowOffsetY = 2;
    hudCtx.fillStyle = state.isDark ? "rgba(15, 20, 30, 0.90)" : "rgba(255, 255, 255, 0.94)";
    hudCtx.beginPath();
    hudCtx.roundRect(bx, by, boxW, boxH, 7);
    hudCtx.fill();
    hudCtx.restore();

    hudCtx.strokeStyle = state.isDark ? "rgba(125, 211, 252, 0.45)" : "rgba(14, 116, 144, 0.35)";
    hudCtx.lineWidth = 1;
    hudCtx.beginPath();
    hudCtx.roundRect(bx, by, boxW, boxH, 7);
    hudCtx.stroke();

    hudCtx.fillStyle = state.isDark ? "#f8fafc" : "#0f172a";
    hudCtx.fillText(readout.text, bx + padX * 0.5, by + 16);
  }

  M.findHitSavedCity = function (mx, my) {
    for (let i = state.savedCityHitboxes.length - 1; i >= 0; i--) {
      const h = state.savedCityHitboxes[i];
      if (Math.hypot(mx - h.cx, my - h.cy) <= 13) return h;
      if (mx >= h.x && mx <= h.x + h.w && my >= h.y && my <= h.y + h.h) return h;
    }
    return null;
  };

  M.drawHudLayer = function (nowMs) {
    hudCtx.clearRect(0, 0, state.width, state.height);
    state.savedCityHitboxes = [];

    let activeTempShort = "";
    const pins = Array.isArray(state.savedCities) ? state.savedCities : [];
    for (let i = 0; i < pins.length; i++) {
      const p = pins[i];
      if (!p || typeof p.lat !== "number" || typeof p.lon !== "number") continue;
      if (p.isActive) {
        activeTempShort = p.tempShort || "";
        continue;
      }
      const sp = M.latLonToScreen(p.lat, p.lon);
      if (sp.x < -120 || sp.x > state.width + 120 || sp.y < -40 || sp.y > state.height + 40) continue;
      const box = drawCityBadge(sp.x, sp.y, p.name || "", p.tempShort || "", false, nowMs);
      if (box) {
        box.index = p.index;
        state.savedCityHitboxes.push(box);
      }
    }

    const pos = M.latLonToScreen(state.cityLat, state.cityLon);
    if (pos.x >= -40 && pos.x <= state.width + 40 && pos.y >= -40 && pos.y <= state.height + 40) {
      drawCityBadge(pos.x, pos.y, state.cityName || "", activeTempShort, true, nowMs);
    }

    if (state.inspectPin) {
      const pin = M.latLonToScreen(state.inspectPin.lat, state.inspectPin.lon);
      if (pin.x >= -40 && pin.x <= state.width + 40 && pin.y >= -40 && pin.y <= state.height + 40) {
        hudCtx.beginPath();
        hudCtx.arc(pin.x, pin.y, 13, 0, Math.PI * 2);
        hudCtx.fillStyle = "rgba(249, 115, 22, 0.28)";
        hudCtx.fill();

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

    if (state.hoverReadout) {
      drawHoverReadoutPill(state.hoverReadout);
    }
  };
})();
