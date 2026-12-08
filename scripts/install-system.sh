#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build-system"

cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DBUILD_TESTING=ON

cmake --build "$BUILD_DIR"
ctest --test-dir "$BUILD_DIR" --output-on-failure
sudo cmake --install "$BUILD_DIR"

# Remove any previous ~/.local install so it does not shadow /usr in Plasma or $PATH
if [[ -e "$HOME/.local/share/plasma/plasmoids/org.colonelpanik.plasmacast" || -e "$HOME/.local/bin/plasmacast" ]]; then
    echo ""
    echo "Removing older ~/.local PlasmaCast files so they do not shadow the /usr install..."
    rm -rf "$HOME/.local/share/plasma/plasmoids/org.colonelpanik.plasmacast" \
           "$HOME/.local/bin/plasmacast" \
           "$HOME/.local/share/applications/org.colonelpanik.plasmacast.desktop" \
           "$HOME/.local/lib"/libplasmacastcore.so* \
           "$HOME/.local/lib64"/libplasmacastcore.so* \
           "$HOME/.local/lib"/*-linux-gnu*/libplasmacastcore.so* \
           "$HOME/.local/lib/qml/org/colonelpanik/plasmacast" \
           "$HOME/.local/lib/qt6/qml/org/colonelpanik/plasmacast" \
           "$HOME/.local/lib64/qml/org/colonelpanik/plasmacast" \
           "$HOME/.local/lib64/qt6/qml/org/colonelpanik/plasmacast" \
           "$HOME/.local/lib"/*-linux-gnu*/qml/org/colonelpanik/plasmacast \
           "$HOME/.local/lib"/*-linux-gnu*/qt6/qml/org/colonelpanik/plasmacast
fi

echo ""
echo "Installed PlasmaCast system-wide to /usr."
echo "If the widget is already on your Plasma 6 panel, reload plasmashell so it picks up the new plugin:"
echo "  systemctl --user restart plasma-plasmashell"
echo "  (or: plasmashell --replace &)"
