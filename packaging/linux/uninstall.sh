#!/usr/bin/env bash
set -euo pipefail

INSTALL_DIR="${HOME}/.local/opt/rgba"
DESKTOP_FILE="${HOME}/.local/share/applications/rgba.desktop"
ICON_FILE="${HOME}/.local/share/icons/hicolor/scalable/apps/rgba.svg"

echo "[rGBA] Removendo arquivos do aplicativo..."
rm -rf "${INSTALL_DIR}"
rm -f "${DESKTOP_FILE}"
rm -f "${ICON_FILE}"

if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "${HOME}/.local/share/applications" >/dev/null 2>&1 || true
fi
if command -v kbuildsycoca6 >/dev/null 2>&1; then
    kbuildsycoca6 >/dev/null 2>&1 || true
fi

echo "[rGBA] Aplicativo removido."
echo "[rGBA] Preservados intactos: ~/Jogos/, ~/.config/rGBA/ e instalacao do RetroArch."
