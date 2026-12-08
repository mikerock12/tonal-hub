"""Derive the "prata celestial" star sprites from the golden ones (0.23.2).

The seek thumb of the Christmas theme crossfades between the original golden star
(star.webp / star_glow.webp, packaging/generate-christmas-assets.py) and these silver
copies. Shape, alpha and facets stay identical: only the colour changes, so the two
layers line up pixel for pixel. Deterministic; run from the repository root:

    out/tools/python/Scripts/python.exe packaging/generate-christmas-star-silver.py

Writes resources/seasonal/star_silver.webp and star_glow_silver.webp and copies them
to the Android assets. Pipeline only: nothing here ships inside the product.
"""
from pathlib import Path
import shutil

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SEASONAL = ROOT / "resources/seasonal"
ANDROID = ROOT / "android/app/src/main/assets/seasonal"

# Shadow, mid and highlight of the celestial silver (cool blue-white).
SHADOW = np.array([118, 134, 168], dtype=np.float32)
MID = np.array([201, 214, 242], dtype=np.float32)
LIGHT = np.array([246, 250, 255], dtype=np.float32)


def silver(src: Path, dst: Path, gamma: float) -> None:
    rgba = np.asarray(Image.open(src).convert("RGBA"), dtype=np.float32)
    rgb, alpha = rgba[..., :3], rgba[..., 3:]
    luma = (0.2126 * rgb[..., 0] + 0.7152 * rgb[..., 1] + 0.0722 * rgb[..., 2]) / 255.0
    # The golden facets are all bright: a gamma keeps their contrast once they turn silver.
    luma = np.clip(luma, 0.0, 1.0)[..., None] ** gamma
    low = SHADOW + (MID - SHADOW) * np.clip(luma * 2.0, 0.0, 1.0)
    high = MID + (LIGHT - MID) * np.clip(luma * 2.0 - 1.0, 0.0, 1.0)
    out = np.where(luma < 0.5, low, high)
    image = Image.fromarray(np.concatenate([out, alpha], axis=-1).round().astype(np.uint8), "RGBA")
    image.save(dst, "WEBP", quality=92, alpha_quality=100, method=6)


def main() -> None:
    pairs = (("star.webp", "star_silver.webp", 2.2), ("star_glow.webp", "star_glow_silver.webp", 1.0))
    for src, dst, gamma in pairs:
        silver(SEASONAL / src, SEASONAL / dst, gamma)
        shutil.copyfile(SEASONAL / dst, ANDROID / dst)
        print(dst, (SEASONAL / dst).stat().st_size, "bytes")


if __name__ == "__main__":
    main()
