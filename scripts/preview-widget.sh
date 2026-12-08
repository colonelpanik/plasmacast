#!/usr/bin/env bash
set -euo pipefail

PREFIX="${PLASMACAST_PREFIX:-$HOME/.local}"
export LD_LIBRARY_PATH="$PREFIX/lib:${LD_LIBRARY_PATH:-}"
export QML_IMPORT_PATH="$PREFIX/lib/qml:$PREFIX/lib/qt6/qml:${QML_IMPORT_PATH:-}"
export QML2_IMPORT_PATH="$QML_IMPORT_PATH"
export XDG_DATA_DIRS="$PREFIX/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
export PATH="$PREFIX/bin:$PATH"

exec plasmawindowed org.colonelpanik.plasmacast "$@"
