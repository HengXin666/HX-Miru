#!/usr/bin/env bash
# packaging/update.sh against releases on disk (MITEMITE_RELEASE_BASE=file://...) carrying fake AppImages and HX-UI-Qt's
# hx-appimage-install.sh: install, upgrade, other apps' builds in ~/Apps/.old left alone, 3 kept, the HX-Miru name,
# a tampered install script refused, rollback
# Usage: update-test.sh <path of HX-UI-Qt packaging/hx-appimage-install.sh>
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
UPDATE="${HERE}/../update.sh"
INSTALLER="$(cd "$(dirname "${1:?path of hx-appimage-install.sh}")" && pwd)/$(basename "$1")"
d="$(mktemp -d)"; trap 'rm -rf -- "${d}"' EXIT
export HOME="${d}/home" XDG_DATA_HOME="${d}/home/.local/share" APPS_DIR="${d}/home/Apps"
mkdir -p "${HOME}" "${APPS_DIR}/.old" "${d}/bin"
# update.sh refreshes KDE's menu cache; not from a test
for k in kbuildsycoca6 kbuildsycoca5; do printf '#!/bin/sh\n' > "${d}/bin/${k}"; chmod +x "${d}/bin/${k}"; done
export PATH="${d}/bin:${PATH}" TMPDIR="${d}/tmp"
mkdir -p "${TMPDIR}"
A="${APPS_DIR}"
ARCH="$(uname -m)"
fails=0

ok() { echo "ok   $*"; }
bad() { echo "FAIL $*"; fails=$((fails + 1)); cat "${d}/out" 2>/dev/null || true; }
not() { ! "$@"; }
check() { local what="$1"; shift; if "$@"; then ok "${what}"; else bad "${what}"; fi; }

# release <version>: rel/<version>/{HX-MiteMite-<version>-<arch>.AppImage, hx-appimage-install.sh, SHA256SUMS}
release() {
    local dir="${d}/rel/$1" f
    mkdir -p "${dir}"
    f="${dir}/HX-MiteMite-$1-${ARCH}.AppImage"
    cp "$(type -P true)" "${f}"
    printf 'AI\002' | dd of="${f}" bs=1 seek=8 conv=notrunc status=none
    printf '\nbuild-%s\n' "$1" >> "${f}"
    cp "${INSTALLER}" "${dir}/hx-appimage-install.sh"
    (cd "${dir}" && sha256sum HX-MiteMite-*.AppImage hx-appimage-install.sh > SHA256SUMS)
}
upd() { local v="$1"; shift; MITEMITE_RELEASE_BASE="file://${d}/rel/${v}" bash "${UPDATE}" "$@" >"${d}/out" 2>&1; }
linked() { [[ "$(readlink "${A}/HX-MiteMite.AppImage")" == "HX-MiteMite-$1-${ARCH}.AppImage" ]]; }
mine() { find "${A}/.old" -name 'HX-MiteMite-*.AppImage' | wc -l; }

for v in 1.0.0 1.1.0 1.2.0 1.3.0 1.4.0 1.5.0; do release "${v}"; done
# what other apps keep in ~/Apps/.old
for f in HX-Island-0.1.0-x86_64.AppImage HX-Island-0.2.0-x86_64.AppImage HX-Erabu.prev HX-Tokei-legacy.AppImage; do
    echo other > "${A}/.old/${f}"
done
echo miru > "${A}/HX-Miru.AppImage"

check "fresh install" upd 1.0.0
check "link to 1.0.0" linked 1.0.0
check "swap record pending" grep -q '"state": "pending"' "${A}/.old/HX-MiteMite.swap.json"
check "HX-Miru name is a link to the new one" [ "$(readlink "${A}/HX-Miru.AppImage")" = HX-MiteMite.AppImage ]
check "HX-Miru build kept in .old" grep -qx miru "$(ls "${A}"/.old/HX-Miru-*.AppImage)"
for v in 1.1.0 1.2.0 1.3.0 1.4.0 1.5.0; do check "upgrade to ${v}" upd "${v}"; done
check "link to 1.5.0" linked 1.5.0
check "3 builds of HX-MiteMite kept" [ "$(mine)" = 3 ]
for f in HX-Island-0.1.0-x86_64.AppImage HX-Island-0.2.0-x86_64.AppImage HX-Erabu.prev HX-Tokei-legacy.AppImage; do
    check "other app's ${f} untouched" grep -qx other "${A}/.old/${f}"
done
check "--check changes nothing" upd 1.4.0 --check
check "still 1.5.0" linked 1.5.0

release 9.9.9
echo 'echo tampered' >> "${d}/rel/9.9.9/hx-appimage-install.sh"
check "tampered install script refused" not upd 9.9.9
check "tampered release changed nothing" linked 1.5.0

check "rollback" upd 1.5.0 rollback
check "link back to 1.4.0" linked 1.4.0
check "1.5.0 rejected" grep -q '"1.5.0"' "${A}/.old/HX-MiteMite.swap.json"

check "no temporary directory left" [ -z "$(ls -A "${TMPDIR}")" ]

echo "${fails} failed"
((fails == 0))
