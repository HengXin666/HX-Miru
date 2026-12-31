#!/usr/bin/env bash
# Makes an installed desktop entry the default app for every type its MimeType lists (never inode/*, which stays with
# the file manager), or puts the previous defaults back.
#   default-apps.sh set <entry.desktop>       records the previous defaults in ~/.config/<name>/default-apps.before
#   default-apps.sh restore <entry.desktop>   puts the recorded defaults back
set -euo pipefail

die() { echo "error: $*" >&2; exit 1; }
[[ $# == 2 && ( $1 == set || $1 == restore ) ]] || die "usage: $0 set|restore <entry.desktop>"
action="$1"
entry="$2"
id="$(basename -- "${entry}")"
CONFIG_HOME="${XDG_CONFIG_HOME:-${HOME}/.config}"
MIMEAPPS="${CONFIG_HOME}/mimeapps.list"
BACKUP="${CONFIG_HOME}/${id%.desktop}/default-apps.before"

current_default() {
    [[ -f "${MIMEAPPS}" ]] || return 0
    awk -v key="$1" -F= '
        /^\[/ { in_defaults = ($0 == "[Default Applications]"); next }
        in_defaults && $1 == key { print substr($0, length(key) + 2); exit }' "${MIMEAPPS}"
}
set_default() { env -u KDE_SESSION_VERSION XDG_CURRENT_DESKTOP=KDE xdg-mime default "$1" "$2"; }
drop_default() {
    [[ -f "${MIMEAPPS}" ]] || return 0
    awk -v key="$1" -v id="${id}" -F= '
        /^\[/ { in_defaults = ($0 == "[Default Applications]") }
        in_defaults && $1 == key && ($2 == id || $2 == id ";") { next }
        { print }' "${MIMEAPPS}" > "${MIMEAPPS}.new"
    mv -f "${MIMEAPPS}.new" "${MIMEAPPS}"
}

if [[ ${action} == restore ]]; then
    [[ -f "${BACKUP}" ]] || die "nothing recorded in ${BACKUP}; defaults were never changed"
    while IFS='=' read -r type prev; do
        [[ -n "${type}" ]] || continue
        if [[ -n "${prev}" ]]; then set_default "${prev%;}" "${type}"; else drop_default "${type}"; fi
    done < "${BACKUP}"
    rm -f "${BACKUP}"
    echo "restored the default apps recorded before ${id} took them"
    exit 0
fi

[[ -f "${entry}" ]] || die "${entry}: no such file"
command -v xdg-mime >/dev/null || die "xdg-mime not found; install xdg-utils"
types="$(sed -n 's/^MimeType=//p' "${entry}" | tr ';' '\n' | grep -v '^inode/' | grep -v '^$' || true)"
if [[ ! -f "${BACKUP}" ]]; then
    mkdir -p "$(dirname -- "${BACKUP}")"
    for t in ${types}; do prev="$(current_default "${t}")"; [[ "${prev}" == "${id}"* ]] && prev=""; printf '%s=%s\n' "${t}" "${prev}"; done > "${BACKUP}.new"
    mv -f "${BACKUP}.new" "${BACKUP}"
fi
for t in ${types}; do set_default "${id}" "${t}"; done
for k in kbuildsycoca6 kbuildsycoca5; do
    command -v "${k}" >/dev/null && { "${k}" >/dev/null 2>&1 || true; break; }
done
echo "${id} is the default app for $(echo "${types}" | wc -l) types; undo: $0 restore ${entry}"
