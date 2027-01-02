#!/usr/bin/env bash
# Updates HX-MiteMite to the newest GitHub Release, which CI (.github/workflows/appimage.yml) builds on every push to
# main; nothing is built here. The install is HX-UI-Qt's packaging/hx-appimage-install.sh, shipped in the same Release
# and checked against its SHA256SUMS like the AppImage:
#   ~/Apps/HX-MiteMite-<ver>-x86_64.AppImage     the release, checked against SHA256SUMS, self test passed first
#   ~/Apps/HX-MiteMite.AppImage                  symlink to it, switched with a single rename
#   ~/Apps/.old/HX-MiteMite-*.AppImage           the builds it replaced, the newest 3 of this app (no other app's)
#   ~/Apps/.old/HX-MiteMite.swap.json            the new build confirms itself once its window is up; two starts
#                                                without that bring the previous build back and reject the version
#   ~/Apps/.HX-MiteMite/<ver>/                   the release unpacked, so a start mounts no squashfs (--extract of the
#                                                installer, when it has it); the one in use and the previous one kept
#   ~/Apps/.HX-MiteMite/run                      starts the unpacked build the symlink points at, or the AppImage
#   ~/.local/share/applications/<id>.desktop     the release's entry, Exec= that launcher; icons beside it
# ~/Apps/HX-Miru.AppImage (the name before HX-MiteMite) becomes a symlink to the new one, so its menu entry and
# default apps keep working. A running HX-MiteMite keeps its file open and is not disturbed.
# Usage: update.sh [--check] [--tag v<version>] [--force]
#        update.sh rollback | status
#   --check   print the installed and the newest version, change nothing
#   --tag     install that release (a prerelease too) instead of the latest
#   --force   install even when that version is installed or was rolled back before
#   curl -fsSL https://github.com/HengXin666/HX-MiteMite/releases/latest/download/update.sh | bash
# Environment: APPS_DIR (default ~/Apps), MITEMITE_REPO (default HengXin666/HX-MiteMite),
#   MITEMITE_RELEASE_BASE (a release download directory, file:// works; replaces the GitHub lookup)
set -euo pipefail

APP=HX-MiteMite
REPO="${MITEMITE_REPO:-HengXin666/HX-MiteMite}"
APPS_DIR="${APPS_DIR:-${HOME}/Apps}"
export APPS_DIR
SCRIPT=hx-appimage-install.sh

die() { echo "error: $*" >&2; exit 1; }

cmd=install tag="" args=()
while (($#)); do
    case "$1" in
        --check) cmd=check ;;
        rollback | status) cmd="$1" ;;
        --force) args+=(--force) ;;
        --tag) tag="${2:?--tag needs a tag}"; shift ;;
        --tag=*) tag="${1#--tag=}" ;;
        -h | --help) sed -n '2,25p' "${BASH_SOURCE[0]:-$0}" 2>/dev/null | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) die "unknown argument $1" ;;
    esac
    shift
done
for c in curl sha256sum; do command -v "${c}" >/dev/null || die "${c} not found"; done

# no API calls (no rate limit, no token): /releases/latest redirects to /releases/tag/<tag>
base="${MITEMITE_RELEASE_BASE:-}"
if [[ -z "${base}" ]]; then
    if [[ -z "${tag}" ]]; then
        tag="$(curl -fsSL --retry 3 -o /dev/null -w '%{url_effective}' "https://github.com/${REPO}/releases/latest")" ||
            die "no release in ${REPO}"
        [[ "${tag}" == */releases/tag/* ]] || die "${REPO} has no latest release"
        tag="${tag##*/releases/tag/}"
    fi
    base="https://github.com/${REPO}/releases/download/${tag}"
fi

tmp="$(mktemp -d)"
trap 'rm -rf -- "${tmp}"' EXIT
curl -fsSL --retry 3 -o "${tmp}/SHA256SUMS" "${base}/SHA256SUMS" || die "no SHA256SUMS at ${base}"
curl -fsSL --retry 3 -o "${tmp}/${SCRIPT}" "${base}/${SCRIPT}" || die "no ${SCRIPT} at ${base}"
grep -E " \*?${SCRIPT//./\\.}\$" "${tmp}/SHA256SUMS" > "${tmp}/expected" || die "SHA256SUMS does not list ${SCRIPT}"
(cd "${tmp}" && sha256sum -c --quiet expected) || die "${SCRIPT} does not match SHA256SUMS; nothing changed"

# not exec: the EXIT trap removes tmp
case "${cmd}" in
    rollback | status) bash "${tmp}/${SCRIPT}" "${cmd}" --app "${APP}"; exit ;;
    check) bash "${tmp}/${SCRIPT}" check --app "${APP}" --base "${base}"; exit ;;
esac

# an older release's installer (--tag) has no --extract and installs the AppImage as before
grep -q -- '--extract)' "${tmp}/${SCRIPT}" && args+=(--extract)
# the installer names itself for the way back, but its copy in ${tmp} is gone once this exits
bash "${tmp}/${SCRIPT}" install --app "${APP}" --base "${base}" --self-test --desktop "${args[@]}" |
    sed -u "s|back with: .* rollback --app ${APP})|back with: update.sh rollback)|"

legacy="${APPS_DIR}/HX-Miru.AppImage"
if [[ -e "${legacy}" || -L "${legacy}" ]]; then
    if [[ -f "${legacy}" && ! -L "${legacy}" ]]; then
        ln -f -- "${legacy}" "${APPS_DIR}/.old/HX-Miru-$(date +%Y%m%d-%H%M%S).AppImage"
    fi
    ln -sfn -- "${APP}.AppImage" "${legacy}.new" && mv -fT -- "${legacy}.new" "${legacy}"
fi
for k in kbuildsycoca6 kbuildsycoca5; do
    if command -v "${k}" >/dev/null; then "${k}" >/dev/null 2>&1 || true; break; fi
done
echo "back to the previous build with: update.sh rollback"
