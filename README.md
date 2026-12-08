# PlasmaCast — KDE 6 Plasma Weather & Moving Radar Suite

A native KDE 6 Plasma weather application and Plasma 6 widget sharing a single C++ / Qt 6 core library (`org.colonelpanik.plasmacast.core`).

## Features

- **Free & Keyless by Default — Region-Aware Official Open Data**:
  - **Forecasts & City Search**: Current conditions, 48-hour hourly forecast, 10-day daily forecast, and worldwide city search via **Open-Meteo** (free for non-commercial use, up to 10,000 requests/day — supports 5–15 minute refresh intervals with no API key).
  - **Smart Per-Location Radar Auto-Detection**: Automatically selects the best free, non-rate-limited official radar source for each city (with per-city manual overrides, or automatic **OpenWeatherMap** default when an OWM API key is configured):
    - **Europe, France, Mediterranean & Africa**: **EUMETSAT Meteosat MTG** precipitation (`mtg_fd:h40b`, 10-min animated) + optional **DWD Europe Radar** (`dwd:NCEW_EU`)
    - **United States**: **IEM / NOAA NEXRAD** high-zoom 5-minute radar mosaics
    - **Canada**: **MSC GeoMet (Environment Canada)** 1 km 6-minute radar (`RADAR_1KM_RRAI`)
    - **Global Fallback**: **RainViewer** (with automatic overzooming past `z = 7` and live HTTP 429 cooldown indicator + region-aware fallback switch)
  - **Rich Moving Maps & Satellite Layers** (dynamically filtered to show only layers with live data for the active city):
    - **IR Satellite** (auto-selects **EUMETSAT MTG** in Europe/Africa, **NOAA GOES-East / GOES-West** in Americas, **JMA Himawari-9** in Asia/Oceania via NASA GIBS)
    - **Live Lightning** (EUMETSAT MTG Lightning Imager `mtg_fd:li_afa`, 5-min animated, Europe & Africa)
    - **Storm Cells** (EUMETSAT RDT `msg_fes:rdt`, Europe & Africa) & **Active Wildfires** (EUMETSAT MTG FRP `mtg_fd:frp`)
    - **NOAA NWS Weather Alerts** (US Watches, Warnings & Advisories)
    - **Air Quality** (live **WAQI / AQICN** measured ground-station AQI badges worldwide)
    - **Dust Plumes** (**EUMETSAT MTG Dust RGB** in Europe/Africa, **NASA GIBS MODIS Aerosol Optical Depth** elsewhere)
    - **24-Hour Animated Atmospheric Maps** (fixed Earth-lattice Open-Meteo grids with clamped bicubic interpolation): **Wind Streamline Particles**, **Wind Gusts**, **Temperature**, **Sea-Level Pressure & 4 hPa Isobar Contours (with H/L markers)**, **Cloud Cover**, **24h Rain Forecast**, **Snowfall**, **Humidity**, **UV Index**, and **European Pollen**
- **Optional API-Key Provider**:
  - Pluggable **OpenWeatherMap** provider stored securely in **KDE Wallet** (`KF6Wallet`), unlocking alternate forecasts and OWM global map layers (`precipitation_new`, `clouds_new`, `temp_new`, `wind_new`, `pressure_new`).
- **Hybrid KDE 6 Architecture**:
  - **Plasma 6 Widget (`org.colonelpanik.plasmacast`)**: Lightweight panel/desktop widget with compact temperature/icon view, expandable Overview/Radar/Cities tabs, and a **native Qt 6/QML double-buffered radar map** (zero Chromium/WebEngine overhead inside `plasmashell`).
  - **Standalone Kirigami 6 App (`plasmacast`)**: Full dashboard with `KF6QuickCharts`, full-bleed moving maps (`QtWebEngineQuick` + `QtWebChannel`) + lightweight native mode, city manager, and settings.
  - **Live Cross-Process Sync**: Saved cities, active location, units, and provider preferences sync automatically between the widget and standalone app via `KConfigWatcher`.

## Build & Local Install (No Root Required)

```bash
./scripts/install-local.sh
```

Or manually:

```bash
cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX="$HOME/.local" -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build
```

## Running & Previewing

- **Standalone App**:
  ```bash
  ./scripts/run-app.sh
  ```
- **Plasma 6 Widget Preview (`plasmawindowed`)**:
  ```bash
  ./scripts/preview-widget.sh
  ```
- **Add to Plasma 6 Panel / Desktop**:
  - For `~/.local` installs, ensure `~/.local/lib/qml` is in `QML_IMPORT_PATH` and `~/.local/lib` is in `LD_LIBRARY_PATH` (or install system-wide with `-DCMAKE_INSTALL_PREFIX=/usr`), then right-click your Plasma panel → *Add or Manage Widgets* → search **PlasmaCast**.

## Data Attribution

- Weather, Geocoding & Atmospheric/Pollen Grid data by [Open-Meteo.com](https://open-meteo.com/) (CC-BY 4.0)
- European/African Satellite, Precipitation, Dust RGB, Lightning, Storm Cells & Wildfire layers by [EUMETSAT](https://www.eumetsat.int/) & [DWD](https://www.dwd.de/)
- US Radar & Alerts by [Iowa Environmental Mesonet (IEM)](https://mesonet.agron.iastate.edu/) / [NOAA NWS](https://www.weather.gov/)
- Canadian Radar by [MSC GeoMet / Environment and Climate Change Canada](https://eccc-msc.github.io/open-data/)
- Global Satellite & Aerosol Imagery by [NASA GIBS](https://earthdata.nasa.gov/eosdis/science-system-description/eosdis-components/gibs) (GOES-East, GOES-West, Himawari-9, MODIS)
- Live Air Quality Stations by [World Air Quality Index (WAQI / AQICN)](https://waqi.info/)
- Global Radar fallback by [RainViewer](https://www.rainviewer.com/)
- Basemap tiles by © Esri & © OpenStreetMap contributors
- Optional API-key forecast/map tiles by [OpenWeatherMap](https://openweathermap.org/)
