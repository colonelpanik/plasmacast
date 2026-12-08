<p align="center">
  <img src="assets/plasmacast-logo.svg" alt="PlasmaCast Logo" width="136" height="136">
</p>

<h1 align="center">PlasmaCast</h1>

<p align="center">
  <strong>Native KDE Plasma 6 weather app &amp; panel widget with animated radar, satellite, lightning, air quality, and moving forecast maps — free and keyless out of the box.</strong>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/KDE-Plasma%206-1D99F3?logo=kde&logoColor=white" alt="KDE Plasma 6">
  <img src="https://img.shields.io/badge/Qt-6-41CD52?logo=qt&logoColor=white" alt="Qt 6">
  <img src="https://img.shields.io/badge/Kirigami-6-3DAEE9" alt="Kirigami 6">
  <img src="https://img.shields.io/badge/License-GPL--3.0-blue" alt="GPL-3.0">
</p>

---

## Highlights

- **App + Widget, One Core** — Lightweight **Plasma 6 panel/desktop widget** (native Qt/QML radar, zero Chromium in `plasmashell`) paired with a full **Kirigami 6 desktop app** (`plasmacast`), synced live via `KConfigWatcher`.
- **No API Key Required** — Powered by free, official open-data feeds with smart per-city auto-detection (plus optional **OpenWeatherMap** API key support stored securely in **KDE Wallet**):
  - **Radar**: EUMETSAT MTG (Europe/Africa), DWD (Europe), IEM/NOAA NEXRAD (US), MSC GeoMet (Canada), RainViewer (Global fallback)
  - **Satellite & Hazards**: EUMETSAT IR, Live Lightning, Storm Cells, Dust RGB & Wildfires • NOAA GOES-East/West & NWS Alerts • JMA Himawari-9 & MODIS Aerosol (NASA GIBS)
  - **Forecast & Air Quality**: Open-Meteo 48h/10-day forecasts, worldwide city search, live **WAQI** ground-station AQI, and 24h animated **Wind Particles**, **Pressure & Isobars**, **Temperature**, **Clouds**, **Rain**, **Snow**, **Humidity**, **UV**, and **European Pollen**
- **Region-Aware Maps** — Automatically shows only the layers with live data for the selected city, with unit-aware legends and HTTP 429 rate-limit indicators.

## Quick Start

Requires **Qt 6** (`Quick`, `WebEngineQuick`, `WebChannel`), **KDE Frameworks 6** (`Kirigami`, `Config`, `Wallet`, `DBusAddons`, `QuickCharts`), **libplasma**, `cmake`, and `ninja`.

```bash
git clone https://github.com/colonelpanik/plasmacast.git
cd plasmacast
./scripts/install-local.sh   # Builds, runs CTest, and installs to ~/.local
```

**Run the app or preview the widget:**

```bash
./scripts/run-app.sh          # Launch standalone Kirigami 6 app
./scripts/preview-widget.sh   # Preview Plasma 6 widget in plasmawindowed
```

> **Adding to your Plasma 6 panel:** Install system-wide with `-DCMAKE_INSTALL_PREFIX=/usr` (or add `~/.local/lib/qml` to `QML_IMPORT_PATH` and `~/.local/lib` to `LD_LIBRARY_PATH`), then right-click your panel → **Add or Manage Widgets** → **PlasmaCast**.

## Data Credits

[Open-Meteo](https://open-meteo.com/) (CC-BY 4.0) · [EUMETSAT](https://www.eumetsat.int/) · [DWD](https://www.dwd.de/) · [NOAA / IEM](https://mesonet.agron.iastate.edu/) · [MSC GeoMet](https://eccc-msc.github.io/open-data/) · [NASA GIBS](https://earthdata.nasa.gov/eosdis/science-system-description/eosdis-components/gibs) · [WAQI](https://waqi.info/) · [RainViewer](https://www.rainviewer.com/) · Esri &amp; OpenStreetMap · Optional [OpenWeatherMap](https://openweathermap.org/)
