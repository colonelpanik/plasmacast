import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.colonelpanik.plasmacast.core

Rectangle {
    id: root

    required property WeatherController controller
    property string activeTab: "temp" // "temp" | "precip" | "wind" | "models"
    property string modelMetric: "temp" // "temp" | "precip"
    property int spanHours: 24 // 24 | 48
    property int hoveredIndex: -1

    readonly property bool isDark: Kirigami.Theme.backgroundColor.hslLightness < 0.5
    readonly property bool isImperial: controller && controller.settings ? controller.settings.isImperial : false
    readonly property var fullSeries: controller ? controller.hourlyChartSeries : []
    readonly property var series: {
        const arr = fullSeries || []
        if (arr.length === 0) return []
        const out = []
        for (let i = 0; i < arr.length; ++i) {
            const hrs = (typeof arr[i].hoursFromStart === "number") ? arr[i].hoursFromStart : i
            if (hrs <= spanHours + 0.01) {
                out.push(arr[i])
            }
        }
        return out
    }

    radius: 12
    color: Qt.alpha(Kirigami.Theme.alternateBackgroundColor, 0.65)
    border.color: Qt.alpha(Kirigami.Theme.textColor, 0.1)
    implicitHeight: chartCol.implicitHeight + Kirigami.Units.largeSpacing * 2

    function precipColor(ptype) {
        if (ptype === "snow") return "#e0f2fe"
        if (ptype === "sleet") return "#c084fc"
        if (ptype === "storm") return "#f59e0b"
        return "#38bdf8"
    }

    function windColor(speedVal) {
        // Normalize to km/h thresholds
        const kmh = isImperial ? (speedVal * 1.60934) : speedVal
        if (kmh >= 55) return "#f472b6"
        if (kmh >= 38) return "#fb923c"
        if (kmh >= 24) return "#facc15"
        if (kmh >= 12) return "#4ade80"
        return "#7dd3fc"
    }

    function openModelsTab() {
        activeTab = "models"
        hoveredIndex = -1
        if (controller && (!controller.modelComparisonData || !controller.modelComparisonData.valid)) {
            controller.fetchModelComparison()
        }
        chartCanvas.requestPaint()
    }

    onSeriesChanged: chartCanvas.requestPaint()
    onActiveTabChanged: chartCanvas.requestPaint()
    onModelMetricChanged: chartCanvas.requestPaint()
    onSpanHoursChanged: {
        hoveredIndex = -1
        chartCanvas.requestPaint()
    }
    onHoveredIndexChanged: chartCanvas.requestPaint()
    onIsDarkChanged: chartCanvas.requestPaint()

    Connections {
        target: root.controller
        function onWeatherChanged() { chartCanvas.requestPaint() }
        function onModelComparisonChanged() { chartCanvas.requestPaint() }
    }

    ColumnLayout {
        id: chartCol
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.smallSpacing

        // Header: Google-style mode tabs + 24h/48h toggle
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            RowLayout {
                spacing: 4
                QQC2.ToolButton {
                    text: "Temperature"
                    checkable: true
                    checked: root.activeTab === "temp"
                    onClicked: { root.activeTab = "temp"; root.hoveredIndex = -1 }
                }
                QQC2.ToolButton {
                    text: "Precipitation"
                    checkable: true
                    checked: root.activeTab === "precip"
                    onClicked: { root.activeTab = "precip"; root.hoveredIndex = -1 }
                }
                QQC2.ToolButton {
                    text: "Wind"
                    checkable: true
                    checked: root.activeTab === "wind"
                    onClicked: { root.activeTab = "wind"; root.hoveredIndex = -1 }
                }
                QQC2.ToolButton {
                    text: "Models"
                    checkable: true
                    checked: root.activeTab === "models"
                    onClicked: root.openModelsTab()
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.text: "Compare ECMWF, GFS, DWD ICON, Météo-France, and GEM forecasts"
                }
            }

            Item { Layout.fillWidth: true }

            // Sub-toggle when on Models tab
            RowLayout {
                visible: root.activeTab === "models"
                spacing: 2
                QQC2.ToolButton {
                    text: "Temp"
                    checkable: true
                    checked: root.modelMetric === "temp"
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    onClicked: root.modelMetric = "temp"
                }
                QQC2.ToolButton {
                    text: "Precip"
                    checkable: true
                    checked: root.modelMetric === "precip"
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    onClicked: root.modelMetric = "precip"
                }
            }

            // 24h / 48h toggle
            RowLayout {
                spacing: 2
                QQC2.ToolButton {
                    text: "24h"
                    checkable: true
                    checked: root.spanHours === 24
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    onClicked: root.spanHours = 24
                }
                QQC2.ToolButton {
                    text: "48h"
                    checkable: true
                    checked: root.spanHours === 48
                    font.pointSize: Kirigami.Theme.smallFont.pointSize
                    onClicked: root.spanHours = 48
                }
            }
        }

        // Interactive hover readout strip + key legends
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            QQC2.Label {
                Layout.fillWidth: true
                font.pointSize: Kirigami.Theme.smallFont.pointSize
                font.bold: root.hoveredIndex >= 0
                opacity: root.hoveredIndex >= 0 ? 0.96 : 0.72
                elide: Text.ElideRight
                text: {
                    if (root.activeTab === "models") {
                        if (root.controller && root.controller.modelComparisonLoading) {
                            return "Fetching ECMWF, GFS, ICON, Météo-France & GEM models..."
                        }
                        const mc = root.controller ? root.controller.modelComparisonData : null
                        if (!mc || !mc.valid || !mc.models || mc.models.length === 0) {
                            return "Multi-model comparison unavailable — click Models to retry"
                        }
                        const idx = root.hoveredIndex >= 0 ? root.hoveredIndex : 0
                        const lbl = (mc.fullLabels && idx < mc.fullLabels.length) ? mc.fullLabels[idx] : ""
                        const unit = root.modelMetric === "temp"
                            ? (root.isImperial ? "°F" : "°C")
                            : (root.isImperial ? " in" : " mm")
                        let parts = [lbl]
                        for (let m = 0; m < mc.models.length; ++m) {
                            const mod = mc.models[m]
                            const arr = root.modelMetric === "temp" ? mod.temps : mod.precips
                            if (arr && idx < arr.length && arr[idx] !== null && arr[idx] !== undefined) {
                                parts.push(mod.name + " " + arr[idx] + unit)
                            }
                        }
                        return parts.join("  •  ")
                    }

                    const arr = root.series
                    if (!arr || arr.length === 0) {
                        return "Waiting for hourly forecast..."
                    }
                    const idx = (root.hoveredIndex >= 0 && root.hoveredIndex < arr.length) ? root.hoveredIndex : 0
                    const pt = arr[idx]
                    const tUnit = root.isImperial ? "°F" : "°C"
                    const wUnit = root.isImperial ? " mph" : " km/h"
                    const pUnit = root.isImperial ? " in" : " mm"
                    const dayStr = pt.isDay ? "Day" : "Night"
                    const prefix = root.hoveredIndex >= 0 ? pt.fullTimeLabel : ("Hover curve to inspect  •  " + pt.fullTimeLabel)

                    if (root.activeTab === "precip") {
                        const kind = pt.precipType === "snow" ? "Snow"
                            : (pt.precipType === "sleet" ? "Sleet"
                               : (pt.precipType === "storm" ? "Storm" : "Rain"))
                        return prefix + "  •  " + kind + " "
                            + pt.precipProb + "% (" + pt.precipAmount.toFixed(root.isImperial ? 2 : 1) + pUnit + ")"
                            + "  •  " + Math.round(pt.temp) + tUnit
                    }
                    if (root.activeTab === "wind") {
                        return prefix + "  •  Wind " + Math.round(pt.windSpeed) + wUnit + " " + pt.windCompass
                            + " (Gusts " + Math.round(pt.windGust) + wUnit + ")"
                    }
                    // Temperature tab
                    let s = prefix + "  •  " + Math.round(pt.temp) + tUnit
                        + " (Feels " + Math.round(pt.feelsLike) + tUnit + ")"
                        + "  •  " + dayStr
                    if (pt.precipProb > 0) {
                        s += "  •  Precip " + pt.precipProb + "%"
                    }
                    s += "  •  " + Math.round(pt.windSpeed) + wUnit + " " + pt.windCompass
                    return s
                }
            }
        }

        // Model color legend chips (shown on Models tab)
        Flow {
            visible: root.activeTab === "models" && root.controller && root.controller.modelComparisonData
                     && Boolean(root.controller.modelComparisonData.valid)
            Layout.fillWidth: true
            spacing: 12

            Repeater {
                model: root.controller && root.controller.modelComparisonData && root.controller.modelComparisonData.models
                    ? root.controller.modelComparisonData.models : []
                delegate: RowLayout {
                    required property var modelData
                    spacing: 5
                    Rectangle {
                        Layout.preferredWidth: 12
                        Layout.preferredHeight: 3
                        radius: 2
                        color: modelData.color || "#38bdf8"
                    }
                    QQC2.Label {
                        text: modelData.name || ""
                        font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                        opacity: 0.85
                    }
                }
            }
        }

        // Interactive Canvas Plot
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: 215

            QQC2.BusyIndicator {
                anchors.centerIn: parent
                visible: root.activeTab === "models" && root.controller && root.controller.modelComparisonLoading
                running: visible
                z: 5
            }

            Canvas {
                id: chartCanvas
                anchors.fill: parent
                renderTarget: Canvas.FramebufferObject
                renderStrategy: Canvas.Cooperative

                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()

                onPaint: {
                    const ctx = getContext("2d")
                    const W = width
                    const H = height
                    if (W <= 10 || H <= 10) return
                    ctx.clearRect(0, 0, W, H)

                    const padL = 38
                    const padR = 16
                    const padT = 26
                    const padB = 34
                    const plotW = Math.max(10, W - padL - padR)
                    const plotH = Math.max(10, H - padT - padB)
                    const palette = {
                        text: root.isDark ? "rgba(241, 245, 249, 0.85)" : "rgba(15, 23, 42, 0.85)",
                        muted: root.isDark ? "rgba(203, 213, 225, 0.55)" : "rgba(51, 65, 85, 0.58)",
                        grid: root.isDark ? "rgba(255, 255, 255, 0.08)" : "rgba(15, 23, 42, 0.09)",
                        hairline: root.isDark ? "rgba(255,255,255,0.42)" : "rgba(15,23,42,0.35)"
                    }

                    function fillTopRounded(x, y, w, h, r) {
                        const rad = Math.min(r, w * 0.5, h)
                        ctx.beginPath()
                        ctx.moveTo(x, y + h)
                        ctx.lineTo(x, y + rad)
                        ctx.quadraticCurveTo(x, y, x + rad, y)
                        ctx.lineTo(x + w - rad, y)
                        ctx.quadraticCurveTo(x + w, y, x + w, y + rad)
                        ctx.lineTo(x + w, y + h)
                        ctx.closePath()
                        ctx.fill()
                    }

                    function drawHorizontalGrid(steps, labelFn) {
                        ctx.font = "11px system-ui, sans-serif"
                        ctx.textAlign = "right"
                        ctx.textBaseline = "middle"
                        for (let g = 0; g <= steps; ++g) {
                            const frac = g / steps
                            const gy = padT + plotH * (1 - frac)
                            ctx.strokeStyle = palette.grid
                            ctx.lineWidth = 1
                            ctx.beginPath()
                            ctx.moveTo(padL, gy)
                            ctx.lineTo(W - padR, gy)
                            ctx.stroke()
                            ctx.fillStyle = palette.muted
                            ctx.fillText(labelFn(frac, g), padL - 6, gy)
                        }
                    }

                    function drawHoverHairline(hx) {
                        ctx.strokeStyle = palette.hairline
                        ctx.lineWidth = 1
                        ctx.beginPath()
                        ctx.moveTo(hx, padT)
                        ctx.lineTo(hx, padT + plotH)
                        ctx.stroke()
                    }

                    function drawMiniSun(cx, cy, color) {
                        ctx.save()
                        ctx.fillStyle = color
                        ctx.strokeStyle = color
                        ctx.lineWidth = 1.1
                        ctx.beginPath()
                        ctx.arc(cx, cy, 2.3, 0, Math.PI * 2)
                        ctx.fill()
                        for (let r = 0; r < 8; ++r) {
                            const a = (r * Math.PI) / 4
                            ctx.beginPath()
                            ctx.moveTo(cx + Math.cos(a) * 3.4, cy + Math.sin(a) * 3.4)
                            ctx.lineTo(cx + Math.cos(a) * 4.8, cy + Math.sin(a) * 4.8)
                            ctx.stroke()
                        }
                        ctx.restore()
                    }

                    function drawMiniMoon(cx, cy, color) {
                        ctx.save()
                        ctx.fillStyle = color
                        ctx.beginPath()
                        ctx.arc(cx, cy, 3.8, 0.35 * Math.PI, 1.65 * Math.PI, false)
                        ctx.arc(cx + 1.9, cy - 0.6, 3.1, 1.48 * Math.PI, 0.52 * Math.PI, true)
                        ctx.closePath()
                        ctx.fill()
                        ctx.restore()
                    }

                    function drawHoverCallout(hx, anchorY, line1, line2, accentColor) {
                        ctx.save()
                        ctx.font = "600 11px system-ui, sans-serif"
                        const w1 = ctx.measureText(line1).width
                        ctx.font = "500 10px system-ui, sans-serif"
                        const w2 = line2 ? ctx.measureText(line2).width : 0
                        const padX = 9
                        const boxW = Math.max(w1, w2) + padX * 2
                        const boxH = line2 ? 34 : 22

                        let bx = hx + 10
                        if (bx + boxW > W - padR) bx = hx - boxW - 10
                        bx = Math.max(padL + 2, Math.min(W - padR - boxW - 2, bx))

                        let by = anchorY - boxH * 0.5
                        by = Math.max(padT + 4, Math.min(padT + plotH - boxH - 4, by))

                        ctx.fillStyle = root.isDark ? "rgba(15, 20, 30, 0.92)" : "rgba(255, 255, 255, 0.95)"
                        ctx.strokeStyle = accentColor || palette.hairline
                        ctx.lineWidth = 1.1
                        const r = 6
                        ctx.beginPath()
                        ctx.moveTo(bx + r, by)
                        ctx.lineTo(bx + boxW - r, by)
                        ctx.quadraticCurveTo(bx + boxW, by, bx + boxW, by + r)
                        ctx.lineTo(bx + boxW, by + boxH - r)
                        ctx.quadraticCurveTo(bx + boxW, by + boxH, bx + boxW - r, by + boxH)
                        ctx.lineTo(bx + r, by + boxH)
                        ctx.quadraticCurveTo(bx, by + boxH, bx, by + boxH - r)
                        ctx.lineTo(bx, by + r)
                        ctx.quadraticCurveTo(bx, by, bx + r, by)
                        ctx.closePath()
                        ctx.fill()
                        ctx.stroke()

                        ctx.textAlign = "left"
                        ctx.textBaseline = "top"
                        ctx.font = "600 11px system-ui, sans-serif"
                        ctx.fillStyle = palette.text
                        ctx.fillText(line1, bx + padX, by + 4)
                        if (line2) {
                            ctx.font = "500 10px system-ui, sans-serif"
                            ctx.fillStyle = palette.muted
                            ctx.fillText(line2, bx + padX, by + 18)
                        }
                        ctx.restore()
                    }

                    function drawDayNightBackdrop(arr, n, slotW) {
                        for (let i = 0; i < n; ++i) {
                            const x0 = padL + Math.max(0, (i - 0.5) * slotW)
                            const x1 = padL + Math.min(plotW, (i + 0.5) * slotW)
                            ctx.fillStyle = arr[i].isDay
                                ? (root.isDark ? "rgba(251, 191, 36, 0.055)" : "rgba(251, 191, 36, 0.13)")
                                : (root.isDark ? "rgba(15, 23, 42, 0.36)" : "rgba(30, 41, 59, 0.09)")
                            ctx.fillRect(x0, padT, x1 - x0, plotH)
                        }
                        ctx.font = "600 10px system-ui, sans-serif"
                        ctx.textAlign = "left"
                        ctx.textBaseline = "bottom"
                        for (let i = 1; i < n; ++i) {
                            if (arr[i].isSunrise || arr[i].isSunset) {
                                const tx = padL + (i - 0.5) * slotW
                                ctx.save()
                                ctx.strokeStyle = arr[i].isSunrise ? "rgba(251, 191, 36, 0.48)" : "rgba(147, 197, 253, 0.45)"
                                ctx.setLineDash([3, 3])
                                ctx.lineWidth = 1.2
                                ctx.beginPath()
                                ctx.moveTo(tx, padT)
                                ctx.lineTo(tx, padT + plotH)
                                ctx.stroke()
                                ctx.restore()

                                const timeLbl = arr[i].isSunrise
                                    ? (arr[i].sunriseLabel || "Rise")
                                    : (arr[i].sunsetLabel || "Set")
                                const accent = arr[i].isSunrise ? "#fbbf24" : "#93c5fd"
                                const tw = ctx.measureText(timeLbl).width
                                const totalW = 12 + tw
                                const startX = Math.max(padL + 4, Math.min(W - padR - totalW - 2, tx - totalW * 0.5))
                                if (arr[i].isSunrise) {
                                    drawMiniSun(startX + 4.5, padT - 10, accent)
                                } else {
                                    drawMiniMoon(startX + 4.5, padT - 10, accent)
                                }
                                ctx.fillStyle = accent
                                ctx.fillText(timeLbl, startX + 12, padT - 5)
                            }
                        }
                    }

                    function paintModelsTab() {
                        const mc = root.controller ? root.controller.modelComparisonData : null
                        if (!mc || !mc.valid || !mc.models || mc.models.length === 0) return
                        const n = Math.min(root.spanHours, mc.labels ? mc.labels.length : 0)
                        if (n < 2) return

                        let minV = 1e9, maxV = -1e9
                        for (let m = 0; m < mc.models.length; ++m) {
                            const vals = root.modelMetric === "temp" ? mc.models[m].temps : mc.models[m].precips
                            if (!vals) continue
                            for (let i = 0; i < Math.min(n, vals.length); ++i) {
                                const v = vals[i]
                                if (v !== null && v !== undefined && isFinite(v)) {
                                    if (v < minV) minV = v
                                    if (v > maxV) maxV = v
                                }
                            }
                        }
                        if (!isFinite(minV) || !isFinite(maxV)) return
                        if (root.modelMetric === "precip") {
                            minV = 0
                            maxV = Math.max(root.isImperial ? 0.25 : 5.0, maxV * 1.15)
                        } else {
                            const pad = Math.max(1.5, (maxV - minV) * 0.14)
                            minV -= pad
                            maxV += pad
                        }
                        const spanV = Math.max(0.1, maxV - minV)

                        drawHorizontalGrid(3, (frac) => {
                            const val = minV + spanV * frac
                            return root.modelMetric === "temp"
                                ? (Math.round(val) + "°")
                                : val.toFixed(root.isImperial ? 2 : 1)
                        })

                        for (let m = 0; m < mc.models.length; ++m) {
                            const mod = mc.models[m]
                            const vals = root.modelMetric === "temp" ? mod.temps : mod.precips
                            if (!vals) continue
                            ctx.strokeStyle = mod.color || "#38bdf8"
                            ctx.lineWidth = m === 0 ? 2.6 : 1.85
                            ctx.beginPath()
                            let started = false
                            for (let i = 0; i < Math.min(n, vals.length); ++i) {
                                const v = vals[i]
                                if (v === null || v === undefined || !isFinite(v)) { started = false; continue }
                                const px = padL + (i / (n - 1)) * plotW
                                const py = padT + plotH * (1 - (v - minV) / spanV)
                                if (!started) { ctx.moveTo(px, py); started = true } else ctx.lineTo(px, py)
                            }
                            ctx.stroke()
                        }

                        ctx.textAlign = "center"
                        ctx.textBaseline = "top"
                        ctx.fillStyle = palette.muted
                        const step = root.spanHours === 24 ? 3 : 6
                        for (let i = 0; i < n; i += step) {
                            ctx.fillText(mc.labels[i] || "", padL + (i / (n - 1)) * plotW, H - padB + 10)
                        }

                        if (root.hoveredIndex >= 0 && root.hoveredIndex < n) {
                            const hx = padL + (root.hoveredIndex / (n - 1)) * plotW
                            drawHoverHairline(hx)
                            let firstY = padT + plotH * 0.5
                            let summary = []
                            const unit = root.modelMetric === "temp"
                                ? (root.isImperial ? "°F" : "°C")
                                : (root.isImperial ? " in" : " mm")
                            for (let m = 0; m < mc.models.length; ++m) {
                                const mod = mc.models[m]
                                const vals = root.modelMetric === "temp" ? mod.temps : mod.precips
                                if (!vals || root.hoveredIndex >= vals.length) continue
                                const v = vals[root.hoveredIndex]
                                if (v === null || v === undefined || !isFinite(v)) continue
                                const hy = padT + plotH * (1 - (v - minV) / spanV)
                                if (summary.length === 0) firstY = hy
                                if (summary.length < 3) summary.push(mod.name + " " + v + unit)
                                ctx.beginPath()
                                ctx.arc(hx, hy, 3.8, 0, Math.PI * 2)
                                ctx.fillStyle = mod.color || "#38bdf8"
                                ctx.fill()
                                ctx.strokeStyle = "#ffffff"
                                ctx.lineWidth = 1.2
                                ctx.stroke()
                            }
                            const timeLbl = (mc.labels && root.hoveredIndex < mc.labels.length) ? mc.labels[root.hoveredIndex] : ""
                            drawHoverCallout(hx, firstY, timeLbl, summary.join(" · "), "#38bdf8")
                        }
                    }

                    function paintTempTab(arr, n, slotW) {
                        let minT = 1e9, maxT = -1e9
                        for (let i = 0; i < n; ++i) {
                            minT = Math.min(minT, arr[i].temp, arr[i].feelsLike)
                            maxT = Math.max(maxT, arr[i].temp, arr[i].feelsLike)
                        }
                        const pad = Math.max(2.0, (maxT - minT) * 0.22)
                        minT -= pad; maxT += pad
                        const spanT = Math.max(1.0, maxT - minT)

                        drawHorizontalGrid(3, (frac) => Math.round(minT + spanT * frac) + "°")

                        const feelsPts = []
                        for (let i = 0; i < n; ++i) {
                            feelsPts.push({ x: padL + i * slotW, y: padT + plotH * (1 - (arr[i].feelsLike - minT) / spanT) })
                        }

                        ctx.save()
                        ctx.strokeStyle = root.isDark ? "rgba(125, 211, 252, 0.48)" : "rgba(2, 132, 199, 0.45)"
                        ctx.setLineDash([4, 4])
                        ctx.lineWidth = 1.6
                        ctx.beginPath()
                        ctx.moveTo(feelsPts[0].x, feelsPts[0].y)
                        for (let i = 0; i < feelsPts.length - 1; ++i) {
                            ctx.quadraticCurveTo(
                                feelsPts[i].x,
                                feelsPts[i].y,
                                (feelsPts[i].x + feelsPts[i + 1].x) * 0.5,
                                (feelsPts[i].y + feelsPts[i + 1].y) * 0.5
                            )
                        }
                        ctx.lineTo(feelsPts[feelsPts.length - 1].x, feelsPts[feelsPts.length - 1].y)
                        ctx.stroke()
                        ctx.restore()

                        const pts = []
                        for (let i = 0; i < n; ++i) {
                            pts.push({ x: padL + i * slotW, y: padT + plotH * (1 - (arr[i].temp - minT) / spanT) })
                        }

                        const areaGrad = ctx.createLinearGradient(0, padT, 0, padT + plotH)
                        areaGrad.addColorStop(0.0, "rgba(245, 158, 11, 0.34)")
                        areaGrad.addColorStop(1.0, "rgba(245, 158, 11, 0.02)")

                        ctx.beginPath()
                        ctx.moveTo(pts[0].x, padT + plotH)
                        ctx.lineTo(pts[0].x, pts[0].y)
                        for (let i = 0; i < pts.length - 1; ++i) {
                            ctx.quadraticCurveTo(pts[i].x, pts[i].y, (pts[i].x + pts[i + 1].x) * 0.5, (pts[i].y + pts[i + 1].y) * 0.5)
                        }
                        ctx.lineTo(pts[pts.length - 1].x, pts[pts.length - 1].y)
                        ctx.lineTo(pts[pts.length - 1].x, padT + plotH)
                        ctx.closePath()
                        ctx.fillStyle = areaGrad
                        ctx.fill()

                        ctx.beginPath()
                        ctx.moveTo(pts[0].x, pts[0].y)
                        for (let i = 0; i < pts.length - 1; ++i) {
                            ctx.quadraticCurveTo(pts[i].x, pts[i].y, (pts[i].x + pts[i + 1].x) * 0.5, (pts[i].y + pts[i + 1].y) * 0.5)
                        }
                        ctx.lineTo(pts[pts.length - 1].x, pts[pts.length - 1].y)
                        ctx.strokeStyle = "#f59e0b"
                        ctx.lineWidth = 2.6
                        ctx.stroke()

                        const lblStep = Math.max(1, Math.round(n / 8))
                        ctx.font = "600 11px system-ui, sans-serif"
                        ctx.textAlign = "center"
                        ctx.textBaseline = "bottom"
                        for (let i = 0; i < n; i += lblStep) {
                            ctx.fillStyle = palette.text
                            ctx.fillText(Math.round(arr[i].temp) + "°", pts[i].x, Math.max(padT + 14, pts[i].y - 7))
                        }

                        const miniBarW = Math.min(22, Math.max(4, slotW * 0.5))
                        for (let i = 0; i < n; ++i) {
                            if (arr[i].precipProb >= 25) {
                                const bh = Math.max(3, (arr[i].precipProb / 100.0) * 24)
                                ctx.fillStyle = root.precipColor(arr[i].precipType)
                                ctx.globalAlpha = 0.65
                                ctx.fillRect(pts[i].x - miniBarW * 0.5, padT + plotH - bh, miniBarW, bh)
                                ctx.globalAlpha = 1.0
                            }
                        }

                        if (root.hoveredIndex >= 0 && root.hoveredIndex < n) {
                            const hp = pts[root.hoveredIndex]
                            const hpt = arr[root.hoveredIndex]
                            const tUnit = root.isImperial ? "°F" : "°C"
                            drawHoverHairline(hp.x)
                            ctx.beginPath()
                            ctx.arc(hp.x, hp.y, 4.5, 0, Math.PI * 2)
                            ctx.fillStyle = "#f59e0b"
                            ctx.fill()
                            ctx.strokeStyle = "#ffffff"
                            ctx.lineWidth = 1.8
                            ctx.stroke()

                            drawHoverCallout(
                                hp.x,
                                hp.y,
                                hpt.timeLabel + " • " + Math.round(hpt.temp) + tUnit,
                                "Feels " + Math.round(hpt.feelsLike) + tUnit + (hpt.precipProb > 0 ? (" · " + hpt.precipProb + "%") : ""),
                                "rgba(245, 158, 11, 0.7)"
                            )
                        }
                    }

                    function paintPrecipTab(arr, n, slotW) {
                        drawHorizontalGrid(4, (_frac, g) => (g * 25) + "%")
                        const bw = Math.min(34, Math.max(4, slotW * 0.66))
                        const lblStep = Math.max(1, Math.round(n / 12))
                        ctx.textAlign = "center"
                        for (let i = 0; i < n; ++i) {
                            const px = padL + i * slotW
                            const prob = Math.max(0, Math.min(100, arr[i].precipProb))
                            const bh = (prob / 100.0) * (plotH - 14)
                            const col = root.precipColor(arr[i].precipType)
                            if (bh > 1) {
                                ctx.fillStyle = col
                                ctx.globalAlpha = (i === root.hoveredIndex) ? 0.95 : 0.68
                                fillTopRounded(px - bw * 0.5, padT + plotH - bh, bw, bh, 4)
                                ctx.globalAlpha = 1.0
                            }
                            if (i % lblStep === 0 && prob >= 15) {
                                ctx.font = "600 10px system-ui, sans-serif"
                                ctx.textBaseline = "bottom"
                                ctx.fillStyle = col
                                ctx.fillText(prob + "%", px, padT + plotH - bh - 3)
                            }
                        }
                        if (root.hoveredIndex >= 0 && root.hoveredIndex < n) {
                            const hpt = arr[root.hoveredIndex]
                            const hx = padL + root.hoveredIndex * slotW
                            const hy = padT + plotH - (Math.max(0, Math.min(100, hpt.precipProb)) / 100.0) * (plotH - 14)
                            const pUnit = root.isImperial ? " in" : " mm"
                            drawHoverHairline(hx)
                            drawHoverCallout(
                                hx,
                                hy,
                                hpt.timeLabel + " • " + hpt.precipProb + "%",
                                hpt.precipAmount.toFixed(root.isImperial ? 2 : 1) + pUnit,
                                root.precipColor(hpt.precipType)
                            )
                        }
                    }

                    function paintWindTab(arr, n, slotW) {
                        let maxW = root.isImperial ? 20.0 : 30.0
                        for (let i = 0; i < n; ++i) {
                            maxW = Math.max(maxW, arr[i].windSpeed * 1.25, arr[i].windGust * 1.1)
                        }
                        drawHorizontalGrid(3, (frac) => String(Math.round(maxW * frac)))

                        const bw = Math.min(28, Math.max(4, slotW * 0.52))
                        const arrowStep = Math.max(1, Math.round(n / 12))
                        for (let i = 0; i < n; ++i) {
                            const px = padL + i * slotW
                            const spd = arr[i].windSpeed
                            const bh = Math.max(2, (spd / maxW) * (plotH - 36))
                            const col = root.windColor(spd)
                            const gh = Math.min(plotH - 28, (arr[i].windGust / maxW) * (plotH - 36))

                            if (gh > bh + 2) {
                                ctx.strokeStyle = col
                                ctx.globalAlpha = 0.45
                                ctx.lineWidth = 1.5
                                ctx.beginPath()
                                ctx.moveTo(px, padT + plotH - bh)
                                ctx.lineTo(px, padT + plotH - gh)
                                ctx.stroke()
                                ctx.globalAlpha = 1.0
                            }

                            ctx.fillStyle = col
                            ctx.globalAlpha = (i === root.hoveredIndex) ? 0.98 : 0.74
                            fillTopRounded(px - bw * 0.5, padT + plotH - bh, bw, bh, 4)
                            ctx.globalAlpha = 1.0

                            if (i % arrowStep === 0 || i === root.hoveredIndex) {
                                const ay = Math.max(padT + 14, padT + plotH - Math.max(bh, gh) - 18)
                                const rad = ((arr[i].windDirDeg + 180) * Math.PI) / 180.0
                                ctx.save()
                                ctx.translate(px, ay)
                                ctx.rotate(rad)
                                ctx.strokeStyle = col
                                ctx.fillStyle = col
                                ctx.lineWidth = 1.8
                                ctx.beginPath(); ctx.moveTo(0, 6); ctx.lineTo(0, -6); ctx.stroke()
                                ctx.beginPath(); ctx.moveTo(0, -7); ctx.lineTo(-4, -1); ctx.lineTo(4, -1); ctx.closePath(); ctx.fill()
                                ctx.restore()

                                ctx.font = "600 10px system-ui, sans-serif"
                                ctx.textAlign = "center"
                                ctx.textBaseline = "top"
                                ctx.fillStyle = palette.text
                                ctx.fillText(String(Math.round(spd)), px, ay + 8)
                            }
                        }
                        if (root.hoveredIndex >= 0 && root.hoveredIndex < n) {
                            const hpt = arr[root.hoveredIndex]
                            const hx = padL + root.hoveredIndex * slotW
                            const hy = padT + plotH - Math.max(2, (hpt.windSpeed / maxW) * (plotH - 36))
                            const wUnit = root.isImperial ? " mph" : " km/h"
                            drawHoverHairline(hx)
                            drawHoverCallout(
                                hx,
                                hy,
                                hpt.timeLabel + " • " + Math.round(hpt.windSpeed) + wUnit + " " + hpt.windCompass,
                                "Gusts " + Math.round(hpt.windGust) + wUnit,
                                root.windColor(hpt.windSpeed)
                            )
                        }
                    }

                    if (root.activeTab === "models") {
                        paintModelsTab()
                        return
                    }

                    const arr = root.series
                    const n = arr ? arr.length : 0
                    if (n < 2) return
                    const slotW = plotW / (n - 1)

                    drawDayNightBackdrop(arr, n, slotW)
                    if (root.activeTab === "temp") paintTempTab(arr, n, slotW)
                    else if (root.activeTab === "precip") paintPrecipTab(arr, n, slotW)
                    else if (root.activeTab === "wind") paintWindTab(arr, n, slotW)

                    ctx.font = "11px system-ui, sans-serif"
                    ctx.textAlign = "center"
                    ctx.textBaseline = "top"
                    ctx.fillStyle = palette.muted
                    const xStep = Math.max(1, Math.round(n / 8))
                    for (let i = 0; i < n; i += xStep) {
                        ctx.fillText(arr[i].timeLabel || "", padL + i * slotW, H - padB + 10)
                    }
                }
            }

            // Mouse hover / click scrub handler
            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.LeftButton
                cursorShape: Qt.CrossCursor

                function updateHover(mx) {
                    const padL = 38
                    const padR = 16
                    const plotW = Math.max(10, width - padL - padR)
                    const count = root.activeTab === "models"
                        ? Math.min(root.spanHours,
                                   root.controller && root.controller.modelComparisonData && root.controller.modelComparisonData.labels
                                       ? root.controller.modelComparisonData.labels.length : 0)
                        : (root.series ? root.series.length : 0)
                    if (count < 2) {
                        root.hoveredIndex = -1
                        return
                    }
                    const frac = Math.max(0, Math.min(1, (mx - padL) / plotW))
                    root.hoveredIndex = Math.round(frac * (count - 1))
                }

                onPositionChanged: (mouse) => updateHover(mouse.x)
                onPressed: (mouse) => updateHover(mouse.x)
                onExited: root.hoveredIndex = -1
            }
        }

        // Bottom legend footer (key for Day/Night, Feels-like, Rain/Snow/Sleet/Storm)
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            RowLayout {
                visible: root.activeTab === "temp"
                spacing: 12
                RowLayout {
                    spacing: 4
                    Rectangle { Layout.preferredWidth: 12; Layout.preferredHeight: 3; radius: 2; color: "#f59e0b" }
                    QQC2.Label { text: root.isImperial ? "Temp (°F)" : "Temp (°C)"; font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1); opacity: 0.72 }
                }
                RowLayout {
                    spacing: 4
                    Rectangle { Layout.preferredWidth: 12; Layout.preferredHeight: 2; color: "#7dd3fc"; opacity: 0.75 }
                    QQC2.Label { text: "Feels Like"; font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1); opacity: 0.72 }
                }
                RowLayout {
                    spacing: 4
                    Rectangle { Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: 2; color: Qt.alpha("#fbbf24", 0.25) }
                    QQC2.Label { text: "Day"; font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1); opacity: 0.72 }
                }
                RowLayout {
                    spacing: 4
                    Rectangle { Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: 2; color: Qt.alpha("#1e293b", 0.7) }
                    QQC2.Label { text: "Night"; font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1); opacity: 0.72 }
                }
            }

            RowLayout {
                visible: root.activeTab === "precip"
                spacing: 12
                RowLayout {
                    spacing: 4
                    Rectangle { Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: 2; color: "#38bdf8" }
                    QQC2.Label { text: "Rain"; font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1); opacity: 0.75 }
                }
                RowLayout {
                    spacing: 4
                    Rectangle { Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: 2; color: "#e0f2fe" }
                    QQC2.Label { text: "Snow"; font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1); opacity: 0.75 }
                }
                RowLayout {
                    spacing: 4
                    Rectangle { Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: 2; color: "#c084fc" }
                    QQC2.Label { text: "Sleet"; font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1); opacity: 0.75 }
                }
                RowLayout {
                    spacing: 4
                    Rectangle { Layout.preferredWidth: 10; Layout.preferredHeight: 10; radius: 2; color: "#f59e0b" }
                    QQC2.Label { text: "Storm"; font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1); opacity: 0.75 }
                }
            }

            RowLayout {
                visible: root.activeTab === "wind"
                spacing: 12
                QQC2.Label {
                    text: "Arrows show wind flow direction • Vertical ticks show peak gusts (" + (root.isImperial ? "mph" : "km/h") + ")"
                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                    opacity: 0.72
                }
            }

            RowLayout {
                visible: root.activeTab === "models"
                spacing: 12
                QQC2.Label {
                    text: "Open-Meteo Multi-Model Ensemble (ECMWF · GFS · DWD ICON · Météo-France · GEM)"
                    font.pointSize: Math.max(7, Kirigami.Theme.smallFont.pointSize - 1)
                    opacity: 0.72
                }
            }
        }
    }
}
