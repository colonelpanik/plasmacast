#!/usr/bin/env bash
set -euo pipefail

PREFIX="${PLASMACAST_PREFIX:-$HOME/.local}"

LIB_DIRS=()
QML_DIRS=()
for d in "$PREFIX/lib" "$PREFIX/lib64" "$PREFIX"/lib/*-linux-gnu*; do
    [[ -d "$d" ]] || continue
    LIB_DIRS+=("$d")
    for q in "$d/qml" "$d/qt6/qml"; do
        [[ -d "$q" ]] && QML_DIRS+=("$q")
    done
done

if (( ${#LIB_DIRS[@]} > 0 )); then
    LD_ADD="$(IFS=:; echo "${LIB_DIRS[*]}")"
    export LD_LIBRARY_PATH="$LD_ADD${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
if (( ${#QML_DIRS[@]} > 0 )); then
    QML_ADD="$(IFS=:; echo "${QML_DIRS[*]}")"
    export QML_IMPORT_PATH="$QML_ADD${QML_IMPORT_PATH:+:$QML_IMPORT_PATH}"
    export QML2_IMPORT_PATH="$QML_IMPORT_PATH"
fi

export XDG_DATA_DIRS="$PREFIX/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
export PATH="$PREFIX/bin:$PATH"

exec plasmawindowed org.colonelpanik.plasmacast "$@"
