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

echo ""
echo "Installed PlasmaCast system-wide to /usr."
echo "You can now add PlasmaCast directly to your Plasma 6 panel (Add Widgets -> PlasmaCast)"
echo "or launch the standalone app with: plasmacast"
