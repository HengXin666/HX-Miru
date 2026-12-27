#!/usr/bin/env bash
# Installs a HX-Miru AppImage for the current user. Idempotent; each file is written beside its target and renamed
# over it, so a crash never leaves a half-written one.
#   ~/Apps/HX-Miru.AppImage                                       the AppImage
#   ~/.local/share/icons/hicolor/scalable/apps/hx-miru.svg        icon, from the AppImage (fallback: packaging/)
#   ~/.local/share/icons/hicolor/256x256/apps/hx-miru.png         when the AppImage carries one
#   ~/.local/share/applications/hx-miru.desktop                   the AppImage's entry, Exec= the AppImage
# Then refreshes the desktop database and KDE's menu cache. It does not change default apps; packaging/install.sh
# --default does that for a native install
# Usage: packaging/install-appimage.sh [HX-Miru-<ver>-x86_64.AppImage]   (default: newest HX-Miru-*.AppImage in the
#        current directory, then in dist/)
# Environment: APPS_DIR (default ~/Apps)
set -euo pipefail

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd -- "${HERE}/.." && pwd)"
APPS_DIR="${APPS_DIR:-${HOME}/Apps}"
DEST="${APPS_DIR}/HX-Miru.AppImage"
DATA_HOME="${XDG_DATA_HOME:-${HOME}/.local/share}"
ICONS="${DATA_HOME}/icons/hicolor"
DESKTOP_DEST="${DATA_HOME}/applications/hx-miru.desktop"

log() { printf '\033[1m==> %s\033[0m\n' "$*"; }
die() { echo "error: $*" >&2; exit 1; }

newest() { # newest existing file among the arguments, or nothing
    local f best=""
    for f in "$@"; do [[ -f "${f}" && ( -z "${best}" || "${f}" -nt "${best}" ) ]] && best="${f}"; done
    printf '%s' "${best}"
}

# put <src> <dest> <mode>: copy beside dest, then rename over it
put() {
    mkdir -p "$(dirname -- "$2")"
    install -m "$3" "$1" "$2.new"
    mv -f "$2.new" "$2"
}

src="${1:-}"
if [[ -z "${src}" ]]; then
    src="$(newest ./HX-Miru-*.AppImage)"
    [[ -n "${src}" ]] || src="$(newest "${ROOT}"/dist/HX-Miru-*.AppImage)"
    [[ -n "${src}" ]] || die "no HX-Miru-*.AppImage here or in dist/; pass its path"
fi
[[ -f "${src}" ]] || die "${src}: no such file"
# type 2 AppImages carry "AI\x02" at offset 8
[[ "$(od -An -c -j8 -N3 "${src}" | tr -d ' ')" == 'AI002' ]] || die "${src} is not a type 2 AppImage"
src="$(readlink -f "${src}")"

log "AppImage -> ${DEST}"
if [[ "${src}" != "$(readlink -f "${DEST}" 2>/dev/null || true)" ]]; then
    put "${src}" "${DEST}" 0755
fi
chmod 0755 "${DEST}"

# pull files out of the AppImage without FUSE (the runtime's --appimage-extract takes a glob)
tmp="$(mktemp -d)"
trap 'rm -rf "${tmp}"' EXIT
(cd "${tmp}" && "${DEST}" --appimage-extract 'usr/share/*' >/dev/null 2>&1) || true
ext="${tmp}/squashfs-root/usr/share"

log "icons -> ${ICONS}"
icon="${ext}/icons/hicolor/scalable/apps/hx-miru.svg"
[[ -f "${icon}" ]] || icon="${ROOT}/packaging/hx-miru.svg"
[[ -f "${icon}" ]] || die "no icon in the AppImage and no packaging/hx-miru.svg next to this script"
put "${icon}" "${ICONS}/scalable/apps/hx-miru.svg" 0644
if [[ -f "${ext}/icons/hicolor/256x256/apps/hx-miru.png" ]]; then
    put "${ext}/icons/hicolor/256x256/apps/hx-miru.png" "${ICONS}/256x256/apps/hx-miru.png" 0644
fi

log "desktop entry -> ${DESKTOP_DEST}"
entry="${ext}/applications/hx-miru.desktop"
[[ -f "${entry}" ]] || entry="${ROOT}/packaging/hx-miru.desktop"
[[ -f "${entry}" ]] || die "no hx-miru.desktop in the AppImage and none next to this script"
# the entry keeps its MimeType, so Open With lists HX-Miru for images and videos
awk -v dest="${DEST}" '
    /^Exec=/ { print "Exec=" dest " %f"; next }
    /^TryExec=/ { print "TryExec=" dest; next }
    /^X-AppImage-/ { next }
    { print }' "${entry}" > "${tmp}/hx-miru.desktop"
grep -qx "Exec=${DEST} %f" "${tmp}/hx-miru.desktop" || die "could not set Exec in ${entry}"
put "${tmp}/hx-miru.desktop" "${DESKTOP_DEST}" 0644

if command -v desktop-file-validate >/dev/null; then
    desktop-file-validate "${DESKTOP_DEST}" || die "${DESKTOP_DEST} does not validate"
fi
if command -v update-desktop-database >/dev/null; then
    update-desktop-database -q "$(dirname -- "${DESKTOP_DEST}")" || true
fi
if command -v gtk-update-icon-cache >/dev/null && [[ -f "${ICONS}/index.theme" ]]; then
    gtk-update-icon-cache -q -t "${ICONS}" || true
fi
for k in kbuildsycoca6 kbuildsycoca5; do
    if command -v "${k}" >/dev/null; then
        log "${k}"
        "${k}" >/dev/null 2>&1 || echo "warning: ${k} failed; the menu updates at the next login" >&2
        break
    fi
done
echo "installed ${DEST} ($(cat "${ext}/hx-miru-bundle.txt" 2>/dev/null || echo 'version unknown'))"
