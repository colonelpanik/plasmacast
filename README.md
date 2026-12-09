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

## Screenshots

<table>
  <tr>
    <td align="center" width="50%">
      <img src="assets/screenshots/dashboard.png" alt="PlasmaCast Forecast Dashboard"><br>
      <sub><b>Forecast Dashboard</b> — Current conditions, mini radar, 24h chart &amp; 10-day outlook</sub>
    </td>
    <td align="center" width="50%">
      <img src="assets/screenshots/rainfall.png" alt="PlasmaCast Rainfall Forecast"><br>
      <sub><b>Rainfall Forecast</b> — 15 km global GDPS hourly precipitation rate</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <img src="assets/screenshots/ir-satellite.png" alt="PlasmaCast IR Satellite"><br>
      <sub><b>IR Satellite</b> — Animated EUMETSAT MTG / GOES / Himawari cloud tops</sub>
    </td>
    <td align="center" width="50%">
      <img src="assets/screenshots/dust-plumes.png" alt="PlasmaCast Dust Plumes"><br>
      <sub><b>Dust Plumes</b> — EUMETSAT MTG Dust RGB &amp; NASA MODIS Aerosol</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <img src="assets/screenshots/wind-particles.png" alt="PlasmaCast Animated Wind Streamlines"><br>
      <sub><b>Animated Wind Streamlines</b> — Live moving particle flow with speed legend</sub>
    </td>
    <td align="center" width="50%">
      <img src="assets/screenshots/pressure-isobars.png" alt="PlasmaCast Pressure and Isobars"><br>
      <sub><b>Pressure &amp; Isobars</b> — 15 km synoptic 4 hPa contours with High / Low centers</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <img src="assets/screenshots/air-quality.png" alt="PlasmaCast Live Air Quality"><br>
      <sub><b>Live Air Quality</b> — Measured WAQI ground-station AQI badges</sub>
    </td>
    <td align="center" width="50%">
      <img src="assets/screenshots/plasma-widget.png" alt="PlasmaCast Plasma 6 Panel Widget" width="295"><br>
      <sub><b>Plasma 6 Panel Widget</b> — Native QML popup (Overview, Radar &amp; Cities)</sub>
    </td>
  </tr>
</table>

## Highlights

- **App + Widget, One Core** — Lightweight **Plasma 6 panel/desktop widget** (native Qt/QML radar, zero Chromium in `plasmashell`) paired with a full **Kirigami 6 desktop app** (`plasmacast`), synced live via `KConfigWatcher`.
- **No API Key Required** — Powered by free, official open-data feeds with smart per-city auto-detection (plus optional **OpenWeatherMap** API key support stored securely in **KDE Wallet**):
  - **Radar**: EUMETSAT MTG (Europe/Africa), DWD Niederschlagsradar (Central EU), IEM/NOAA NEXRAD (US), MSC GeoMet (Canada), RainViewer (Global fallback)
  - **Satellite & Hazards**: EUMETSAT IR, Live Lightning, Storm Cells, Dust RGB & Wildfires • NOAA GOES-East/West & NWS Alerts • JMA Himawari-9 & MODIS Aerosol (NASA GIBS)
  - **Forecast & Air Quality**: Open-Meteo 48h/10-day forecasts, worldwide city search, live **WAQI** ground-station AQI, animated **Wind Particles**, European **Pollen**, and 24h **MSC GeoMet GDPS 15 km** global raster tiles for **Pressure & Isobars**, **Temperature**, **Clouds**, **Rain**, **Snowfall**, **Wind Gusts**, **Humidity**, and **UV Index**
- **Region-Aware Maps** — Automatically shows only the layers with live data for the selected city, with unit-aware legends and HTTP 429 rate-limit indicators.

## Prerequisites

**Debian / Ubuntu / Kubuntu:**
```bash
sudo apt install build-essential cmake ninja-build extra-cmake-modules gettext \
  qt6-base-dev qt6-declarative-dev qt6-webengine-dev qt6-webchannel-dev \
  libkf6coreaddons-dev libkf6config-dev libkf6i18n-dev libkf6iconthemes-dev \
  libkirigami-dev libkf6wallet-dev libkf6dbusaddons-dev libkf6package-dev \
  libplasma-dev qml6-module-org-kde-quickcharts qml6-module-qtwebengine \
  qml6-module-qtwebchannel
```
*(On KDE Neon, the KF6 dev packages use `kf6-*-dev` names instead of `libkf6*-dev`.)*

**Arch Linux / CachyOS:**
```bash
sudo pacman -S --needed base-devel cmake ninja extra-cmake-modules \
  qt6-base qt6-declarative qt6-webengine qt6-webchannel \
  kirigami kcoreaddons kconfig ki18n kiconthemes kwallet kdbusaddons kpackage \
  kquickcharts libplasma
```

**Fedora:**
```bash
sudo dnf install gcc-c++ cmake ninja-build extra-cmake-modules gettext \
  qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtwebengine-devel qt6-qtwebchannel-devel \
  kf6-kcoreaddons-devel kf6-kconfig-devel kf6-ki18n-devel kf6-kiconthemes-devel \
  kf6-kirigami-devel kf6-kwallet-devel kf6-kdbusaddons-devel kf6-kpackage-devel \
  kf6-kquickcharts libplasma-devel
```

## Quick Start

```bash
git clone https://github.com/colonelpanik/plasmacast.git
cd plasmacast
./scripts/install-system.sh  # Recommended: installs to /usr so the Plasma 6 panel widget works immediately
```

Or install locally into `~/.local` for testing without `sudo`:

```bash
./scripts/install-local.sh   # Builds, runs CTest, and installs to ~/.local
./scripts/run-app.sh         # Launch standalone Kirigami 6 app
./scripts/preview-widget.sh  # Preview Plasma 6 widget in plasmawindowed
```

> **Adding to your Plasma 6 panel:** Right-click your panel → **Add or Manage Widgets** → **PlasmaCast**. Because `plasmashell` only searches system QML plugin directories by default, use `./scripts/install-system.sh` (or export your local QML dir in `~/.config/plasma-workspace/env/plasmacast.sh` and re-login).

## Packaging & Uninstall

- **Uninstall:** `./scripts/uninstall.sh` (cleanly removes `~/.local` and/or `/usr` installs while keeping your config)
- **Arch Linux / CachyOS:** `cd packaging/arch && makepkg -si`
- **Debian / Ubuntu (`.deb`) & Fedora (`.rpm`):** `cmake -S . -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr && cmake --build build && cpack --config build/CPackConfig.cmake -G DEB` (or `-G RPM`)

## Data Credits

[Open-Meteo](https://open-meteo.com/) (CC-BY 4.0) · [EUMETSAT](https://www.eumetsat.int/) · [DWD](https://www.dwd.de/) · [NOAA / NWS / IEM](https://mesonet.agron.iastate.edu/) · [Meteoalarm](https://meteoalarm.org/) · [MSC GeoMet](https://eccc-msc.github.io/open-data/) · [NASA GIBS](https://earthdata.nasa.gov/eosdis/science-system-description/eosdis-components/gibs) · [WAQI](https://waqi.info/) · [RainViewer](https://www.rainviewer.com/) · [GeoJS](https://www.geojs.io/) · Esri &amp; OpenStreetMap · Optional [OpenWeatherMap](https://openweathermap.org/)
