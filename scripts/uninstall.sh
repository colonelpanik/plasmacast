#!/usr/bin/env bash
set -euo pipefail

MODE="${1:-auto}"

remove_local() {
    echo "Removing local (~/.local) PlasmaCast files..."
    rm -rf "$HOME/.local/bin/plasmacast" \
           "$HOME/.local/share/applications/org.colonelpanik.plasmacast.desktop" \
           "$HOME/.local/share/plasma/plasmoids/org.colonelpanik.plasmacast" \
           "$HOME/.local/lib"/libplasmacastcore.so* \
           "$HOME/.local/lib64"/libplasmacastcore.so* \
           "$HOME/.local/lib"/*-linux-gnu*/libplasmacastcore.so* \
           "$HOME/.local/lib/qml/org/colonelpanik/plasmacast" \
           "$HOME/.local/lib/qt6/qml/org/colonelpanik/plasmacast" \
           "$HOME/.local/lib64/qml/org/colonelpanik/plasmacast" \
           "$HOME/.local/lib64/qt6/qml/org/colonelpanik/plasmacast" \
           "$HOME/.local/lib"/*-linux-gnu*/qml/org/colonelpanik/plasmacast \
           "$HOME/.local/lib"/*-linux-gnu*/qt6/qml/org/colonelpanik/plasmacast
}

remove_system() {
    echo "Removing system (/usr) PlasmaCast files (requires sudo)..."
    sudo rm -rf /usr/bin/plasmacast \
                /usr/share/applications/org.colonelpanik.plasmacast.desktop \
                /usr/share/plasma/plasmoids/org.colonelpanik.plasmacast \
                /usr/lib/libplasmacastcore.so* \
                /usr/lib64/libplasmacastcore.so* \
                /usr/lib/*-linux-gnu*/libplasmacastcore.so* \
                /usr/lib/qml/org/colonelpanik/plasmacast \
                /usr/lib/qt6/qml/org/colonelpanik/plasmacast \
                /usr/lib64/qml/org/colonelpanik/plasmacast \
                /usr/lib64/qt6/qml/org/colonelpanik/plasmacast \
                /usr/lib/*-linux-gnu*/qml/org/colonelpanik/plasmacast \
                /usr/lib/*-linux-gnu*/qt6/qml/org/colonelpanik/plasmacast
}

case "$MODE" in
    --local)
        remove_local
        ;;
    --system)
        remove_system
        ;;
    --all)
        remove_local
        remove_system
        ;;
    auto)
        FOUND=0
        if [[ -e "$HOME/.local/bin/plasmacast" || -e "$HOME/.local/share/plasma/plasmoids/org.colonelpanik.plasmacast" ]]; then
            remove_local
            FOUND=1
        fi
        if [[ -e "/usr/bin/plasmacast" || -e "/usr/share/plasma/plasmoids/org.colonelpanik.plasmacast" ]]; then
            remove_system
            FOUND=1
        fi
        if [[ "$FOUND" -eq 0 ]]; then
            echo "No PlasmaCast installation found in ~/.local or /usr."
            exit 0
        fi
        ;;
    -h|--help)
        echo "Usage: $0 [--local | --system | --all]"
        echo "  (default: automatically removes any detected ~/.local and/or /usr installation)"
        exit 0
        ;;
    *)
        echo "Unknown option: $MODE (use --local, --system, or --all)" >&2
        exit 1
        ;;
esac

echo ""
echo "PlasmaCast removed. User settings (~/.config/plasmacastrc) were preserved."
echo "If the widget was loaded in Plasma, reload plasmashell:"
echo "  systemctl --user restart plasma-plasmashell"
