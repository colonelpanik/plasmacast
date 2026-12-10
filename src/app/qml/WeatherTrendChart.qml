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

    function precipGlyph(ptype) {
        if (ptype === "snow") return "❄"
        if (ptype === "sleet") return "🌨"
        if (ptype === "storm") return "⚡"
        return "💧"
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
                    const dayStr = pt.isDay ? "☀ Day" : "☾ Night"
                    const prefix = root.hoveredIndex >= 0 ? pt.fullTimeLabel : ("Hover curve to inspect  •  " + pt.fullTimeLabel)

                    if (root.activeTab === "precip") {
                        const kind = pt.precipType === "snow" ? "Snow"
                            : (pt.precipType === "sleet" ? "Sleet"
                               : (pt.precipType === "storm" ? "Storm" : "Rain"))
                        return prefix + "  •  " + root.precipGlyph(pt.precipType) + " " + kind + " "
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
                        s += "  •  " + root.precipGlyph(pt.precipType) + " " + pt.precipProb + "%"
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

                    const padL = 38
                    const padR = 16
                    const padT = 26
                    const padB = 34
                    const plotW = Math.max(10, W - padL - padR)
                    const plotH = Math.max(10, H - padT - padB)

                    const textCol = root.isDark ? "rgba(241, 245, 249, 0.85)" : "rgba(15, 23, 42, 0.85)"
                    const mutedCol = root.isDark ? "rgba(203, 213, 225, 0.55)" : "rgba(51, 65, 85, 0.58)"
                    const gridCol = root.isDark ? "rgba(255, 255, 255, 0.08)" : "rgba(15, 23, 42, 0.09)"

                    // --- MODELS TAB ---
                    if (root.activeTab === "models") {
                        const mc = root.controller ? root.controller.modelComparisonData : null
                        if (!mc || !mc.valid || !mc.models || mc.models.length === 0) return
                        const n = Math.min(root.spanHours, mc.labels ? mc.labels.length : 0)
                        if (n < 2) return

                        let minV = 1e9
                        let maxV = -1e9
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

                        // Horizontal gridlines & Y labels
                        ctx.font = "11px system-ui, sans-serif"
                        ctx.textAlign = "right"
                        ctx.textBaseline = "middle"
                        for (let g = 0; g <= 3; ++g) {
                            const frac = g / 3
                            const gy = padT + plotH * (1 - frac)
                            const val = minV + spanV * frac
                            ctx.strokeStyle = gridCol
                            ctx.lineWidth = 1
                            ctx.beginPath()
                            ctx.moveTo(padL, gy)
                            ctx.lineTo(W - padR, gy)
                            ctx.stroke()

                            ctx.fillStyle = mutedCol
                            const lbl = root.modelMetric === "temp"
                                ? (Math.round(val) + "°")
                                : val.toFixed(root.isImperial ? 2 : 1)
                            ctx.fillText(lbl, padL - 6, gy)
                        }

                        // Draw each model curve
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
                                if (v === null || v === undefined || !isFinite(v)) {
                                    started = false
                                    continue
                                }
                                const px = padL + (i / (n - 1)) * plotW
                                const py = padT + plotH * (1 - (v - minV) / spanV)
                                if (!started) {
                                    ctx.moveTo(px, py)
                                    started = true
                                } else {
                                    ctx.lineTo(px, py)
                                }
                            }
                            ctx.stroke()
                        }

                        // X-axis time labels
                        ctx.textAlign = "center"
                        ctx.textBaseline = "top"
                        ctx.fillStyle = mutedCol
                        const step = root.spanHours === 24 ? 3 : 6
                        for (let i = 0; i < n; i += step) {
                            const px = padL + (i / (n - 1)) * plotW
                            ctx.fillText(mc.labels[i] || "", px, H - padB + 10)
                        }

                        // Hover hairline
                        if (root.hoveredIndex >= 0 && root.hoveredIndex < n) {
                            const hx = padL + (root.hoveredIndex / (n - 1)) * plotW
                            ctx.strokeStyle = root.isDark ? "rgba(255,255,255,0.4)" : "rgba(15,23,42,0.35)"
                            ctx.lineWidth = 1
                            ctx.beginPath()
                            ctx.moveTo(hx, padT)
                            ctx.lineTo(hx, padT + plotH)
                            ctx.stroke()
                            for (let m = 0; m < mc.models.length; ++m) {
                                const mod = mc.models[m]
                                const vals = root.modelMetric === "temp" ? mod.temps : mod.precips
                                if (!vals || root.hoveredIndex >= vals.length) continue
                                const v = vals[root.hoveredIndex]
                                if (v === null || v === undefined || !isFinite(v)) continue
                                const hy = padT + plotH * (1 - (v - minV) / spanV)
                                ctx.beginPath()
                                ctx.arc(hx, hy, 3.8, 0, Math.PI * 2)
                                ctx.fillStyle = mod.color || "#38bdf8"
                                ctx.fill()
                                ctx.strokeStyle = "#ffffff"
                                ctx.lineWidth = 1.2
                                ctx.stroke()
                            }
                        }
                        return
                    }

                    // --- TEMP / PRECIP / WIND TABS ---
                    const arr = root.series
                    const n = arr ? arr.length : 0
                    if (n < 2) return

                    const slotW = plotW / (n - 1)

                    // 1. Day / Night shading behind all 3 tabs
                    for (let i = 0; i < n; ++i) {
                        const x0 = padL + Math.max(0, (i - 0.5) * slotW)
                        const x1 = padL + Math.min(plotW, (i + 0.5) * slotW)
                        if (arr[i].isDay) {
                            ctx.fillStyle = root.isDark ? "rgba(251, 191, 36, 0.055)" : "rgba(251, 191, 36, 0.13)"
                        } else {
                            ctx.fillStyle = root.isDark ? "rgba(15, 23, 42, 0.36)" : "rgba(30, 41, 59, 0.09)"
                        }
                        ctx.fillRect(x0, padT, x1 - x0, plotH)
                    }

                    // 2. Sunrise / Sunset markers along day/night transitions
                    ctx.font = "600 10px system-ui, sans-serif"
                    ctx.textAlign = "center"
                    ctx.textBaseline = "bottom"
                    for (let i = 1; i < n; ++i) {
                        if (arr[i].isSunrise || arr[i].isSunset) {
                            const tx = padL + (i - 0.5) * slotW
                            ctx.save()
                            ctx.strokeStyle = arr[i].isSunrise
                                ? "rgba(251, 191, 36, 0.48)"
                                : "rgba(147, 197, 253, 0.45)"
                            ctx.setLineDash([3, 3])
                            ctx.lineWidth = 1.2
                            ctx.beginPath()
                            ctx.moveTo(tx, padT)
                            ctx.lineTo(tx, padT + plotH)
                            ctx.stroke()
                            ctx.restore()

                            const sunLbl = arr[i].isSunrise
                                ? ("☀ " + (arr[i].sunriseLabel || "Rise"))
                                : ("☾ " + (arr[i].sunsetLabel || "Set"))
                            ctx.fillStyle = arr[i].isSunrise ? "#fbbf24" : "#93c5fd"
                            ctx.fillText(sunLbl, Math.max(padL + 26, Math.min(W - padR - 26, tx)), padT - 5)
                        }
                    }

                    // 3. Plot horizontal gridlines + data
                    if (root.activeTab === "temp") {
                        let minT = 1e9
                        let maxT = -1e9
                        for (let i = 0; i < n; ++i) {
                            minT = Math.min(minT, arr[i].temp, arr[i].feelsLike)
                            maxT = Math.max(maxT, arr[i].temp, arr[i].feelsLike)
                        }
                        const pad = Math.max(2.0, (maxT - minT) * 0.22)
                        minT -= pad
                        maxT += pad
                        const spanT = Math.max(1.0, maxT - minT)

                        ctx.font = "11px system-ui, sans-serif"
                        ctx.textAlign = "right"
                        ctx.textBaseline = "middle"
                        for (let g = 0; g <= 3; ++g) {
                            const frac = g / 3
                            const gy = padT + plotH * (1 - frac)
                            ctx.strokeStyle = gridCol
                            ctx.lineWidth = 1
                            ctx.beginPath()
                            ctx.moveTo(padL, gy)
                            ctx.lineTo(W - padR, gy)
                            ctx.stroke()
                            ctx.fillStyle = mutedCol
                            ctx.fillText(Math.round(minT + spanT * frac) + "°", padL - 6, gy)
                        }

                        // Dashed Feels-Like line
                        ctx.save()
                        ctx.strokeStyle = root.isDark ? "rgba(125, 211, 252, 0.45)" : "rgba(2, 132, 199, 0.42)"
                        ctx.setLineDash([4, 4])
                        ctx.lineWidth = 1.5
                        ctx.beginPath()
                        for (let i = 0; i < n; ++i) {
                            const px = padL + i * slotW
                            const py = padT + plotH * (1 - (arr[i].feelsLike - minT) / spanT)
                            if (i === 0) ctx.moveTo(px, py)
                            else ctx.lineTo(px, py)
                        }
                        ctx.stroke()
                        ctx.restore()

                        // Smooth Temperature curve + gradient area fill
                        const pts = []
                        for (let i = 0; i < n; ++i) {
                            pts.push({
                                x: padL + i * slotW,
                                y: padT + plotH * (1 - (arr[i].temp - minT) / spanT)
                            })
                        }

                        const areaGrad = ctx.createLinearGradient(0, padT, 0, padT + plotH)
                        areaGrad.addColorStop(0.0, "rgba(245, 158, 11, 0.34)")
                        areaGrad.addColorStop(1.0, "rgba(245, 158, 11, 0.02)")

                        ctx.beginPath()
                        ctx.moveTo(pts[0].x, padT + plotH)
                        ctx.lineTo(pts[0].x, pts[0].y)
                        for (let i = 0; i < pts.length - 1; ++i) {
                            const mx = (pts[i].x + pts[i + 1].x) * 0.5
                            const my = (pts[i].y + pts[i + 1].y) * 0.5
                            ctx.quadraticCurveTo(pts[i].x, pts[i].y, mx, my)
                        }
                        ctx.lineTo(pts[pts.length - 1].x, pts[pts.length - 1].y)
                        ctx.lineTo(pts[pts.length - 1].x, padT + plotH)
                        ctx.closePath()
                        ctx.fillStyle = areaGrad
                        ctx.fill()

                        ctx.beginPath()
                        ctx.moveTo(pts[0].x, pts[0].y)
                        for (let i = 0; i < pts.length - 1; ++i) {
                            const mx = (pts[i].x + pts[i + 1].x) * 0.5
                            const my = (pts[i].y + pts[i + 1].y) * 0.5
                            ctx.quadraticCurveTo(pts[i].x, pts[i].y, mx, my)
                        }
                        ctx.lineTo(pts[pts.length - 1].x, pts[pts.length - 1].y)
                        ctx.strokeStyle = "#f59e0b"
                        ctx.lineWidth = 2.6
                        ctx.stroke()

                        // Temperature labels along curve + precip type markers near bottom
                        const lblStep = Math.max(1, Math.round(n / 8))
                        ctx.font = "600 11px system-ui, sans-serif"
                        ctx.textAlign = "center"
                        ctx.textBaseline = "bottom"
                        for (let i = 0; i < n; i += lblStep) {
                            ctx.fillStyle = textCol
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
                            ctx.strokeStyle = root.isDark ? "rgba(255,255,255,0.42)" : "rgba(15,23,42,0.35)"
                            ctx.lineWidth = 1
                            ctx.beginPath()
                            ctx.moveTo(hp.x, padT)
                            ctx.lineTo(hp.x, padT + plotH)
                            ctx.stroke()
                            ctx.beginPath()
                            ctx.arc(hp.x, hp.y, 4.5, 0, Math.PI * 2)
                            ctx.fillStyle = "#f59e0b"
                            ctx.fill()
                            ctx.strokeStyle = "#ffffff"
                            ctx.lineWidth = 1.8
                            ctx.stroke()
                        }
                    } else if (root.activeTab === "precip") {
                        ctx.font = "11px system-ui, sans-serif"
                        ctx.textAlign = "right"
                        ctx.textBaseline = "middle"
                        for (let g = 0; g <= 4; ++g) {
                            const pct = g * 25
                            const gy = padT + plotH * (1 - pct / 100.0)
                            ctx.strokeStyle = gridCol
                            ctx.lineWidth = 1
                            ctx.beginPath()
                            ctx.moveTo(padL, gy)
                            ctx.lineTo(W - padR, gy)
                            ctx.stroke()
                            ctx.fillStyle = mutedCol
                            ctx.fillText(pct + "%", padL - 6, gy)
                        }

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
                                ctx.fillText(root.precipGlyph(arr[i].precipType) + prob + "%", px, padT + plotH - bh - 3)
                            }
                        }

                        if (root.hoveredIndex >= 0 && root.hoveredIndex < n) {
                            const hx = padL + root.hoveredIndex * slotW
                            ctx.strokeStyle = root.isDark ? "rgba(255,255,255,0.42)" : "rgba(15,23,42,0.35)"
                            ctx.lineWidth = 1
                            ctx.beginPath()
                            ctx.moveTo(hx, padT)
                            ctx.lineTo(hx, padT + plotH)
                            ctx.stroke()
                        }
                    } else if (root.activeTab === "wind") {
                        let maxW = root.isImperial ? 20.0 : 30.0
                        for (let i = 0; i < n; ++i) {
                            maxW = Math.max(maxW, arr[i].windSpeed * 1.25, arr[i].windGust * 1.1)
                        }

                        ctx.font = "11px system-ui, sans-serif"
                        ctx.textAlign = "right"
                        ctx.textBaseline = "middle"
                        for (let g = 0; g <= 3; ++g) {
                            const frac = g / 3
                            const gy = padT + plotH * (1 - frac)
                            ctx.strokeStyle = gridCol
                            ctx.lineWidth = 1
                            ctx.beginPath()
                            ctx.moveTo(padL, gy)
                            ctx.lineTo(W - padR, gy)
                            ctx.stroke()
                            ctx.fillStyle = mutedCol
                            ctx.fillText(String(Math.round(maxW * frac)), padL - 6, gy)
                        }

                        const bw = Math.min(28, Math.max(4, slotW * 0.52))
                        const arrowStep = Math.max(1, Math.round(n / 12))
                        for (let i = 0; i < n; ++i) {
                            const px = padL + i * slotW
                            const spd = arr[i].windSpeed
                            const bh = Math.max(2, (spd / maxW) * (plotH - 36))
                            const col = root.windColor(spd)

                            // Gust tick line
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

                            // Wind speed bar
                            ctx.fillStyle = col
                            ctx.globalAlpha = (i === root.hoveredIndex) ? 0.98 : 0.74
                            fillTopRounded(px - bw * 0.5, padT + plotH - bh, bw, bh, 4)
                            ctx.globalAlpha = 1.0

                            // Directional arrow + speed readout (Google Weather wind gauge style)
                            if (i % arrowStep === 0 || i === root.hoveredIndex) {
                                const ay = Math.max(padT + 14, padT + plotH - Math.max(bh, gh) - 18)
                                const rad = ((arr[i].windDirDeg + 180) * Math.PI) / 180.0
                                ctx.save()
                                ctx.translate(px, ay)
                                ctx.rotate(rad)
                                ctx.strokeStyle = col
                                ctx.fillStyle = col
                                ctx.lineWidth = 1.8
                                ctx.beginPath()
                                ctx.moveTo(0, 6)
                                ctx.lineTo(0, -6)
                                ctx.stroke()
                                ctx.beginPath()
                                ctx.moveTo(0, -7)
                                ctx.lineTo(-4, -1)
                                ctx.lineTo(4, -1)
                                ctx.closePath()
                                ctx.fill()
                                ctx.restore()

                                ctx.font = "600 10px system-ui, sans-serif"
                                ctx.textAlign = "center"
                                ctx.textBaseline = "top"
                                ctx.fillStyle = textCol
                                ctx.fillText(String(Math.round(spd)), px, ay + 8)
                            }
                        }

                        if (root.hoveredIndex >= 0 && root.hoveredIndex < n) {
                            const hx = padL + root.hoveredIndex * slotW
                            ctx.strokeStyle = root.isDark ? "rgba(255,255,255,0.42)" : "rgba(15,23,42,0.35)"
                            ctx.lineWidth = 1
                            ctx.beginPath()
                            ctx.moveTo(hx, padT)
                            ctx.lineTo(hx, padT + plotH)
                            ctx.stroke()
                        }
                    }

                    // 4. X-axis time labels
                    ctx.font = "11px system-ui, sans-serif"
                    ctx.textAlign = "center"
                    ctx.textBaseline = "top"
                    ctx.fillStyle = mutedCol
                    const xStep = Math.max(1, Math.round(n / 8))
                    for (let i = 0; i < n; i += xStep) {
                        const px = padL + i * slotW
                        ctx.fillText(arr[i].timeLabel || "", px, H - padB + 10)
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
