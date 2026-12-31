#!/usr/bin/env bash
# Makes an installed desktop entry the default app for every type its MimeType lists (never inode/*, which stays with
# the file manager), or puts the previous defaults back. Idempotent.
#   default-apps.sh set <entry.desktop>       records the previous values in ~/.config/<name>/default-apps.before
#   default-apps.sh restore <entry.desktop>   puts the recorded values back, byte for byte
#
# KDE (kbuildsycoca) and GIO resolve each key of mimeapps.list to its canonical type before ranking, so
# video/x-m4v=mpv.desktop competes with video/mp4=<entry> for the same type and the winner depends on parse order.
# For each listed type this writes, in ~/.config/mimeapps.list:
#   [Default Applications]  the listed name, its canonical name and every alias key already there  = <entry>
#   [Added Associations]    the listed name and its canonical name                                   <entry> first
#   [Removed Associations]  <entry> taken out of every key of that type
# then refreshes KDE's ksycoca. Aliases come from shared-mime-info's mime/aliases in the XDG data dirs.
# HX-MiteMite was called HX-Miru: for hx-mitemite.desktop both actions first take over what hx-miru.desktop left, its
# record in ~/.config/hx-miru/default-apps.before and the keys of mimeapps.list naming it.
set -euo pipefail

die() { echo "error: $*" >&2; exit 1; }
[[ $# == 2 && ( $1 == set || $1 == restore ) ]] || die "usage: $0 set|restore <entry.desktop>"
action="$1"
entry="$2"
id="$(basename -- "${entry}")"
config_home="${XDG_CONFIG_HOME:-${HOME}/.config}"
list="${config_home}/mimeapps.list"
backup="${config_home}/${id%.desktop}/default-apps.before"
DEF='Default Applications'
ADD='Added Associations'
REM='Removed Associations'
legacy_id=""
[[ ${id} == hx-mitemite.desktop ]] && legacy_id=hx-miru.desktop

# rewrite <ops-file>: applies ops to mimeapps.list in one pass, keeping every other line as it is.
# Each op is "<section>\t<key>\t<op>\t<value>", op one of
#   own      value becomes <entry> (unchanged when it already is)
#   first    <entry> moves to the front of the list (unchanged when it already is first)
#   drop     <entry> leaves the list; an emptied key goes
#   put      value becomes <value> exactly; a key that is not there is added
#   del      the key goes
#   delsec   the section header goes when no keys are left under it, with the blank line we put before it
# Keys an op names that are not in their section are added at its end; a missing section is added at the end of the
# file after a blank line.
rewrite() {
    local ops="$1" tmp="${list}.new"
    [[ -f "${list}" ]] || : > "${list}"
    awk -F '\t' -v id="${id}" '
        function trim_id(v,   n, i, parts, out) {
            n = split(v, parts, ";"); out = ""
            for (i = 1; i <= n; i++) if (parts[i] != "" && parts[i] != id) out = out parts[i] ";"
            return out
        }
        function apply(sec, key, val,   o) {
            o = op[sec SUBSEP key]
            if (o == "own") return (val == id || val == id ";") ? val : id
            if (o == "first") { if (index(val ";", id ";") == 1) return val; return id ";" trim_id(val) }
            if (o == "drop") return trim_id(val) == "" ? "\001" : (trim_id(val) == val ? val : trim_id(val))
            if (o == "put") return arg[sec SUBSEP key]
            if (o == "del") return "\001"
            return val
        }
        function flush(sec,   i, k, v) {
            for (i = 1; i <= nkeys[sec]; i++) {
                k = keys[sec, i]
                if (done[sec SUBSEP k]) continue
                o = op[sec SUBSEP k]
                if (o == "own") v = id
                else if (o == "first") v = id ";"
                else if (o == "put") v = arg[sec SUBSEP k]
                else continue
                lines[++n] = k "=" v
            }
        }
        FNR == NR {
            if ($3 == "delsec") { delsec[$1] = 1; next }
            if (!(($1 SUBSEP $2) in op)) keys[$1, ++nkeys[$1]] = $2
            op[$1 SUBSEP $2] = $3; arg[$1 SUBSEP $2] = $4; want[$1] = 1
            if (!($1 in order)) { order[$1] = ++nsec; secs[nsec] = $1 }
            next
        }
        /^\[.*\]$/ {
            if (cur != "") flush(cur)
            cur = substr($0, 2, length($0) - 2); seen[cur] = 1; header[cur] = ++n; lines[n] = $0
            next
        }
        cur != "" && index($0, "=") > 1 {
            k = substr($0, 1, index($0, "=") - 1)
            if ((cur SUBSEP k) in op) {
                done[cur SUBSEP k] = 1
                v = apply(cur, k, substr($0, length(k) + 2))
                if (v == "\001") next
                lines[++n] = k "=" v
                next
            }
        }
        { lines[++n] = $0 }
        END {
            if (cur != "") flush(cur)
            for (s = 1; s <= nsec; s++) {
                sec = secs[s]
                if (sec in seen || !want[sec]) continue
                start = n
                if (n > 0 && lines[n] != "") lines[++n] = ""
                header[sec] = ++n; lines[n] = "[" sec "]"
                flush(sec)
                if (n == header[sec]) n = start # nothing to add after all
            }
            for (sec in delsec) {
                h = header[sec]
                if (!h) continue
                empty = 1
                for (i = h + 1; i <= n && lines[i] !~ /^\[.*\]$/; i++) if (lines[i] != "") empty = 0
                if (!empty) continue
                gone[h] = 1
                if (h > 1 && lines[h - 1] == "") gone[h - 1] = 1
            }
            last = n
            while (last > 0 && gone[last]) last--
            for (i = 1; i <= last; i++) if (!gone[i]) print lines[i]
        }' "${ops}" "${list}" > "${tmp}"
    if cmp -s "${tmp}" "${list}"; then rm -f "${tmp}"; else mv -f "${tmp}" "${list}"; fi
}

# the record under the old name becomes this one's (when both exist, the old record's keys win: it saw the values
# first); mimeapps.list keys naming the old id name this one instead
take_over_legacy() {
    [[ -n "${legacy_id}" ]] || return 0
    local old="${config_home}/${legacy_id%.desktop}/default-apps.before"
    if [[ -f "${old}" ]]; then
        mkdir -p "$(dirname -- "${backup}")"
        if [[ -f "${backup}" ]]; then
            awk 'function k(l) { return index(l, "=") ? substr(l, 1, index(l, "=")) : l }
                 FILENAME == ARGV[1] { seen[k($0)] = 1; print; next }
                 !(k($0) in seen) { print }' "${old}" "${backup}" > "${backup}.new"
            mv -f "${backup}.new" "${backup}"
            rm -f "${old}"
        else
            mv -f "${old}" "${backup}"
        fi
        rmdir "$(dirname -- "${old}")" 2>/dev/null || true
    fi
    [[ -f "${list}" ]] && grep -qF "${legacy_id}" "${list}" || return 0
    awk -v old="${legacy_id}" -v id="${id}" '
        /^\[.*\]$/ || index($0, "=") <= 1 { print; next }
        {
            k = substr($0, 1, index($0, "=")); v = substr($0, length(k) + 1)
            n = split(v, parts, ";"); out = ""; delete had
            for (i = 1; i <= n; i++) {
                p = parts[i] == old ? id : parts[i]
                if (p == "" || (p in had)) continue
                had[p] = 1; out = out (out == "" ? "" : ";") p
            }
            if (v ~ /;$/) out = out ";"
            print k out
        }' "${list}" > "${list}.new"
    mv -f "${list}.new" "${list}"
}

refresh_ksycoca() {
    local k
    for k in kbuildsycoca6 kbuildsycoca5; do
        if command -v "${k}" >/dev/null; then "${k}" >/dev/null 2>&1 || echo "warning: ${k} failed" >&2; return; fi
    done
}

take_over_legacy

if [[ ${action} == restore ]]; then
    [[ -f "${backup}" ]] || die "nothing recorded in ${backup}; defaults were never changed"
    ops="$(mktemp)"
    trap 'rm -f "${ops}"' EXIT
    # "[section]key=value" or "key=value" for [Default Applications]; an empty value was no key; "[section]" alone was
    # no section
    while IFS= read -r line; do
        [[ -n "${line}" ]] || continue
        sec="${DEF}"
        if [[ ${line} == \[*\]* ]]; then sec="${line%%]*}"; sec="${sec#[}"; line="${line#*]}"; fi
        if [[ -z "${line}" ]]; then printf '%s\t\tdelsec\t\n' "${sec}" >> "${ops}"; continue; fi
        key="${line%%=*}"; val="${line#*=}"
        if [[ -n "${val}" ]]; then printf '%s\t%s\tput\t%s\n' "${sec}" "${key}" "${val}"; else printf '%s\t%s\tdel\t\n' "${sec}" "${key}"; fi >> "${ops}"
    done < "${backup}"
    rewrite "${ops}"
    rm -f "${backup}"
    rmdir "$(dirname -- "${backup}")" 2>/dev/null || true
    refresh_ksycoca
    echo "restored the default apps recorded before ${id} took them"
    exit 0
fi

[[ -f "${entry}" ]] || die "${entry}: no such file"
types="$(sed -n 's/^MimeType=//p' "${entry}" | tr ';' '\n' | grep -v '^inode/' | grep -v '^$' || true)"
[[ -n "${types}" ]] || die "${entry} lists no MimeType"

# alias -> canonical type, user's data dir first as shared-mime-info reads them
IFS=: read -r -a data_dirs <<< "${XDG_DATA_HOME:-${HOME}/.local/share}:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
alias_files=()
for d in "${data_dirs[@]}"; do [[ -n "${d}" && -f "${d}/mime/aliases" ]] && alias_files+=("${d}/mime/aliases"); done

# current keys of the three sections, "section\tkey\tvalue"
current="$(mktemp)"
ops="$(mktemp)"
listed="$(mktemp)"
trap 'rm -f "${current}" "${ops}" "${listed}"' EXIT
printf '%s\n' "${types}" > "${listed}"
if [[ -f "${list}" ]]; then
    awk '/^\[.*\]$/ { sec = substr($0, 2, length($0) - 2); next }
         sec != "" && index($0, "=") > 1 { k = substr($0, 1, index($0, "=") - 1); print sec "\t" k "\t" substr($0, length(k) + 2) }' \
        "${list}" > "${current}"
fi

# ops: one canonical class per listed type
awk -F '\t' -v id="${id}" -v DEF="${DEF}" -v ADD="${ADD}" -v REM="${REM}" '
    FILENAME == ARGV[1] { listed[++nt] = $0; next }
    FILENAME ~ /aliases$/ { split($0, a, " "); if (!(a[1] in canon)) canon[a[1]] = a[2]; next }
    { cur[++nc] = $0 }
    function c(t) { return (t in canon) ? canon[t] : t }
    function emit(sec, key, o) { if (!((sec SUBSEP key) in out)) { out[sec SUBSEP key] = 1; print sec "\t" key "\t" o "\t" } }
    END {
        for (i = 1; i <= nt; i++) {
            t = listed[i]; k = c(t)
            emit(DEF, t, "own"); emit(DEF, k, "own"); emit(ADD, k, "first"); emit(ADD, t, "first")
            for (j = 1; j <= nc; j++) {
                split(cur[j], f, "\t")
                if (c(f[2]) != k) continue
                if (f[1] == DEF) emit(DEF, f[2], "own")
                if (f[1] == REM && index(";" f[3] ";", ";" id ";")) emit(REM, f[2], "drop")
            }
        }
    }' "${listed}" "${alias_files[@]}" "${current}" > "${ops}"

# record what each touched key held before, once: a later set keeps the first record and only adds keys it never saw
mkdir -p "$(dirname -- "${backup}")"
touch "${backup}"
awk -F '\t' -v DEF="${DEF}" '
    FILENAME == ARGV[1] { line = $0; sec = DEF
                          if (line ~ /^\[[^]]*\]/) { sec = substr(line, 2, index(line, "]") - 2); line = substr(line, index(line, "]") + 1) }
                          if (line == "") hadsec[sec] = 1; else rec[sec SUBSEP substr(line, 1, index(line, "=") - 1)] = 1
                          next }
    FILENAME == ARGV[2] { val[$1 SUBSEP $2] = $3; have[$1] = 1; next }
    {
        sec = $1; key = $2
        if (!(sec in have) && !(sec in hadsec) && !(sec in noted)) { noted[sec] = 1; print "[" sec "]" }
        if ((sec SUBSEP key) in rec) next
        rec[sec SUBSEP key] = 1
        print (sec == DEF ? "" : "[" sec "]") key "=" val[sec SUBSEP key]
    }' "${backup}" "${current}" "${ops}" >> "${backup}"

rewrite "${ops}"
refresh_ksycoca
echo "${id} is the default app for $(wc -l <<< "${types}") types; undo: $0 restore ${entry}"
