#!/usr/bin/env bash
# Checks packaging/default-apps.sh the way KDE reads its result: in a throwaway HOME holding a real user's
# mimeapps.list (mpv and Gwenview were the defaults), `set` must make KApplicationTrader pick hx-mitemite.desktop for
# every type the desktop entry lists and every image and video suffix src/core/MediaTypes.cpp opens, a second `set`
# must change nothing, and `restore` must give back the original file byte for byte. What a `set` under the old name
# hx-miru.desktop left (its record in ~/.config/hx-miru, its keys) must move over to hx-mitemite.desktop.
# Needs cmake, a C++ compiler, Qt 6 Core, KF6Service (kbuildsycoca6) and shared-mime-info.
set -euo pipefail

here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
pkg="$(dirname -- "${here}")"
root="$(dirname -- "${pkg}")"
id=hx-mitemite.desktop
work="$(mktemp -d)"
trap 'rm -rf "${work}"' EXIT

cmake -S "${here}" -B "${work}/build" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "${work}/build" >/dev/null

# a throwaway XDG world: user config and data, a "system" data dir with mpv and Gwenview, a menu so ksycoca indexes it
r="${work}/r"
mkdir -p "${r}/home" "${r}/config" "${r}/data/applications" "${r}/sys" "${r}/xdg/menus" "${r}/cache" "${r}/run" "${r}/bin"
chmod 700 "${r}/run"
cp -r "${here}/fixtures/applications" "${r}/sys/"
cp "${here}/fixtures/mimeapps.list" "${r}/config/mimeapps.list"
printf '#!/bin/sh\n' > "${r}/bin/hx-mitemite"; chmod +x "${r}/bin/hx-mitemite"
sed -e "s#^Exec=.*#Exec=${r}/bin/hx-mitemite %f#" -e "s#^TryExec=.*#TryExec=${r}/bin/hx-mitemite#" \
    "${pkg}/hx-mitemite.desktop" > "${r}/data/applications/${id}"
cat > "${r}/xdg/menus/applications.menu" <<'MENU'
<!DOCTYPE Menu PUBLIC "-//freedesktop//DTD Menu 1.0//EN" "http://www.freedesktop.org/standards/menu-spec/1.0/menu.dtd">
<Menu><Name>Applications</Name><DefaultAppDirs/><Include><All/></Include></Menu>
MENU
export HOME="${r}/home" XDG_CONFIG_HOME="${r}/config" XDG_DATA_HOME="${r}/data" XDG_CACHE_HOME="${r}/cache" \
    XDG_RUNTIME_DIR="${r}/run" XDG_DATA_DIRS="${r}/sys:/usr/local/share:/usr/share" XDG_CONFIG_DIRS="${r}/xdg" \
    XDG_CURRENT_DESKTOP=KDE QT_QPA_PLATFORM=offscreen
unset KDE_SESSION_VERSION DBUS_SESSION_BUS_ADDRESS
list="${XDG_CONFIG_HOME}/mimeapps.list"

# what MediaTypes.cpp opens, minus editor documents (Krita, GIMP, Photoshop, OpenRaster), which stay with their editors
suffixes="$(sed -n '/imageSuffixes()/,/otherSuffixes()/p' "${root}/src/core/MediaTypes.cpp" | grep -o 'u"[a-z0-9]*"_s' |
    sed 's/^u"//; s/"_s$//' | grep -vxE 'kra|xcf|psd|ora')"
listed="$(sed -n 's/^MimeType=//p' "${pkg}/hx-mitemite.desktop" | tr ';' '\n' | grep -v '^inode/' | grep -v '^$')"
names="${listed}"
for s in ${suffixes}; do names+=$'\n'"x.${s}"; done

fail=0
check() { # every listed type and suffix opens with hx-mitemite
    kbuildsycoca6 --noincremental >/dev/null 2>&1
    local arg mime app bad=0
    while read -r arg mime app; do
        [[ "${mime}" == application/octet-stream ]] && continue # this shared-mime-info has no type for it
        [[ "${app}" == "${id}" ]] || { echo "  ${arg} (${mime}) opens with ${app}"; bad=$((bad + 1)); }
    done < <("${work}/build/kde-preferred" ${names} 2>/dev/null)
    return "${bad}"
}
step() { echo "== $*"; }

step "set: KDE opens every image and video type with ${id}"
"${pkg}/default-apps.sh" set "${r}/data/applications/${id}" >/dev/null
check || { echo "FAIL: $? types still open with another app"; fail=1; }
grep -qx 'x-scheme-handler/https=firefox.desktop' "${list}" || { echo "FAIL: unrelated entries changed"; fail=1; }

step "set again changes nothing"
before="$(sha256sum < "${list}")"
"${pkg}/default-apps.sh" set "${r}/data/applications/${id}" >/dev/null
[[ "$(sha256sum < "${list}")" == "${before}" ]] || { echo "FAIL: second set rewrote mimeapps.list"; diff <(echo) <(echo) || true; fail=1; }

step "restore gives back the original mimeapps.list"
"${pkg}/default-apps.sh" restore "${r}/data/applications/${id}" >/dev/null
cmp -s "${list}" "${here}/fixtures/mimeapps.list" || { echo "FAIL: restore differs:"; diff "${here}/fixtures/mimeapps.list" "${list}" | head -20; fail=1; }

step "set takes over what hx-miru.desktop left, restore still gives back the original"
legacy="${r}/data/applications/hx-miru.desktop"
cp "${r}/data/applications/${id}" "${legacy}"
"${pkg}/default-apps.sh" set "${legacy}" >/dev/null # the same script under the old id writes ~/.config/hx-miru
rm -f "${legacy}"
[[ -f "${XDG_CONFIG_HOME}/hx-miru/default-apps.before" ]] || { echo "FAIL: no record under the old name"; fail=1; }
"${pkg}/default-apps.sh" set "${r}/data/applications/${id}" >/dev/null
[[ ! -e "${XDG_CONFIG_HOME}/hx-miru" ]] || { echo "FAIL: ~/.config/hx-miru is still there"; fail=1; }
[[ -f "${XDG_CONFIG_HOME}/hx-mitemite/default-apps.before" ]] || { echo "FAIL: the record did not move"; fail=1; }
! grep -q 'hx-miru\.desktop' "${list}" || { echo "FAIL: mimeapps.list still names hx-miru.desktop"; fail=1; }
check || { echo "FAIL: $? types open with another app after the move"; fail=1; }
"${pkg}/default-apps.sh" restore "${r}/data/applications/${id}" >/dev/null
cmp -s "${list}" "${here}/fixtures/mimeapps.list" || { echo "FAIL: restore after the move differs:"; diff "${here}/fixtures/mimeapps.list" "${list}" | head -20; fail=1; }

[[ ${fail} == 0 ]] && echo "PASS" || echo "FAILED"
exit "${fail}"
