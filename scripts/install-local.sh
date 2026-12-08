#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PREFIX="${1:-$HOME/.local}"

cmake -S "$ROOT_DIR" -B "$ROOT_DIR/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_INSTALL_PREFIX="$PREFIX" \
    -DBUILD_TESTING=ON

cmake --build "$ROOT_DIR/build"
ctest --test-dir "$ROOT_DIR/build" --output-on-failure
cmake --install "$ROOT_DIR/build"

echo ""
echo "Installed PlasmaCast to: $PREFIX"
echo "Run standalone app:  $ROOT_DIR/scripts/run-app.sh"
echo "Preview widget:      $ROOT_DIR/scripts/preview-widget.sh"
if [[ "$PREFIX" != "/usr" ]]; then
    echo ""
    echo "Note: To add the widget directly to your live Plasma 6 panel (plasmashell),"
    echo "install system-wide with: $ROOT_DIR/scripts/install-system.sh"
    echo "(plasmashell does not search ~/.local for native QML plugins unless QML_IMPORT_PATH is set at login.)"
fi
