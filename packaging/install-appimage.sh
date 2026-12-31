#!/usr/bin/env bash
# Installs HX-MiteMite for the current user from a CI build; nothing is compiled here. The AppImage goes in through
# packaging/update.sh (HX-UI-Qt's hx-appimage-install.sh: checksum, self test, ~/Apps/HX-MiteMite.AppImage symlink,
# previous builds in ~/Apps/.old, swap record, menu entry and icons). Then what an install under the earlier name
# HX-Miru left (hx-miru.desktop, icons, its defaults and their backup) moves over, and HX-MiteMite becomes the default
# app for every image and video type its entry lists through default-apps.sh, which records the previous defaults for
# --restore-default-apps. Idempotent
# Usage: packaging/install-appimage.sh [--no-default-apps] [--tag v<version> | DIR]
#          DIR: a release directory with HX-MiteMite-<ver>-x86_64.AppImage, hx-appimage-install.sh and SHA256SUMS
#          (dist/ after packaging/build-appimage.sh, or the unpacked CI appimage artifact); default the newest Release
#        packaging/install-appimage.sh --restore-default-apps   puts the recorded defaults back and exits
# Environment: APPS_DIR (default ~/Apps)
set -euo pipefail

HERE="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
DATA_HOME="${XDG_DATA_HOME:-${HOME}/.local/share}"
ICONS="${DATA_HOME}/icons/hicolor"
DESKTOP_DEST="${DATA_HOME}/applications/hx-mitemite.desktop"
CONFIG_HOME="${XDG_CONFIG_HOME:-${HOME}/.config}"
MIMEAPPS="${CONFIG_HOME}/mimeapps.list"
DEFAULTS_BACKUP="${CONFIG_HOME}/hx-mitemite/default-apps.before"

# what the app was installed as before it was renamed to HX-MiteMite
LEGACY_DESKTOP="${DATA_HOME}/applications/hx-miru.desktop"
LEGACY_BACKUP="${CONFIG_HOME}/hx-miru/default-apps.before"

log() { printf '\033[1m==> %s\033[0m\n' "$*"; }
die() { echo "error: $*" >&2; exit 1; }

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

default_apps=1
update_args=()
while (($#)); do
    case "$1" in
        --no-default-apps) default_apps=0 ;;
        --restore-default-apps) migrate_legacy_defaults; exec "${HERE}/default-apps.sh" restore "${DESKTOP_DEST}" ;;
        --tag) update_args+=(--tag "${2:?--tag needs a tag}"); shift ;;
        -h | --help) sed -n '2,13p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 0 ;;
        -*) die "unknown option $1" ;;
        *) [[ -d "$1" ]] || die "$1 is not a release directory"
           MITEMITE_RELEASE_BASE="file://$(cd -- "$1" && pwd)"; export MITEMITE_RELEASE_BASE ;;
    esac
    shift
done

"${HERE}/update.sh" "${update_args[@]}"
[[ -f "${DESKTOP_DEST}" ]] || die "the AppImage brought no ${DESKTOP_DEST##*/}"
if command -v desktop-file-validate >/dev/null; then
    desktop-file-validate "${DESKTOP_DEST}" || die "${DESKTOP_DEST} does not validate"
fi

log "removing what HX-Miru left"
rm -f "${LEGACY_DESKTOP}" "${ICONS}/scalable/apps/hx-miru.svg" "${ICONS}/256x256/apps/hx-miru.png"
migrate_legacy_defaults

if [[ ${default_apps} == 1 ]]; then
    log "default app for images and videos"
    "${HERE}/default-apps.sh" set "${DESKTOP_DEST}"
fi
