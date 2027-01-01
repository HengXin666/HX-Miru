#!/usr/bin/env bash
# smoke.sh <mitemite-bus-host>: drives HX-MiteMite's D-Bus side with gdbus and qdbus the way the desktop and agents
# do, and checks every answer. Run it on a private bus: dbus-run-session -- tests/dbus/smoke.sh build/.../mitemite-bus-host
# ctest does (dbus_smoke). Needs ffmpeg, gdbus (libglib2.0-bin) and qdbus or qdbus6 (Qt tools)
set -euo pipefail
host=${1:?usage: smoke.sh <mitemite-bus-host>}
[ -n "${DBUS_SESSION_BUS_ADDRESS:-}" ] || { echo "no session bus: run under dbus-run-session" >&2; exit 1; }
for t in ffmpeg gdbus; do command -v "$t" >/dev/null || { echo "SKIP: $t missing"; exit 0; }; done
qdbus=$(command -v qdbus6 || command -v qdbus || true)
[ -z "$qdbus" ] && [ -n "${QT_ROOT_DIR:-}" ] && [ -x "$QT_ROOT_DIR/bin/qdbus" ] && qdbus=$QT_ROOT_DIR/bin/qdbus

work=$(mktemp -d "${TMPDIR:-/tmp}/mitemite-smoke.XXXXXX")
pid=
cleanup() { [ -n "$pid" ] && kill -9 "$pid" 2>/dev/null; rm -rf "$work"; }
trap cleanup EXIT
export XDG_STATE_HOME=$work/state XDG_CACHE_HOME=$work/cache XDG_RUNTIME_DIR=$work/run TMPDIR=$work
mkdir -p "$XDG_RUNTIME_DIR" && chmod 700 "$XDG_RUNTIME_DIR"
video=$work/第01話.mp4
ffmpeg -v error -y -f lavfi -i testsrc=size=64x48:rate=25:duration=60 -pix_fmt yuv420p "$video"

fails=0
ok()   { echo "ok   $*"; }
bad()  { echo "FAIL $*"; fails=$((fails + 1)); }
expect() { # expect <what> <haystack> <needle>
    if [[ "$2" == *"$3"* ]]; then ok "$1"; else bad "$1: wanted [$3] in [$2]"; fi
}
M=(--session --dest org.mpris.MediaPlayer2.hx_mitemite --object-path /org/mpris/MediaPlayer2)
H=(--session --dest org.hx.MiteMite1 --object-path /org/hx/MiteMite1)
P=org.mpris.MediaPlayer2.Player
get() { gdbus call "${M[@]}" --method org.freedesktop.DBus.Properties.Get "$P" "$1"; }
status() { gdbus call "${H[@]}" --method org.hx.MiteMite1.Status; }

"$host" "$video" > "$work/host.log" 2>&1 &
pid=$!
for _ in $(seq 100); do grep -q '^ready' "$work/host.log" && break; sleep 0.1; done
grep -q '^ready' "$work/host.log" || { cat "$work/host.log"; echo "FAIL host never got ready"; exit 1; }
gdbus wait --session --timeout 10 org.mpris.MediaPlayer2.hx_mitemite

expect "MPRIS PlaybackStatus" "$(get PlaybackStatus)" "'Playing'"
expect "MPRIS Identity" "$(gdbus call "${M[@]}" --method org.freedesktop.DBus.Properties.Get org.mpris.MediaPlayer2 Identity)" "'HX-MiteMite'"
md=$(get Metadata)
expect "Metadata title" "$md" "'xesam:title': <'第01話'>"
expect "Metadata album" "$md" "'xesam:album': <'测试番'>"
expect "Metadata length" "$md" "'mpris:length': <int64 60000000>"
expect "Status() playing" "$(status)" '"state":"playing"'
expect "Status() file" "$(status)" "\"file\":\"$video\""

gdbus call "${M[@]}" --method $P.Pause >/dev/null
sleep 0.3
expect "Pause -> Paused" "$(get PlaybackStatus)" "'Paused'"
expect "Pause -> Status paused" "$(status)" '"paused":true'
gdbus call "${M[@]}" --method $P.Play >/dev/null
sleep 0.3
expect "Play -> Playing" "$(get PlaybackStatus)" "'Playing'"

gdbus call "${M[@]}" --method org.freedesktop.DBus.Properties.Set $P Rate '<1.5>' >/dev/null
sleep 0.3
expect "Rate 1.5" "$(status)" '"speed":1.5'
gdbus call "${M[@]}" --method org.freedesktop.DBus.Properties.Set $P Volume '<0.4>' >/dev/null
sleep 0.3
expect "Volume 0.4 -> mpv 40%" "$(status)" '"volume":40'

track=$(get Metadata | grep -o "objectpath '[^']*'" | head -1 | cut -d"'" -f2)
gdbus monitor --session --dest org.mpris.MediaPlayer2.hx_mitemite > "$work/monitor.log" 2>&1 &
mon=$!
sleep 0.5
gdbus call "${M[@]}" --method $P.SetPosition "$track" 30000000 >/dev/null
sleep 0.8
kill "$mon" 2>/dev/null || true
expect "SetPosition emits Seeked" "$(cat "$work/monitor.log")" "Player.Seeked (int64 30"
pos=$(get Position | grep -o 'int64 [0-9]*' | cut -d' ' -f2)
if [ "${pos:-0}" -ge 30000000 ]; then ok "Position after SetPosition ($pos)"; else bad "Position $pos"; fi

gdbus call "${M[@]}" --method $P.Next >/dev/null
sleep 0.3
expect "Next reaches the page" "$(cat "$work/host.log")" "next"
gdbus call "${M[@]}" --method org.mpris.MediaPlayer2.Raise >/dev/null
sleep 0.3
expect "Raise reaches the window" "$(cat "$work/host.log")" "raise"

for _ in $(seq 50); do get Metadata | grep -q mpris:artUrl && break; sleep 0.2; done
art=$(get Metadata | grep -o "'mpris:artUrl': <'file://[^']*'>" | sed "s/.*file:\/\/\([^']*\)'>/\1/")
if [ -n "$art" ] && [ -s "$art" ]; then ok "cover is a current-frame jpg ($(basename "$art"))"; else bad "no cover file: $art"; fi

frame=$work/frame.png
expect "GrabFrame returns the path" "$(gdbus call "${H[@]}" --method org.hx.MiteMite1.GrabFrame "$frame")" "$frame"
if file "$frame" 2>/dev/null | grep -q 'PNG image data, 64 x 48'; then ok "GrabFrame wrote a 64x48 png"; \
elif [ -s "$frame" ]; then ok "GrabFrame wrote $(wc -c < "$frame") bytes"; else bad "GrabFrame wrote nothing"; fi
err=$(gdbus call "${H[@]}" --method org.hx.MiteMite1.GrabFrame /etc/passwd.png 2>&1 || true)
expect "GrabFrame refuses /etc" "$err" "org.hx.MiteMite1.Error.InvalidPath"
err=$(gdbus call "${H[@]}" --method org.hx.MiteMite1.GrabFrame "$work/x.txt" 2>&1 || true)
expect "GrabFrame refuses non-images" "$err" "org.hx.MiteMite1.Error.InvalidPath"
expect "Open(path)" "$(gdbus call "${H[@]}" --method org.hx.MiteMite1.Open "$video")" "(true,)"
expect "Open reaches the window" "$(cat "$work/host.log")" "open $video"

if [ -n "$qdbus" ]; then
    expect "qdbus PlaybackStatus" "$("$qdbus" org.mpris.MediaPlayer2.hx_mitemite /org/mpris/MediaPlayer2 $P.PlaybackStatus)" "Playing"
    "$qdbus" org.mpris.MediaPlayer2.hx_mitemite /org/mpris/MediaPlayer2 $P.PlayPause >/dev/null
    sleep 0.3
    expect "qdbus PlayPause -> Paused" "$("$qdbus" org.hx.MiteMite1 /org/hx/MiteMite1 org.hx.MiteMite1.Status)" '"state":"paused"'
    "$qdbus" org.mpris.MediaPlayer2.hx_mitemite /org/mpris/MediaPlayer2 $P.PlayPause >/dev/null
    expect "qdbus lists both names" "$("$qdbus")" "org.hx.MiteMite1"
else
    echo "skip qdbus checks: no qdbus"
fi

# SIGTERM: the position goes into progress.json, then exit 0
sleep 1
kill -TERM "$pid"
rc=0; wait "$pid" || rc=$?
pid=
expect "SIGTERM reaches the loop" "$(cat "$work/host.log")" "signal 15"
if [ "$rc" = 0 ]; then ok "exit code 0 after SIGTERM"; else bad "exit code $rc after SIGTERM"; fi
prog=$XDG_STATE_HOME/hx-mitemite/progress.json
if [ -f "$prog" ] && python3 - "$prog" "$video" <<'PY'
import json, sys
d = json.load(open(sys.argv[1]))
files = d.get("files", d)
e = files[sys.argv[2]]
assert e["position"] >= 30, e
print("progress.json position", e["position"])
PY
then ok "progress saved on SIGTERM"; else bad "progress.json missing or without position: $(cat "$prog" 2>/dev/null)"; fi
if gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus --method org.freedesktop.DBus.ListNames | grep -q hx_mitemite; then
    bad "MPRIS name still on the bus after exit"; else ok "names gone after exit"; fi

echo "---- host log"; cat "$work/host.log"
[ "$fails" = 0 ] && echo "ALL OK" || { echo "$fails FAILED"; exit 1; }
