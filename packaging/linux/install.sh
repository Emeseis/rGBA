#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
INSTALL_DIR="${HOME}/.local/opt/rgba"
APPS_DIR="${HOME}/.local/share/applications"
ICON_DIR="${HOME}/.local/share/icons/hicolor/scalable/apps"

BIN_SRC=""
LIMITER_SRC=""
ICON_SRC=""
DESKTOP_SRC=""

# Mode 1: running from an extracted GitHub Release tarball
if [[ -f "${SCRIPT_DIR}/rGBA" && -f "${SCRIPT_DIR}/rgba.svg" ]]; then
    BIN_SRC="${SCRIPT_DIR}/rGBA"
    LIMITER_SRC="${SCRIPT_DIR}/librgba_fps_limiter.so"
    ICON_SRC="${SCRIPT_DIR}/rgba.svg"
    DESKTOP_SRC="${SCRIPT_DIR}/rgba.desktop"
else
    # Mode 2: running from the source repository (builds linux-release automatically)
    REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
    if [[ ! -f "${REPO_ROOT}/CMakeLists.txt" ]]; then
        echo "Error: could not locate rGBA binary or CMakeLists.txt." >&2
        exit 1
    fi

    echo "[rGBA] Building Release configuration (linux-release)..."
    cmake --preset linux-release -S "${REPO_ROOT}"
    cmake --build --preset linux-release
    ctest --preset linux-release

    BIN_SRC="${REPO_ROOT}/build/linux-release/rGBA"
    LIMITER_SRC="${REPO_ROOT}/build/linux-release/librgba_fps_limiter.so"
    ICON_SRC="${REPO_ROOT}/resources/icons/rgba.svg"
    DESKTOP_SRC="${REPO_ROOT}/packaging/linux/rgba.desktop"
fi

echo "[rGBA] Installing to ${INSTALL_DIR}..."
mkdir -p "${INSTALL_DIR}" "${APPS_DIR}" "${ICON_DIR}"

install -m 0755 "${BIN_SRC}" "${INSTALL_DIR}/rGBA"
if [[ -f "${LIMITER_SRC}" ]]; then
    install -m 0755 "${LIMITER_SRC}" "${INSTALL_DIR}/librgba_fps_limiter.so"
fi
# Keep optional user-supplied effects local and preserve existing overrides on updates.
for effect in unlock.ogg unlock.wav; do
    if [[ -f "$(dirname "${BIN_SRC}")/${effect}" && ! -e "${INSTALL_DIR}/${effect}" ]]; then
        install -m 0644 "$(dirname "${BIN_SRC}")/${effect}" "${INSTALL_DIR}/${effect}"
    fi
done
install -m 0644 "${ICON_SRC}" "${ICON_DIR}/rgba.svg"

if [[ -f "${SCRIPT_DIR}/uninstall.sh" ]]; then
    install -m 0755 "${SCRIPT_DIR}/uninstall.sh" "${INSTALL_DIR}/uninstall.sh"
fi

sed "s|@RGBA_EXEC@|${INSTALL_DIR}/rGBA|g" "${DESKTOP_SRC}" > "${APPS_DIR}/rgba.desktop"
chmod 0644 "${APPS_DIR}/rgba.desktop"

if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${APPS_DIR}" >/dev/null 2>&1 || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -f -t "${HOME}/.local/share/icons/hicolor" >/dev/null 2>&1 || true
fi
if command -v kbuildsycoca6 >/dev/null 2>&1; then
    kbuildsycoca6 >/dev/null 2>&1 || true
fi

echo "[rGBA] Installation complete! Launch from your application menu: Games -> rGBA"
echo "[rGBA] To uninstall later: ${INSTALL_DIR}/uninstall.sh"

# Friendly runtime dependency check (non-fatal; custom paths can also be set in Settings)
MISSING_DEPS=()
if ! command -v retroarch >/dev/null 2>&1; then
    MISSING_DEPS+=("retroarch")
fi

FOUND_MGBA_CORE=0
for core_path in \
    "/usr/lib64/libretro/mgba_libretro.so" \
    "/usr/lib/libretro/mgba_libretro.so" \
    "/usr/lib/x86_64-linux-gnu/libretro/mgba_libretro.so" \
    "${HOME}/.config/retroarch/cores/mgba_libretro.so"; do
    if [[ -f "${core_path}" ]]; then
        FOUND_MGBA_CORE=1
        break
    fi
done
if [[ "${FOUND_MGBA_CORE}" -eq 0 ]]; then
    MISSING_DEPS+=("mgba_libretro.so (libretro-mgba)")
fi

if [[ "${#MISSING_DEPS[@]}" -gt 0 ]]; then
    echo ""
    echo "[rGBA] Warning: the following runtime requirement(s) were not found in default paths:"
    for dep in "${MISSING_DEPS[@]}"; do
        echo "  - ${dep}"
    done
    echo "[rGBA] Install them with your package manager before opening a ROM, e.g.:"
    echo "  Fedora:        sudo dnf install retroarch libretro-mgba qt6-qtbase"
    echo "  Debian/Ubuntu: sudo apt install retroarch libretro-mgba libqt6widgets6 libqt6network6"
    echo "  Arch Linux:    sudo pacman -S retroarch libretro-mgba qt6-base"
    echo "[rGBA] Or point to custom paths inside rGBA: Tools -> Settings -> Paths & BIOS."
fi
