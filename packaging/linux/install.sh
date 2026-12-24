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

# Modo 1: executando a partir de um pacote extraido do GitHub Releases
if [[ -f "${SCRIPT_DIR}/rGBA" && -f "${SCRIPT_DIR}/rgba.svg" ]]; then
    BIN_SRC="${SCRIPT_DIR}/rGBA"
    LIMITER_SRC="${SCRIPT_DIR}/librgba_fps_limiter.so"
    ICON_SRC="${SCRIPT_DIR}/rgba.svg"
    DESKTOP_SRC="${SCRIPT_DIR}/rgba.desktop"
else
    # Modo 2: executando a partir do repositorio fonte (compila linux-release automaticamente)
    REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
    if [[ ! -f "${REPO_ROOT}/CMakeLists.txt" ]]; then
        echo "Erro: nao foi possivel localizar o binario rGBA nem o CMakeLists.txt." >&2
        exit 1
    fi

    echo "[rGBA] Compilando build Release (linux-release)..."
    cmake --preset linux-release -S "${REPO_ROOT}"
    cmake --build --preset linux-release
    ctest --preset linux-release

    BIN_SRC="${REPO_ROOT}/build/linux-release/rGBA"
    LIMITER_SRC="${REPO_ROOT}/build/linux-release/librgba_fps_limiter.so"
    ICON_SRC="${REPO_ROOT}/resources/icons/rgba.svg"
    DESKTOP_SRC="${REPO_ROOT}/packaging/linux/rgba.desktop"
fi

echo "[rGBA] Instalando em ${INSTALL_DIR}..."
mkdir -p "${INSTALL_DIR}" "${APPS_DIR}" "${ICON_DIR}"

install -m 0755 "${BIN_SRC}" "${INSTALL_DIR}/rGBA"
if [[ -f "${LIMITER_SRC}" ]]; then
    install -m 0755 "${LIMITER_SRC}" "${INSTALL_DIR}/librgba_fps_limiter.so"
fi
install -m 0644 "${ICON_SRC}" "${ICON_DIR}/rgba.svg"

# Instala tambem o script de remocao para facilitar manutencao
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

echo "[rGBA] Instalacao concluida! Abra pelo menu: Jogos -> rGBA"
echo "[rGBA] Para remover futuramente: ${INSTALL_DIR}/uninstall.sh"
