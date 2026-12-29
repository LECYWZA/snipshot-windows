"""Generate the multi-resolution Windows application icon for SnipShot.

Requires Pillow. Run from the repository root:
    python tools/make_icon.py
"""
from pathlib import Path

from PIL import Image, ImageDraw


def lerp(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def main():
    scale = 4
    size = 256 * scale
    tile = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle(
        (12 * scale, 12 * scale, 244 * scale, 244 * scale),
        radius=58 * scale,
        fill=255,
    )
    c0, c1, c2 = (79, 132, 255), (52, 157, 255), (36, 202, 242)
    gradient = Image.new("RGBA", (size, size))
    px = gradient.load()
    denom = 2.0 * (size - 1)
    for y in range(size):
        for x in range(size):
            t = (x + y) / denom
            if t < 0.55:
                rgb = lerp(c0, c1, t / 0.55)
            else:
                rgb = lerp(c1, c2, (t - 0.55) / 0.45)
            px[x, y] = rgb + (255,)
    tile.paste(gradient, (0, 0), mask)

    d = ImageDraw.Draw(tile)
    white = (255, 255, 255, 245)
    stroke = 22 * scale
    r = stroke // 2
    for pts in (
        [(62, 110), (62, 62), (110, 62)],
        [(146, 62), (194, 62), (194, 110)],
        [(194, 146), (194, 194), (146, 194)],
        [(110, 194), (62, 194), (62, 146)],
    ):
        pts = [(x * scale, y * scale) for x, y in pts]
        d.line(pts, fill=white, width=stroke, joint="curve")
        for x, y in pts:
            d.ellipse((x - r, y - r, x + r, y + r), fill=white)
    cx, cy = 128 * scale, 128 * scale
    ring = 31 * scale
    d.ellipse((cx - ring, cy - ring, cx + ring, cy + ring), outline=white, width=18 * scale)
    dot = 11 * scale
    d.ellipse((cx - dot, cy - dot, cx + dot, cy + dot), fill=white)

    tiled = tile.resize((256, 256), Image.Resampling.LANCZOS)
    out = Path(__file__).resolve().parent.parent / "resources" / "snipshot.ico"
    out.parent.mkdir(parents=True, exist_ok=True)
    tiled.save(out, format="ICO", sizes=[(16, 16), (20, 20), (24, 24), (32, 32), (40, 40), (48, 48), (64, 64), (128, 128), (256, 256)])
    print("Generated", out, out.stat().st_size, "bytes")


if __name__ == "__main__":
    main()
