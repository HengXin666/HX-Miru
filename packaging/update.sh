#!/usr/bin/env bash
# Updates HX-MiteMite to the newest GitHub Release, which CI (.github/workflows/appimage.yml) builds on every push to
# main; nothing is built here.
#   ~/Apps/HX-MiteMite-<ver>-x86_64.AppImage          the release, checked against its SHA256SUMS
#   ~/Apps/HX-MiteMite.AppImage                       symlink to it, switched with a single rename
#   ~/Apps/.old/                                      the versions it replaced, the newest 3 kept
#   ~/.local/share/applications/<id>.desktop          the release's entry, Exec= the symlink; icons beside it
# An older install (a plain file at ~/Apps/HX-MiteMite.AppImage or ~/Apps/HX-Miru.AppImage) moves to ~/Apps/.old, and
# ~/Apps/HX-Miru.AppImage becomes a symlink to the new one, so the old menu entry and default apps keep working.
# The download goes to a temporary directory under ~/Apps (same file system, so the final move is a rename), removed
# on exit however the script ends. A running HX-MiteMite keeps its file open and is not disturbed.
# Usage: update.sh [--check] [--tag v<version>] [--force]
#   --check   print the installed and the newest version, change nothing
#   --tag     install that release (a prerelease too) instead of the latest
#   --force   download and switch even when that version is already installed
#   curl -fsSL https://github.com/HengXin666/HX-MiteMite/releases/latest/download/update.sh | bash
# Environment: APPS_DIR (default ~/Apps), MITEMITE_REPO (default HengXin666/HX-MiteMite), GH_TOKEN (optional, for the
#   API rate limit)
set -euo pipefail

REPO="${MITEMITE_REPO:-HengXin666/HX-MiteMite}"
APPS_DIR="${APPS_DIR:-${HOME}/Apps}"
LINK="${APPS_DIR}/HX-MiteMite.AppImage"
LEGACY="${APPS_DIR}/HX-Miru.AppImage"
OLD="${APPS_DIR}/.old"
KEEP_OLD=3
DATA_HOME="${XDG_DATA_HOME:-${HOME}/.local/share}"

log() { printf '\033[1m==> %s\033[0m\n' "$*"; }
die() { echo "error: $*" >&2; exit 1; }

check=0 force=0 tag=""
while (($#)); do
    case "$1" in
        --check) check=1 ;;
        --force) force=1 ;;
        --tag) tag="${2:?--tag needs a tag}"; shift ;;
        --tag=*) tag="${1#--tag=}" ;;
        -h|--help) sed -n '2,19p' "${BASH_SOURCE[0]:-$0}" 2>/dev/null | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) die "unknown argument $1" ;;
    esac
    shift
done
for c in curl sha256sum; do command -v "${c}" >/dev/null || die "${c} not found"; done

api() {
    curl -fsSL --retry 3 -H 'Accept: application/vnd.github+json' \
        ${GH_TOKEN:+-H "Authorization: Bearer ${GH_TOKEN}"} "https://api.github.com/repos/${REPO}/$1"
}
if [[ -n "${tag}" ]]; then json="$(api "releases/tags/${tag}")"; else json="$(api releases/latest)"; fi \
    || die "no release ${tag:-latest} in ${REPO}"
urls="$(grep -o '"browser_download_url": *"[^"]*"' <<<"${json}" | sed 's/.*"\(https[^"]*\)"$/\1/')"
app_url="$(grep -E '/HX-MiteMite-[^/]+-x86_64\.AppImage$' <<<"${urls}" | head -n1 || true)"
sums_url="$(grep -E '/SHA256SUMS$' <<<"${urls}" | head -n1 || true)"
[[ -n "${app_url}" && -n "${sums_url}" ]] || die "release ${tag:-latest} of ${REPO} has no HX-MiteMite x86_64 AppImage with SHA256SUMS"
name="${app_url##*/}"
version="${name#HX-MiteMite-}"; version="${version%-x86_64.AppImage}"
target="${APPS_DIR}/${name}"

installed=""
if [[ -L "${LINK}" ]]; then
    installed="$(basename -- "$(readlink -- "${LINK}")")"
    installed="${installed#HX-MiteMite-}"; installed="${installed%-x86_64.AppImage}"
elif [[ -e "${LINK}" || -e "${LEGACY}" ]]; then
    installed="(an earlier install without a version)"
fi
echo "installed: ${installed:-none}"
echo "release:   ${version}  (${REPO})"
((check)) && exit 0
if [[ "${installed}" == "${version}" && -f "${target}" && ${force} == 0 ]]; then
    echo "already up to date"
    exit 0
fi

mkdir -p "${APPS_DIR}" "${OLD}"
exec 9>"${OLD}/.update.lock"
command -v flock >/dev/null && { flock -n 9 || die "another update is running"; }
tmp="$(mktemp -d "${APPS_DIR}/.HX-MiteMite-update.XXXXXX")"
trap 'rm -rf -- "${tmp}"' EXIT
trap 'exit 130' INT TERM

log "download ${name}"
curl -fL --retry 3 --progress-bar -o "${tmp}/${name}" "${app_url}"
curl -fsSL --retry 3 -o "${tmp}/SHA256SUMS" "${sums_url}"
grep -E " \*?${name//./\\.}\$" "${tmp}/SHA256SUMS" > "${tmp}/expected" || die "SHA256SUMS does not list ${name}"
(cd "${tmp}" && sha256sum -c --quiet expected) || die "${name} does not match SHA256SUMS"
# type 2 AppImages carry "AI\x02" at offset 8
[[ "$(od -An -c -j8 -N3 "${tmp}/${name}" | tr -d ' ')" == 'AI002' ]] || die "${name} is not a type 2 AppImage"
chmod 0755 "${tmp}/${name}"
log "checksum ok"

stamp="$(date +%Y%m%d-%H%M%S)"
# a plain file from install-appimage.sh: keep it in .old (a hard link, so the switch below stays one rename)
for f in "${LINK}" "${LEGACY}"; do
    if [[ -f "${f}" && ! -L "${f}" ]]; then
        ln -f -- "${f}" "${OLD}/$(basename -- "${f}" .AppImage)-${stamp}.AppImage" 2>/dev/null \
            || cp -p -- "${f}" "${OLD}/$(basename -- "${f}" .AppImage)-${stamp}.AppImage"
    fi
done
mv -f -- "${tmp}/${name}" "${target}"
ln -s -- "${name}" "${tmp}/link"
mv -fT -- "${tmp}/link" "${LINK}"
if [[ -e "${LEGACY}" || -L "${LEGACY}" ]]; then
    ln -s -- "$(basename -- "${LINK}")" "${tmp}/legacy"
    mv -fT -- "${tmp}/legacy" "${LEGACY}"
fi
log "${LINK} -> ${name}"

for f in "${APPS_DIR}"/HX-MiteMite-*-x86_64.AppImage; do
    [[ -f "${f}" && "${f}" != "${target}" ]] && mv -f -- "${f}" "${OLD}/"
done
mapfile -t olds < <(ls -1t -- "${OLD}"/*.AppImage 2>/dev/null || true)
for f in "${olds[@]:${KEEP_OLD}}"; do rm -f -- "${f}"; done

# the menu entry and icons from the new AppImage (its runtime extracts without FUSE and without starting the app)
(cd "${tmp}" && "${target}" --appimage-extract 'usr/share/applications/*' >/dev/null 2>&1 \
    && "${target}" --appimage-extract 'usr/share/icons/*' >/dev/null 2>&1) || true
entry="$(ls -1 "${tmp}"/squashfs-root/usr/share/applications/*.desktop 2>/dev/null | head -n1 || true)"
if [[ -n "${entry}" ]]; then
    apps="${DATA_HOME}/applications"
    mkdir -p "${apps}"
    awk -v dest="${LINK}" '
        /^Exec=/ { print "Exec=" dest " %f"; next }
        /^TryExec=/ { print "TryExec=" dest; next }
        /^X-AppImage-/ { next }
        { print }' "${entry}" > "${tmp}/entry.desktop"
    install -m 0644 "${tmp}/entry.desktop" "${apps}/$(basename -- "${entry}").new"
    mv -f -- "${apps}/$(basename -- "${entry}").new" "${apps}/$(basename -- "${entry}")"
    if [[ -d "${tmp}/squashfs-root/usr/share/icons" ]]; then
        mkdir -p "${DATA_HOME}/icons"
        cp -Rf -- "${tmp}/squashfs-root/usr/share/icons/." "${DATA_HOME}/icons/"
    fi
    command -v update-desktop-database >/dev/null && update-desktop-database -q "${apps}" || true
    for k in kbuildsycoca6 kbuildsycoca5; do
        command -v "${k}" >/dev/null && { "${k}" >/dev/null 2>&1 || true; break; }
    done
    log "menu entry ${apps}/$(basename -- "${entry}") -> Exec=${LINK}"
else
    echo "warning: no desktop entry inside ${name}; menu left as it was" >&2
fi
echo "updated to HX-MiteMite ${version}${installed:+ (was ${installed})}"
