#!/usr/bin/env bash
# Installs a HX-MiteMite AppImage for the current user. Idempotent; each file is written beside its target and renamed
# over it, so a crash never leaves a half-written one.
#   ~/Apps/HX-MiteMite.AppImage                                       the AppImage
#   ~/.local/share/icons/hicolor/scalable/apps/hx-mitemite.svg        icon, from the AppImage (fallback: packaging/)
#   ~/.local/share/icons/hicolor/256x256/apps/hx-mitemite.png         when the AppImage carries one
#   ~/.local/share/applications/hx-mitemite.desktop                   the AppImage's entry, Exec= the AppImage
# Then refreshes the desktop database and KDE's menu cache, and makes HX-MiteMite the default app for every image and
# video type its entry lists (never inode/directory, which stays with the file manager). Before the first change it
# records the previous defaults from mimeapps.list in ~/.config/hx-mitemite/default-apps.before. What an install
# under the earlier name HX-Miru left (AppImage, hx-miru.desktop, icons, its defaults and their backup) moves over
# Usage: packaging/install-appimage.sh [--no-default-apps] [HX-MiteMite-<ver>-x86_64.AppImage]
#          (default: newest HX-MiteMite-*.AppImage in the current directory, then in dist/)
#        packaging/install-appimage.sh --restore-default-apps   puts the recorded defaults back and exits
# Environment: APPS_DIR (default ~/Apps)
set -euo pipefail

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd -- "${HERE}/.." && pwd)"
APPS_DIR="${APPS_DIR:-${HOME}/Apps}"
DEST="${APPS_DIR}/HX-MiteMite.AppImage"
DATA_HOME="${XDG_DATA_HOME:-${HOME}/.local/share}"
ICONS="${DATA_HOME}/icons/hicolor"
DESKTOP_DEST="${DATA_HOME}/applications/hx-mitemite.desktop"
CONFIG_HOME="${XDG_CONFIG_HOME:-${HOME}/.config}"
MIMEAPPS="${CONFIG_HOME}/mimeapps.list"
DEFAULTS_BACKUP="${CONFIG_HOME}/hx-mitemite/default-apps.before"

# what the app was installed as before it was renamed to HX-MiteMite
LEGACY_DEST="${APPS_DIR}/HX-Miru.AppImage"
LEGACY_DESKTOP="${DATA_HOME}/applications/hx-miru.desktop"
LEGACY_BACKUP="${CONFIG_HOME}/hx-miru/default-apps.before"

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

# the value of <type>= in [Default Applications] of mimeapps.list, or nothing
current_default() {
    [[ -f "${MIMEAPPS}" ]] || return 0
    awk -v key="$1" -F= '
        /^\[/ { in_defaults = ($0 == "[Default Applications]"); next }
        in_defaults && $1 == key { print substr($0, length(key) + 2); exit }' "${MIMEAPPS}"
}

# KDE reads ~/.config/mimeapps.list, which xdg-mime's generic writer updates; without KDE_SESSION_VERSION its KDE
# writer finds no KDE tools and stays quiet (on Plasma 6 it calls qtpaths, which Arch's Qt 6 keeps off PATH)
set_default() { env -u KDE_SESSION_VERSION XDG_CURRENT_DESKTOP=KDE xdg-mime default "$1" "$2"; }

# drop <type>= from [Default Applications] when it still names hx-mitemite.desktop
drop_default() {
    [[ -f "${MIMEAPPS}" ]] || return 0
    awk -v key="$1" -F= '
        /^\[/ { in_defaults = ($0 == "[Default Applications]") }
        in_defaults && $1 == key && $2 ~ /^hx-mitemite\.desktop;?$/ { next }
        { print }' "${MIMEAPPS}" > "${MIMEAPPS}.new"
    mv -f "${MIMEAPPS}.new" "${MIMEAPPS}"
}

# HX-Miru's defaults backup moves to the new config dir; mimeapps.list entries naming hx-miru.desktop name
# hx-mitemite.desktop instead. Idempotent
migrate_legacy_defaults() {
    if [[ -f "${LEGACY_BACKUP}" && ! -f "${DEFAULTS_BACKUP}" ]]; then
        mkdir -p "$(dirname -- "${DEFAULTS_BACKUP}")"
        mv -f "${LEGACY_BACKUP}" "${DEFAULTS_BACKUP}"
        rmdir "$(dirname -- "${LEGACY_BACKUP}")" 2>/dev/null || true
    fi
    if [[ -f "${MIMEAPPS}" ]] && grep -q 'hx-miru\.desktop' "${MIMEAPPS}"; then
        sed 's/hx-miru\.desktop/hx-mitemite.desktop/g' "${MIMEAPPS}" > "${MIMEAPPS}.new"
        mv -f "${MIMEAPPS}.new" "${MIMEAPPS}"
    fi
}

restore_defaults() {
    migrate_legacy_defaults
    [[ -f "${DEFAULTS_BACKUP}" ]] || die "nothing recorded in ${DEFAULTS_BACKUP}; defaults were never changed"
    local type prev
    while IFS='=' read -r type prev; do
        [[ -n "${type}" ]] || continue
        if [[ -n "${prev}" ]]; then set_default "${prev%;}" "${type}"; else drop_default "${type}"; fi
    done < "${DEFAULTS_BACKUP}"
    rm -f "${DEFAULTS_BACKUP}"
    echo "restored the default apps recorded before HX-MiteMite took them"
}

default_apps=1
src=""
for arg in "$@"; do
    case "${arg}" in
        --no-default-apps) default_apps=0 ;;
        --restore-default-apps) restore_defaults; exit 0 ;;
        -h|--help) sed -n '2,15p' "${BASH_SOURCE[0]}"; exit 0 ;;
        -*) die "unknown option ${arg}" ;;
        *) src="${arg}" ;;
    esac
done
if [[ -z "${src}" ]]; then
    src="$(newest ./HX-MiteMite-*.AppImage)"
    [[ -n "${src}" ]] || src="$(newest "${ROOT}"/dist/HX-MiteMite-*.AppImage)"
    [[ -n "${src}" ]] || die "no HX-MiteMite-*.AppImage here or in dist/; pass its path"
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
icon="${ext}/icons/hicolor/scalable/apps/hx-mitemite.svg"
[[ -f "${icon}" ]] || icon="${ROOT}/packaging/hx-mitemite.svg"
[[ -f "${icon}" ]] || die "no icon in the AppImage and no packaging/hx-mitemite.svg next to this script"
put "${icon}" "${ICONS}/scalable/apps/hx-mitemite.svg" 0644
if [[ -f "${ext}/icons/hicolor/256x256/apps/hx-mitemite.png" ]]; then
    put "${ext}/icons/hicolor/256x256/apps/hx-mitemite.png" "${ICONS}/256x256/apps/hx-mitemite.png" 0644
fi

log "desktop entry -> ${DESKTOP_DEST}"
entry="${ext}/applications/hx-mitemite.desktop"
[[ -f "${entry}" ]] || entry="${ROOT}/packaging/hx-mitemite.desktop"
[[ -f "${entry}" ]] || die "no hx-mitemite.desktop in the AppImage and none next to this script"
# the entry keeps its MimeType, so Open With lists HX-MiteMite for images and videos
awk -v dest="${DEST}" '
    /^Exec=/ { print "Exec=" dest " %f"; next }
    /^TryExec=/ { print "TryExec=" dest; next }
    /^X-AppImage-/ { next }
    { print }' "${entry}" > "${tmp}/hx-mitemite.desktop"
grep -qx "Exec=${DEST} %f" "${tmp}/hx-mitemite.desktop" || die "could not set Exec in ${entry}"
put "${tmp}/hx-mitemite.desktop" "${DESKTOP_DEST}" 0644

log "removing what HX-Miru left"
rm -f "${LEGACY_DESKTOP}" "${ICONS}/scalable/apps/hx-miru.svg" "${ICONS}/256x256/apps/hx-miru.png"
[[ "$(readlink -f "${LEGACY_DEST}" 2>/dev/null || true)" == "$(readlink -f "${DEST}")" ]] || rm -f "${LEGACY_DEST}"
migrate_legacy_defaults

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
if [[ ${default_apps} == 1 ]]; then
    command -v xdg-mime >/dev/null || die "xdg-mime not found; install xdg-utils or pass --no-default-apps"
    types="$(sed -n 's/^MimeType=//p' "${DESKTOP_DEST}" | tr ';' '\n' | grep -v '^inode/' | grep -v '^$' || true)"
    if [[ ! -f "${DEFAULTS_BACKUP}" ]]; then
        mkdir -p "$(dirname -- "${DEFAULTS_BACKUP}")"
        for t in ${types}; do prev="$(current_default "${t}")"; [[ "${prev}" == hx-mitemite.desktop* ]] && prev=""; printf '%s=%s\n' "${t}" "${prev}"; done > "${DEFAULTS_BACKUP}.new"
        mv -f "${DEFAULTS_BACKUP}.new" "${DEFAULTS_BACKUP}"
    fi
    for t in ${types}; do set_default hx-mitemite.desktop "${t}"; done
    log "default app for $(echo "${types}" | wc -l) image and video types; undo: $0 --restore-default-apps"
fi
echo "installed ${DEST} ($(cat "${ext}/hx-mitemite-bundle.txt" 2>/dev/null || echo 'version unknown'))"
