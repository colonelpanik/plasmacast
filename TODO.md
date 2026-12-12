# PlasmaCast Visual & UX Polish TODO

Planned visual, interaction, and cartographic enhancements for PlasmaCast (app + Plasma 6 widget).

## 1. Visual & Atmospheric Craft (Dashboard & Widget)

- [ ] **Weather- & Time-Responsive Living Hero Card** (`src/app/qml/DashboardPage.qml`, `src/plasmoid/package/contents/ui/main.qml`)
  - Tint hero card gradients dynamically by weather condition and day/night (e.g., deep indigo-navy for clear night, warm amber-blue for sunny day, cool slate-cyan for snow/rain, stormy slate-violet for thunderstorms) with `Behavior on color` crossfades when switching cities.
  - Optional subtle low-opacity ambient weather canvas/effect inside the hero card (drifting snow, rain mist, solar halo) that respects reduced-motion / disabled animations.
- [ ] **Micro-Visualizations Inside Metric Tiles** (`src/core/qml/WeatherMetricTile.qml`, `src/app/qml/DashboardPage.qml`)
  - Add an optional compact visual slot to `WeatherMetricTile` to break up the uniform text grid:
    - **Wind:** Rotating compass arrow/dial reflecting `windDirectionDeg`.
    - **UV Index & Air Quality:** Thin semantic gradient bar with indicator dot showing position on the scale.
    - **Pressure:** Miniature barometer arc / trend indicator.
    - **Daylight:** Solar horizon arc showing current sun position between sunrise/sunset with golden-hour ticks.
    - **Moon & Stargazing:** Crisp Canvas-drawn illuminated lunar disc driven by `moonIllumination`.
  - Add hover border/background elevation and a subtle chevron affordance to clickable tiles (`Air Quality`, `Daylight`, `Moon & Stargazing`) instead of relying on `"Click for details"` text.
- [ ] **True Temperature-Mapped 10-Day Range Bars** (`src/app/qml/DashboardPage.qml`)
  - Map each daily range bar's left/right gradient colors to absolute temperature (or clip a shared period-wide temperature gradient to `leftFrac..rightFrac`) so freezing days don't get the same bright orange right end as hot summer days.
- [ ] **Cohesive Custom Layer & Weather Icons** (`src/app/qml/MovingMapsPage.qml`, `src/app/qml/DashboardPage.qml`, `src/app/qml/WeatherTrendChart.qml`)
  - Bundle a cohesive set of monochrome/duotone SVG icons for map layers (radar, IR satellite, lightning, storm cells, wind, gusts, temperature, pressure, clouds, rain, snow, humidity, UV, AQI, dust, pollen, fires) so layers are visually distinct regardless of the user's system icon theme.
  - Replace raw inline Unicode emoji (`💧`, `☀`, `☾`) in QML labels with crisp vector icons for consistent rendering across Linux fonts.
- [ ] **Fluid Micro-Interactions & Chart Polish** (`src/app/qml/DashboardPage.qml`, `src/app/qml/WeatherTrendChart.qml`)
  - Animate expand/collapse transitions for `alertsBanner`, `aqiDrawer`, `astroDrawer`, and 10-day `dayRow` panels (`Behavior on implicitHeight` / `opacity` + rotating chevron).
  - Smooth the dashed `Feels Like` curve in `WeatherTrendChart.qml` with quadratic curves to match the temperature curve.
  - Add a floating callout pill near the hovered data point on the chart canvas in addition to the top summary strip.

## 2. Moving Maps & Cartographic Polish

- [ ] **Silky Tapered Wind Streamlines** (`src/app/assets/map/moving_map.js`)
  - Taper particle opacity smoothly over its lifecycle (`Math.sin(Math.PI * (p.age / p.maxAge))`) so trails fade in and out organically instead of popping.
  - Subtly scale streamline stroke width by wind speed (`~1.1px` calm → `~2.1px` gale).
- [ ] **Inertial Panning, Eased Zoom & Frame Crossfades** (`src/app/assets/map/moving_map.js`)
  - Replace hard discrete `±0.65` zoom jumps with target-lerped smooth zoom easing (~140ms) in `renderLoop`.
  - Add gentle pan momentum/deceleration after `mouseup`.
  - Add smooth short cross-fading (~180ms) between animated radar/satellite/forecast frames during playback.
- [ ] **Live Cursor Value Readout on Grid Layers** (`src/app/assets/map/moving_map.js`)
  - Show a subtle floating cursor badge on hover over grid layers (Wind, Temp, Pressure, Pollen, etc.) using `sampleGrid()` to display live interpolated values without needing to drop an inspect pin.
- [ ] **Softening & Chrome Refinements** (`src/app/assets/map/moving_map.js`, `src/app/qml/MovingMapsPage.qml`)
  - Apply subtle canvas smoothing/blur (`~1.5px`) to coarse 15 km forecast raster layers (e.g., GDPS precipitation) while keeping sharp contour layers (isobars) and radar crisp.
  - Add left/right edge alpha fade masks on `layerStrip` so horizontally scrolled chips fade smoothly instead of hard-clipping mid-word.
  - Add a subtle pulsing halo on the active city pin and soft drop shadows on city map badges for legibility over bright overlays.

## 3. Quick Polish Wins

- [x] **Fix Duplicate Window Title** (`src/app/qml/Main.qml`)
  - Remove the `"PlasmaCast — "` prefix from `ApplicationWindow.title` (KDE automatically appends `" — PlasmaCast"`, currently producing `"PlasmaCast — Helsinki — PlasmaCast"`).
- [x] **Eliminate Attribution Overlap Behind Timeline Bar** (`src/app/assets/map/moving_map.html`, `src/core/qml/RadarTimelineBar.qml`, `src/app/qml/MovingMapsPage.qml`)
  - Remove the redundant HTML `#attribution` overlay (or ensure it never collides behind the floating bottom timeline bar) and keep attribution cleanly inside the timeline bar.
- [x] **Fix Widget Hourly Forecast Bottom Clipping** (`src/plasmoid/package/contents/ui/OverviewTab.qml`, `src/plasmoid/package/contents/ui/main.qml`)
  - Increase hourly delegate height slightly (e.g., `84` → `94`) or tighten internal margins/spacing so precipitation percentages aren't clipped at the bottom edge of the Plasma popup.
- [x] **Smarter Sub-Zero Dew Point Comfort Label** (`src/core/WeatherTypes.cpp`, `src/core/WeatherFormatter.cpp`)
  - Avoid labeling sub-zero high-humidity air (e.g., `98% RH`, `-1°C` dew point) as `"Dry"`; use a temperature-aware label such as `"Crisp"` or `"Freezing"`.
- [x] **Consistent Sunrise Time Label on Trend Chart** (`src/app/qml/WeatherTrendChart.qml`, `src/core/WeatherFormatter.cpp`, `src/core/OpenWeatherMapProvider.cpp`)
  - Populate `sunriseLabel` for next-day sunrise transitions consistently with `sunsetLabel` so both markers display exact times (e.g., `09:13` and `15:13`) instead of falling back to `"Rise"`.
