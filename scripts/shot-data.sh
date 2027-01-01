#!/usr/bin/env bash
# Fixtures for `hx-mitemite --screenshot-all`: photos, a mixed folder for 分类, an anime root with a styled .ass track,
# releases.json (the Releases r15 to r21 as packaging/release_notes.py writes them) for 设置 → 更新
# Usage: scripts/shot-data.sh [dir]   (default /tmp/mitemite-shot; needs ffmpeg with libx264)
set -euo pipefail
d="${1:-/tmp/mitemite-shot}"
rm -rf "$d"
mkdir -p "$d/photos" "$d/mixed" "$d/anime"
ff() { ffmpeg -v error -y "$@"; }

# photos: varied generated scenes, one PNG, one animated GIF
srcs=("mandelbrot=size=2400x1600" "testsrc2=size=2400x1600" "gradients=size=2400x1600:c0=0x203060:c1=0xe08040:seed=3"
      "cellauto=size=2400x1600:rule=110" "smptehdbars=size=2400x1600" "gradients=size=2400x1600:c0=0x104030:c1=0x80d0a0:seed=9"
      "life=size=600x400:mold=10:ratio=0.2,scale=2400:1600:flags=neighbor" "rgbtestsrc=size=2400x1600"
      "gradients=size=1600x2400:c0=0x402060:c1=0xf0c0e0:seed=5" "mandelbrot=size=2400x1600:start_scale=0.5"
      "yuvtestsrc=size=2400x1600" "gradients=size=2400x1600:c0=0x101010:c1=0x5070a0:seed=1")
names=("日出" "测试图" "晚霞" "元胞" "色条" "薄荷" "生命游戏" "三原色" "竖幅" "分形" "色度" "夜空")
for i in "${!srcs[@]}"; do
    n=$(printf "%02d" $((i + 1)))
    ff -f lavfi -i "${srcs[$i]}" -frames:v 1 -q:v 3 "$d/photos/$n-${names[$i]}.jpg"
done
ff -f lavfi -i "mandelbrot=size=1200x800:start_scale=1" -frames:v 1 "$d/photos/13-无损.png"
ff -f lavfi -i "testsrc=size=480x320:rate=10:duration=2" "$d/photos/14-动图.gif"
ff -f lavfi -i "testsrc2=size=640x360:rate=24:duration=4" -c:v libx264 -pix_fmt yuv420p "$d/photos/15-短片.mp4"

# mixed: what 分类 splits into 图片/ and 视频/
cp "$d/photos/01-日出.jpg" "$d/photos/05-色条.jpg" "$d/photos/13-无损.png" "$d/photos/14-动图.gif" "$d/mixed/"
for n in 旅行vlog 猫咪; do
    ff -f lavfi -i "testsrc2=size=640x360:rate=24:duration=3" -c:v libx264 -pix_fmt yuv420p "$d/mixed/$n.mp4"
done

# anime: one show with a 30 s episode carrying two audio tracks, chapters and a styled ASS track
show="$d/anime/魔法少女テスト"
mkdir -p "$show"
cat > "$d/subs.ass" <<'ASS'
[Script Info]
ScriptType: v4.00+
PlayResX: 1920
PlayResY: 1080
WrapStyle: 0

[V4+ Styles]
Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding
Style: Default,Noto Sans CJK SC,72,&H00FFFFFF,&H000000FF,&H00402010,&H80000000,0,0,0,0,100,100,0,0,1,4,2,2,60,60,60,1
Style: Sign,Noto Serif CJK JP,64,&H0040C0F0,&H000000FF,&H00101010,&H00000000,1,0,0,0,100,100,2,0,1,3,0,8,60,60,80,1
Style: Karaoke,Noto Sans CJK SC,64,&H00FFFFFF,&H00F0A040,&H00301030,&H80000000,0,0,0,0,100,100,0,0,1,3,1,2,60,60,150,1

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
Dialogue: 0,0:00:01.00,0:00:12.00,Default,,0,0,0,,これは字幕のテストです\N{\fs56}这是 ASS 样式测试
Dialogue: 0,0:00:02.00,0:00:14.00,Sign,,0,0,0,,{\fad(300,300)}第一話「はじまりの朝」
Dialogue: 0,0:00:04.00,0:00:10.00,Karaoke,,0,0,0,,{\k40}き{\k40}ら{\k40}き{\k40}ら{\k60}ひ{\k40}か{\k80}る
ASS
cat > "$d/chapters.txt" <<'CH'
;FFMETADATA1
[CHAPTER]
TIMEBASE=1/1000
START=0
END=5000
title=冷开场
[CHAPTER]
TIMEBASE=1/1000
START=5000
END=12000
title=OP
[CHAPTER]
TIMEBASE=1/1000
START=12000
END=30000
title=本篇
CH
ff -f lavfi -i "testsrc2=size=1280x720:rate=24:duration=30" -f lavfi -i "sine=frequency=440:duration=30" \
   -f lavfi -i "sine=frequency=660:duration=30" -i "$d/subs.ass" -i "$d/chapters.txt" \
   -map 0:v -map 1:a -map 2:a -map 3:s -map_metadata 4 -map_chapters 4 \
   -c:v libx264 -preset veryfast -pix_fmt yuv420p -c:a aac -c:s ass \
   -metadata:s:a:0 language=jpn -metadata:s:a:0 title=日语 -metadata:s:a:1 language=jpn -metadata:s:a:1 title=评论音轨 \
   -metadata:s:s:0 language=chi -metadata:s:s:0 title=简日双语 -metadata title=はじまりの朝 \
   "$show/[MiteMite] 魔法少女テスト - 01 [1080p].mkv"
for ep in 02 03 SP; do
    ff -f lavfi -i "testsrc=size=640x360:rate=24:duration=4" -c:v libx264 -pix_fmt yuv420p "$show/[MiteMite] 魔法少女テスト - $ep [1080p].mkv"
done
show2="$d/anime/星间旅行 第二季"
mkdir -p "$show2"
for ep in 01 02 03 04 05 06; do
    ff -f lavfi -i "mandelbrot=size=640x360:rate=24,trim=duration=3" -c:v libx264 -pix_fmt yuv420p "$show2/[Group] Hoshi no Tabi S2 - $ep [WebRip 1080p HEVC].mp4"
done
show3="$d/anime/日常の記録"
mkdir -p "$show3"
for ep in 1 2 3 10 11 12; do
    ff -f lavfi -i "smptehdbars=size=640x360:rate=24:duration=3" -c:v libx264 -pix_fmt yuv420p "$show3/日常の記録 第${ep}話.mp4"
done
rm -f "$d/subs.ass" "$d/chapters.txt"
cp "$(dirname -- "${BASH_SOURCE[0]}")/shot-releases.json" "$d/releases.json"
echo "fixtures in $d"
