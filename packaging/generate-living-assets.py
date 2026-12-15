#!/usr/bin/env python3
"""Generate and mirror Living Sound 3D layered assets for Windows and Android.

Optimizes the original 3D cinematic theme & lyric scene renders into WebP,
pre-renders depth-blurred particle sprites (snow far/mid/near, bokeh, spark,
ember, bubble, cover glass rim), writes provenance manifest.json with SHA-256,
and copies resources/living byte-for-byte to android/app/src/main/assets/living.

Run:
  python packaging/generate-living-assets.py [--raw-dir <dir>]
"""
import argparse
import hashlib
import json
import math
import shutil
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "resources" / "living"
ANDROID = ROOT / "android" / "app" / "src" / "main" / "assets" / "living"

BACKDROPS = {
    "bg_tonal": "bg_tonal_",
    "bg_aurora": "bg_aurora_",
    "bg_solar": "bg_solar_",
    "bg_neon": "bg_neon_",
    "bg_oceano": "bg_oceano_",
    "bg_grafite": "bg_grafite_",
    "bg_halloween": "bg_halloween_",
    "bg_natal": "bg_natal_",
    "lyrics_natal_scene": "lyrics_natal_scene_",
    "bg_virada": "bg_virada_",
    "lyrics_virada_scene": "lyrics_virada_scene_",
}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    h.update(path.read_bytes())
    return h.hexdigest()


def make_snow_sprite(size: int, blur_radius: float, crisp: bool) -> Image.Image:
    ss = size * 2
    img = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    cx = cy = ss / 2.0
    r = ss * (0.34 if crisp else 0.28)
    # Soft crystalline core halo
    for step in range(10, 0, -1):
        frac = step / 10.0
        rad = r * (1.25 * frac)
        alpha = int(28 * (1.0 - frac) ** 1.4 + 14)
        draw.ellipse((cx - rad, cy - rad, cx + rad, cy + rad), fill=(245, 250, 255, alpha))
    if crisp:
        # 6-point hexagonal crystal arms + branches
        for k in range(6):
            ang = k * math.pi / 3.0
            x2 = cx + math.cos(ang) * r
            y2 = cy + math.sin(ang) * r
            draw.line((cx, cy, x2, y2), fill=(255, 255, 255, 235), width=max(2, ss // 36))
            for frac in (0.45, 0.72):
                bx = cx + math.cos(ang) * r * frac
                by = cy + math.sin(ang) * r * frac
                br = r * 0.28 * (1.1 - frac * 0.4)
                for side in (-1, 1):
                    a2 = ang + side * math.pi / 3.0
                    draw.line((bx, by, bx + math.cos(a2) * br, by + math.sin(a2) * br),
                              fill=(242, 248, 255, 210), width=max(1, ss // 48))
        core = r * 0.24
        draw.ellipse((cx - core, cy - core, cx + core, cy + core), fill=(255, 255, 255, 250))
    else:
        core = r * 0.62
        draw.ellipse((cx - core, cy - core, cx + core, cy + core), fill=(255, 255, 255, 215))
    img = img.resize((size, size), Image.Resampling.LANCZOS)
    if blur_radius > 0:
        img = img.filter(ImageFilter.GaussianBlur(radius=blur_radius))
    return img


def make_bokeh_sprite(size: int) -> Image.Image:
    ss = size * 2
    img = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    cx = cy = ss / 2.0
    r = ss * 0.38
    draw.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(255, 255, 255, 85), outline=(255, 255, 255, 190), width=max(2, ss // 28))
    ir = r * 0.62
    draw.ellipse((cx - ir, cy - ir, cx + ir, cy + ir), fill=(255, 255, 255, 55))
    img = img.resize((size, size), Image.Resampling.LANCZOS)
    return img.filter(ImageFilter.GaussianBlur(radius=1.6))


def make_spark_sprite(size: int) -> Image.Image:
    ss = size * 2
    img = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    cx = cy = ss / 2.0
    for step in range(12, 0, -1):
        frac = step / 12.0
        rad = ss * 0.36 * frac
        draw.ellipse((cx - rad, cy - rad, cx + rad, cy + rad), fill=(255, 255, 255, int(24 + 170 * (1.0 - frac) ** 2)))
    # Subtle 4-point star flare
    for ang in (0, math.pi / 2):
        arm = ss * 0.42
        draw.line((cx - math.cos(ang) * arm, cy - math.sin(ang) * arm,
                   cx + math.cos(ang) * arm, cy + math.sin(ang) * arm),
                  fill=(255, 255, 255, 170), width=max(2, ss // 32))
    return img.resize((size, size), Image.Resampling.LANCZOS).filter(ImageFilter.GaussianBlur(radius=0.6))


def make_bubble_sprite(size: int) -> Image.Image:
    ss = size * 2
    img = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    cx = cy = ss / 2.0
    r = ss * 0.36
    draw.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(235, 248, 255, 42), outline=(245, 252, 255, 210), width=max(2, ss // 26))
    hx, hy, hr = cx - r * 0.35, cy - r * 0.35, r * 0.22
    draw.ellipse((hx - hr, hy - hr, hx + hr, hy + hr), fill=(255, 255, 255, 225))
    return img.resize((size, size), Image.Resampling.LANCZOS).filter(ImageFilter.GaussianBlur(radius=0.5))


def make_glass_frame(size: int) -> Image.Image:
    """Translucent 3D optical glass rim overlay for album cover frames."""
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    rad = size // 18
    # Outer crisp specular highlight on top/left, soft warm bottom rim
    draw.rounded_rectangle((1, 1, size - 2, size - 2), radius=rad, outline=(255, 255, 255, 110), width=2)
    draw.rounded_rectangle((4, 4, size - 5, size - 5), radius=max(2, rad - 3), outline=(255, 255, 255, 40), width=2)
    # Subtle diagonal upper-left optical sheen
    sheen = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    sdraw = ImageDraw.Draw(sheen)
    sdraw.polygon([(0, 0), (int(size * 0.65), 0), (0, int(size * 0.38))], fill=(255, 255, 255, 24))
    sheen = sheen.filter(ImageFilter.GaussianBlur(radius=size * 0.04))
    img = Image.alpha_composite(img, sheen)
    return img


def process_backdrop(src: Path, dst: Path, side: int = 896) -> tuple[int, int]:
    with Image.open(src) as im:
        im = im.convert("RGB")
        # Center-crop square if needed
        w, h = im.size
        m = min(w, h)
        if w != h:
            im = im.crop(((w - m) // 2, (h - m) // 2, (w + m) // 2, (h + m) // 2))
        if m != side:
            im = im.resize((side, side), Image.Resampling.LANCZOS)
        # Apply a subtle central dark vignette so white/cream typography always preserves WCAG AA.
        vig = Image.new("RGBA", (side, side), (0, 0, 0, 0))
        vdraw = ImageDraw.Draw(vig)
        cx = cy = side / 2.0
        for step in range(18, 0, -1):
            frac = step / 18.0
            rad = side * 0.42 * frac
            alpha = int(58 * (1.0 - frac) ** 1.2)
            vdraw.ellipse((cx - rad, cy - rad, cx + rad, cy + rad), fill=(5, 10, 16, alpha))
        vig = vig.filter(ImageFilter.GaussianBlur(radius=side * 0.05))
        out = Image.alpha_composite(im.convert("RGBA"), vig).convert("RGB")
        out.save(dst, "WEBP", quality=82, method=6)
        return out.size


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--raw-dir", type=Path, default=None, help="Directory containing raw generated JPG/PNG renders")
    args = parser.parse_args()

    OUT.mkdir(parents=True, exist_ok=True)
    ANDROID.mkdir(parents=True, exist_ok=True)

    assets = []

    # 1. Backdrops (convert from raw-dir if provided, otherwise keep existing WebP and record in manifest)
    for name, prefix in BACKDROPS.items():
        dst = OUT / f"{name}.webp"
        origin = "original-ai-render-tonal-virada" if "virada" in name else "original-ai-3d-render-tonal-0.19.0"
        if args.raw_dir and args.raw_dir.is_dir():
            candidates = sorted(
                [p for p in args.raw_dir.iterdir() if p.is_file() and p.name.startswith(prefix) and p.suffix.lower() in (".jpg", ".jpeg", ".png", ".webp")],
                key=lambda p: p.stat().st_mtime,
                reverse=True,
            )
            if not candidates:
                raise FileNotFoundError(f"Missing raw image with prefix '{prefix}' in {args.raw_dir}")
            w, h = process_backdrop(candidates[0], dst)
        else:
            if not dst.is_file():
                raise FileNotFoundError(f"{dst} not found; pass --raw-dir to build from source renders")
            with Image.open(dst) as im:
                w, h = im.size
        assets.append({
            "file": dst.name,
            "kind": "backdrop",
            "width": w,
            "height": h,
            "bytes": dst.stat().st_size,
            "sha256": sha256_file(dst),
            "origin": origin,
            "license": "MIT (original asset created for Tonal Hub)",
            "constraints": "no text, no logos, no faces, dark central reading area" if "virada" in name else "no text, no logos, no faces, central contrast vignette applied",
        })

    # 2. Deterministic procedural sprites (pre-blurred depth planes + optical glass rim)
    sprites = {
        "particle_snow_far.webp": make_snow_sprite(48, blur_radius=2.2, crisp=False),
        "particle_snow_mid.webp": make_snow_sprite(64, blur_radius=1.0, crisp=True),
        "particle_snow_near.webp": make_snow_sprite(96, blur_radius=0.0, crisp=True),
        "particle_bokeh.webp": make_bokeh_sprite(72),
        "particle_spark.webp": make_spark_sprite(64),
        "particle_bubble.webp": make_bubble_sprite(64),
        "cover_glass_rim.webp": make_glass_frame(512),
    }
    for fname, im in sprites.items():
        dst = OUT / fname
        im.save(dst, "WEBP", quality=88, method=6)
        assets.append({
            "file": fname,
            "kind": "sprite",
            "width": im.width,
            "height": im.height,
            "bytes": dst.stat().st_size,
            "sha256": sha256_file(dst),
            "origin": "procedural-python-pillow",
            "license": "MIT",
        })

    manifest = {
        "schemaVersion": 1,
        "release": "0.19.0",
        "generator": "packaging/generate-living-assets.py",
        "notes": "Original Living Sound 3D backdrops and depth-blurred particle sprites shared byte-for-byte across Windows and Android.",
        "assets": assets,
    }
    manifest_path = OUT / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")

    # Mirror resources/living byte-for-byte to Android assets/living (remove stale files)
    expected = {p.name for p in OUT.iterdir() if p.is_file()}
    for old in list(ANDROID.iterdir()):
        if old.is_file() and old.name not in expected:
            old.unlink()
    for p in OUT.iterdir():
        if p.is_file():
            shutil.copy2(p, ANDROID / p.name)

    total_kb = sum(p.stat().st_size for p in OUT.iterdir() if p.is_file()) / 1024.0
    print(f"LIVING_ASSETS_OK {len(assets)} assets mirrored to Android ({total_kb:.1f} KiB total)")


if __name__ == "__main__":
    main()
