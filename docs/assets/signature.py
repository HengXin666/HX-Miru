#!/usr/bin/env python3
# Signature card rife.svg: measured RIFE 2x throughput per resolution against the source frame rate it has to keep up with,
# from showcase.json "signature" (numbers copied from docs/rife-bench.md); bars grow once, the target line keeps marching
# Usage: python3 docs/assets/signature.py docs/assets/showcase.json --skill <hx-readme-showcase dir>
import argparse
import json
import sys
from pathlib import Path

W, H = 1200, 400
LEFT, RIGHT, TOP, BOTTOM = 90, 40, 96, 330


def render(spec, kit):
    sig, pal = spec["signature"], kit.palette(spec)
    colors = [pal["a1"], pal["a2"]]
    top = sig["max"]
    span = BOTTOM - TOP

    def ypos(v):
        return BOTTOM - min(v, top) / top * span

    out = [
        f'<text class="mono" x="40" y="42" font-size="14" letter-spacing="2" style="fill:{pal["a1"]}">{kit.esc(sig["kicker"])}</text>',
        f'<text x="40" y="70" font-size="{kit.fit_size(sig["title"], 19, W - 80)}" font-weight="700">{kit.esc(sig["title"])}</text>',
    ]
    for t in sig["ticks"]:
        y = ypos(t)
        out.append(f'<path d="M{LEFT} {y:.0f}H{W - RIGHT}" stroke="{pal["line"]}" stroke-width="1"/>')
        out.append(f'<text class="mute mono" x="{LEFT - 12}" y="{y + 5:.0f}" font-size="13" text-anchor="end">{t}</text>')
    groups = sig["groups"]
    slot = (W - LEFT - RIGHT) / len(groups)
    bw = min(64, (slot - 60) / max(len(g["bars"]) for g in groups))
    n = 0
    for g_i, g in enumerate(groups):
        gx = LEFT + g_i * slot + (slot - bw * len(g["bars"]) - 12 * (len(g["bars"]) - 1)) / 2
        for b_i, b in enumerate(g["bars"]):
            x = gx + b_i * (bw + 12)
            y = ypos(b["value"])
            color = colors[b_i % 2]
            ok = b["value"] >= sig["target"]["value"]
            out.append(
                f'<g class="grow" style="animation-delay:{0.2 + n * 0.08:.2f}s"><rect x="{x:.0f}" y="{y:.1f}" width="{bw:.0f}" height="{BOTTOM - y:.1f}" rx="6" '
                f'fill="{color}" fill-opacity="{0.95 if ok else 0.45}"/></g>'
                f'<text x="{x + bw / 2:.0f}" y="{y - 8:.0f}" font-size="14" font-weight="700" text-anchor="middle" style="fill:{color}">{b["value"]}</text>'
            )
            n += 1
        out.append(f'<text x="{LEFT + g_i * slot + slot / 2:.0f}" y="{BOTTOM + 26}" font-size="15" font-weight="700" text-anchor="middle">{kit.esc(g["label"])}</text>')
        if g.get("note"):
            out.append(f'<text class="mute" x="{LEFT + g_i * slot + slot / 2:.0f}" y="{BOTTOM + 48}" font-size="13" text-anchor="middle">{kit.esc(g["note"])}</text>')
    ty = ypos(sig["target"]["value"])
    out.append(f'<path class="march" d="M{LEFT} {ty:.1f}H{W - RIGHT}" stroke="{pal["a3"]}" stroke-width="2.5" fill="none"/>')
    out.append(f'<text x="{W - RIGHT}" y="{ty - 10:.0f}" font-size="14" text-anchor="end" style="fill:{pal["a3"]}">{kit.esc(sig["target"]["label"])}</text>')
    lx = W - RIGHT
    for i, name in reversed(list(enumerate(sig["legend"]))):
        w = kit.text_width(name, 14) + 26
        lx -= w
        out.append(f'<rect x="{lx:.0f}" y="57" width="14" height="14" rx="3" fill="{colors[i % 2]}"/><text class="mute" x="{lx + 20:.0f}" y="69" font-size="14">{kit.esc(name)}</text>')
        lx -= 18
    css = (
        ".grow{transform-box:fill-box;transform-origin:50% 100%;animation:grow 1.2s cubic-bezier(.2,.8,.2,1) both}"
        "@keyframes grow{from{transform:scaleY(0)}}"
    )
    return kit.shell(W, H, sig["label"], "".join(out), pal, css)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("spec")
    ap.add_argument("--skill", required=True, help="hx-readme-showcase skill dir (its scripts/cards/kit.py is reused)")
    args = ap.parse_args()
    sys.path.insert(0, str(Path(args.skill) / "scripts"))
    from cards import kit

    spec = json.loads(Path(args.spec).read_text(encoding="utf-8"))
    target = Path(args.spec).parent / spec["signature"]["file"]
    target.write_text(render(spec, kit), encoding="utf-8")
    print(f"{target}  {target.stat().st_size / 1024:.0f} KiB")


if __name__ == "__main__":
    main()
