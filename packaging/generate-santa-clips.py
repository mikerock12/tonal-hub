#!/usr/bin/env python3
"""Generate dedicated 3D multi-animation Christmas Santa WebP clips.

Reads the 7 chroma-keyed 3D Santa keyframes plus the existing static/twinkle
Christmas stage from resources/seasonal/santa.webp (which remains intact for
dance-a / compatibility checks), produces 7 seamless-loop 384x384 RGBA
animated WebP clips matched to LivingSceneEngine::SantaPose, writes
resources/seasonal/santa-clips.json, and mirrors all seasonal assets to
android/app/src/main/assets/seasonal/.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import shutil
import sys
from pathlib import Path
from typing import Callable

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageSequence

ROOT = Path(__file__).resolve().parent.parent
SEASONAL_DIR = ROOT / "resources" / "seasonal"
ANDROID_SEASONAL_DIR = ROOT / "android" / "app" / "src" / "main" / "assets" / "seasonal"
MANIFEST_PATH = SEASONAL_DIR / "santa-clips.json"

DEFAULT_ARTIFACT_DIR = Path(
    os.path.expanduser("~") + r"\.gemini\antigravity\brain\b8d3097d-79b1-4d54-b031-96d169cea332"
)

# 0.23.2: keyframes of the beer / guitar / sing / tickle clips (image-generator, 08/12/2026).
NEW_ARTIFACT_DIR = Path(
    os.path.expanduser("~") + r"\.gemini\antigravity\brain\d1c074cd-0b09-4a40-b763-bcfaeaf042bb"
)

OUT_SIDE = 384
WEBP_QUALITY = 74
WEBP_ALPHA_QUALITY = 85
WEBP_METHOD = 6

CLIP_SPECS = [
    {
        "id": "idle",
        "file": "santa_idle.webp",
        "source": "santa_idle_a_v3_1796155775813.jpg",
        "poses": ["idle", "paused", "buffering"],
        "frames": 18,
        "duration_ms": 100,
        "target_height": 238,
        "foot_y": 344,
        "center_x": 157,
        "title": "Papai Noel com caneca de chocolate quente",
    },
    {
        "id": "sway",
        "file": "santa_sway.webp",
        "source": "santa_sway_a_v2_1796155763219.jpg",
        "poses": ["sway"],
        "frames": 18,
        "duration_ms": 90,
        "target_height": 238,
        "foot_y": 344,
        "center_x": 158,
        "title": "Papai Noel no balanco suave estalando os dedos",
    },
    {
        "id": "dance-b",
        "file": "santa_dance_b.webp",
        "source": "santa_dance_b_a_framed_1796155758552.jpg",
        "poses": ["dance-b"],
        "frames": 20,
        "duration_ms": 80,
        "target_height": 240,
        "foot_y": 344,
        "center_x": 156,
        "title": "Papai Noel dancando com palmas e passo animado",
    },
    {
        "id": "accent",
        "file": "santa_accent.webp",
        "source": "santa_accent_a_bell_prep_v2_1796155755874.jpg",
        "poses": ["accent"],
        "frames": 18,
        "duration_ms": 80,
        "target_height": 238,
        "foot_y": 344,
        "center_x": 159,
        "title": "Papai Noel tocando sino dourado",
    },
    {
        "id": "handoff",
        "file": "santa_handoff.webp",
        "source": "santa_handoff_a_refined_1796155764105.jpg",
        "poses": ["handoff"],
        "frames": 18,
        "duration_ms": 90,
        "target_height": 238,
        "foot_y": 344,
        "center_x": 156,
        "title": "Papai Noel regendo a transicao entre faixas",
    },
    {
        "id": "skip-turn",
        "file": "santa_skip.webp",
        "source": "santa_skip_a_1796155741294.jpg",
        "poses": ["skip-turn"],
        "frames": 16,
        "duration_ms": 75,
        "target_height": 238,
        "foot_y": 344,
        "center_x": 156,
        "title": "Papai Noel em giro rapido ao trocar de faixa",
    },
    {
        "id": "farewell",
        "file": "santa_farewell.webp",
        "source": "santa_farewell_a_framed_1796155769172.jpg",
        "poses": ["farewell"],
        "frames": 18,
        "duration_ms": 95,
        "target_height": 240,
        "foot_y": 344,
        "center_x": 157,
        "title": "Papai Noel acenando em despedida",
    },
    # 0.23.2 — novos clipes (keyframes em NEW_ARTIFACT_DIR, fora do Git; cópia no backup privado).
    {
        "id": "beer",
        "file": "santa_beer.webp",
        "source": "santa_beer_1796751899918.jpg",
        "source_dir": "new",
        "poses": ["beer"],
        "frames": 20,
        "duration_ms": 85,
        "target_height": 238,
        "foot_y": 344,
        "center_x": 158,
        "title": "Papai Noel brindando e bebendo cerveja",
    },
    {
        "id": "guitar",
        "file": "santa_guitar.webp",
        "source": "santa_guitar_1796751913810.jpg",
        "source_dir": "new",
        "poses": ["guitar"],
        "frames": 20,
        "duration_ms": 80,
        "target_height": 238,
        "foot_y": 344,
        "center_x": 150,
        "title": "Papai Noel tocando guitarra no ritmo",
    },
    {
        "id": "sing",
        "file": "santa_sing.webp",
        "source": "santa_sing_1796751926960.jpg",
        "source_dir": "new",
        "poses": ["sing"],
        "frames": 20,
        "duration_ms": 85,
        "target_height": 238,
        "foot_y": 344,
        "center_x": 152,
        "title": "Papai Noel cantando ao microfone",
    },
    {
        "id": "tickle",
        "file": "santa_tickle.webp",
        "source": "santa_tickle_1796751953259.jpg",
        "source_dir": "new",
        "poses": ["tickle"],
        "frames": 18,
        "duration_ms": 70,
        "target_height": 238,
        "foot_y": 344,
        "center_x": 158,
        "title": "Papai Noel gargalhando com cocegas",
    },
]


def box_blur_2d(arr: np.ndarray, radius: int) -> np.ndarray:
    """Fast separable Gaussian approximation using PIL ImageFilter."""
    if radius <= 0:
        return arr
    arr_u8 = np.clip(arr * 255.0, 0, 255).astype(np.uint8)
    im = Image.fromarray(arr_u8, mode="L").filter(ImageFilter.GaussianBlur(radius=radius))
    return np.asarray(im, dtype=np.float32) / 255.0


def box_blur_rgb(arr: np.ndarray, radius: float) -> np.ndarray:
    if radius <= 0:
        return arr
    im = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGB").filter(
        ImageFilter.GaussianBlur(radius=radius)
    )
    return np.asarray(im, dtype=np.float32)


def dilate_mask(mask: np.ndarray, pixels: int) -> np.ndarray:
    if pixels <= 0:
        return mask
    im = Image.fromarray((mask.astype(np.uint8)) * 255, mode="L").filter(
        ImageFilter.MaxFilter(size=2 * pixels + 1)
    )
    return np.asarray(im) > 127


def erode_mask(mask: np.ndarray, pixels: int) -> np.ndarray:
    if pixels <= 0:
        return mask
    im = Image.fromarray((mask.astype(np.uint8)) * 255, mode="L").filter(
        ImageFilter.MinFilter(size=2 * pixels + 1)
    )
    return np.asarray(im) > 127


def extract_stage_from_santa_webp(santa_webp: Path) -> tuple[np.ndarray, np.ndarray, list[dict]]:
    """Extract clean 384x384 RGBA stage plate (tree, sleigh, reindeer, toys)
    plus foreground prop mask and twinkle light spots from santa.webp.
    """
    im = Image.open(santa_webp)
    frames = np.stack([np.array(f.convert("RGBA")) for f in ImageSequence.Iterator(im)], axis=0)
    n_frames, h, w, _ = frames.shape
    rgb_f = frames[:, :, :, :3].astype(np.float32)
    alpha_f = frames[:, :, :, 3].astype(np.float32)

    base_rgb = np.percentile(rgb_f, 22, axis=0)
    base_alpha = np.percentile(alpha_f, 50, axis=0)

    peak_rgb = np.percentile(rgb_f, 96, axis=0)
    low_rgb = np.percentile(rgb_f, 15, axis=0)
    twinkle_amp = np.max(peak_rgb - low_rgb, axis=2)

    yy, xx = np.mgrid[0:h, 0:w]
    santa_box = (xx >= 78) & (xx <= 238) & (yy >= 96) & (yy <= 350)

    # Identify pixels in ANY frame belonging to moving Santa (red suit, skin, white beard/trim,
    # mug beer foam/amber, or lower dark boots inside Santa's horizontal envelope)
    rf, gf, bf = rgb_f[:, :, :, 0], rgb_f[:, :, :, 1], rgb_f[:, :, :, 2]
    sleigh_right = (xx >= 191) & (yy >= 204) & (yy <= 300)
    f_red = (rf - gf > 26.0) & (rf > 72.0) & santa_box & (~sleigh_right)
    f_skin = (rf > 152.0) & (gf > 98.0) & (bf < gf + 10.0) & (rf - bf > 22.0) & santa_box
    f_white = (rf > 172.0) & (gf > 162.0) & (bf > 150.0) & (np.abs(rf - gf) < 28.0) & santa_box
    f_mug = (xx >= 170) & (xx <= 238) & (yy >= 112) & (yy <= 206) & (rf > 140.0) & (gf > 100.0) & (alpha_f > 80.0)
    f_boot = (yy >= 270) & (xx >= 110) & (xx <= 205) & (rf < 82.0) & (gf < 82.0) & (bf < 82.0) & (alpha_f > 40.0)

    frame_is_santa = f_red | f_skin | f_white | f_mug | f_boot
    left_toys_zone = (xx <= 116) & (yy >= 256)
    bottom_ball_zone = (xx <= 128) & (yy >= 346)
    frame_is_santa &= ~left_toys_zone & ~bottom_ball_zone

    # First pass recovery: at any pixel where at least 6 frames showed NON-Santa stage/air,
    # recover the median clean RGB + alpha directly from santa.webp!
    clean_frame_mask = ~frame_is_santa
    clean_count = clean_frame_mask.sum(axis=0)
    stage_rgb = base_rgb.copy()
    stage_a = base_alpha.copy()

    temporal_std = np.max(np.std(rgb_f, axis=0), axis=2)
    alpha_std = np.std(alpha_f, axis=0)
    moving = ((temporal_std > 11.0) | (alpha_std > 15.0)) & santa_box & (~left_toys_zone) & (~bottom_ball_zone)

    need_recovery = (frame_is_santa.sum(axis=0) >= 4) | moving
    has_direct_truth = need_recovery & (clean_count >= 6)
    if np.any(has_direct_truth):
        safe_clean = np.maximum(clean_count, 1)[..., None]
        mean_clean_rgb = (rgb_f * clean_frame_mask[..., None]).sum(axis=0) / safe_clean
        mean_clean_a = (alpha_f * clean_frame_mask).sum(axis=0) / np.maximum(clean_count, 1)
        # Snap nearly-empty vs nearly-opaque clean pixels decisively
        mean_clean_a = np.where(mean_clean_a < 95.0, 0.0, np.where(mean_clean_a > 165.0, 255.0, mean_clean_a))
        stage_rgb = np.where(has_direct_truth[..., None], mean_clean_rgb, stage_rgb)
        stage_a = np.where(has_direct_truth, mean_clean_a, stage_a)

    # Permanent Santa occlusion mask: pixels still polluted by Santa (always covered or residual edge)
    r, g, b = stage_rgb[:, :, 0], stage_rgb[:, :, 1], stage_rgb[:, :, 2]
    still_santa = (
        ((r - g > 24.0) & (r > 72.0) & santa_box & (~sleigh_right))
        | ((r > 152.0) & (g > 98.0) & (b < g + 10.0) & (r - b > 22.0) & santa_box)
        | ((r > 170.0) & (g > 160.0) & (b > 148.0) & (np.abs(r - g) < 28.0) & santa_box)
        | ((yy >= 270) & (xx >= 110) & (xx <= 205) & (r < 80.0) & (g < 80.0) & (b < 80.0) & (stage_a > 40.0))
        | (need_recovery & (clean_count < 6))
    )
    still_santa &= ~left_toys_zone & ~bottom_ball_zone & (~sleigh_right | (clean_count < 6))
    heal_mask = dilate_mask(still_santa, 4) & santa_box & (~left_toys_zone) & (~bottom_ball_zone)

    # Tree symmetry axis under the star is x = 207
    axis_x = 207
    rng = np.random.default_rng(20261225)
    # Organic wavy row-by-row tree cone bottom hem around y ~ 282..290 and natural cone edges
    hem_wave = 4.0 * np.sin(xx * 0.28) + 3.0 * np.cos(xx * 0.61)
    tree_bottom = 285.0 + hem_wave
    tree_left_edge = 207.0 - (14.0 + 0.37 * yy)
    tree_right_edge = 207.0 + (14.0 + 0.37 * yy)
    inside_tree_cone = (
        (yy >= 94)
        & (yy <= tree_bottom)
        & (xx >= tree_left_edge)
        & (xx <= tree_right_edge)
    )

    # Build a rich 64x48 multi-bough pine texture tile directly from clean intact right-side tree
    # (y=115..198, x=214..268) and tile organically across occluded interior so needle clusters look natural
    src_bough = stage_rgb[120:196, 214:266].copy()
    sr, sg, sb = src_bough[:, :, 0], src_bough[:, :, 1], src_bough[:, :, 2]
    bough_mask = (sg >= sr - 10.0) & (stage_a[120:196, 214:266] > 235.0)
    # Replace non-pine highlights in tile with median green pine
    med_pine = np.median(src_bough[bough_mask], axis=0) if np.any(bough_mask) else np.array([45.0, 58.0, 22.0])
    clean_tile = np.where(bough_mask[..., None], src_bough, med_pine[None, None, :])
    th_t, tw_t, _ = clean_tile.shape
    # Tile cleanly by folding back-and-forth (mirror-repeat) so there are zero hard tile seams!
    tile_y = np.abs(((yy * 1 + rng.integers(-1, 2, size=(h, 1))) % (2 * th_t - 2)) - (th_t - 1))
    tile_x = np.abs((xx % (2 * tw_t - 2)) - (tw_t - 1))
    tiled_pine = clean_tile[tile_y.astype(np.int32), tile_x.astype(np.int32)]
    # Darken smoothly toward inner depth behind Santa + bottom hem gradient
    depth_shade = 0.78 + 0.14 * np.sin((yy - 90.0) * 0.12)
    tiled_pine = np.clip(tiled_pine * depth_shade[..., None], 0.0, 255.0)

    # Mirrored right tree half (clean above sleigh y < 204 and away from still_santa)
    src_x = np.clip((2 * axis_x - xx).astype(np.int32), 0, w - 1)
    row_shift = rng.integers(-2, 3, size=(h, 1))
    jx = np.clip(src_x + row_shift, 0, w - 1)
    mirror_rgb = stage_rgb[yy, jx]
    mirror_a = stage_a[yy, jx]
    mr, mg, mb = mirror_rgb[:, :, 0], mirror_rgb[:, :, 1], mirror_rgb[:, :, 2]
    good_mirror = (
        (mirror_a > 215.0)
        & (~heal_mask[yy, jx])
        & (yy < 204)
        & ((mg >= mr - 16.0) | (mr < 145.0))
    )

    fill_rgb = stage_rgb.copy()
    fill_a = stage_a.copy()

    # Inside tree cone & in heal_mask: use clean mirrored right tree where good, else rich tiled boughs!
    cone_heal = heal_mask & inside_tree_cone
    use_mirror = cone_heal & good_mirror
    use_tile = cone_heal & (~good_mirror)
    fill_rgb = np.where(use_mirror[..., None], mirror_rgb * 0.92, fill_rgb)
    fill_rgb = np.where(use_tile[..., None], tiled_pine, fill_rgb)
    fill_a = np.where(cone_heal, 255.0, fill_a)

    # Outside tree cone & in heal_mask (below skirt y>tree_bottom or left air): keep transparent unless sleigh runner
    air_heal = heal_mask & (~inside_tree_cone) & (~sleigh_right)
    fill_a = np.where(air_heal, 0.0, fill_a)
    fill_rgb = np.where(air_heal[..., None], 0.0, fill_rgb)

    # Feather transition smoothly around the heal boundary (Gaussian 3px)
    blend_w = box_blur_2d(heal_mask.astype(np.float32), 3)
    stage_rgb = stage_rgb * (1.0 - blend_w[..., None]) + fill_rgb * blend_w[..., None]
    stage_a = stage_a * (1.0 - blend_w) + fill_a * blend_w

    alpha_clean = np.clip(stage_a, 0.0, 255.0)
    rgb_clean = np.where(alpha_clean[..., None] > 1.0, np.clip(stage_rgb, 0.0, 255.0), 0.0)
    stage_rgba = np.dstack([rgb_clean, alpha_clean]).astype(np.uint8)

    fg_prop_mask = (
        ((xx <= 108) & (yy >= 312) & (stage_a > 120.0))
        | ((xx <= 120) & (yy >= 346) & (stage_a > 120.0))
    )

    valid_twinkle = (
        (twinkle_amp > 65.0)
        & (yy < 292)
        & (stage_a > 180.0)
        & (~heal_mask)
        & ((xx > 205) | (yy < 94))
    )
    ty, tx = np.where(valid_twinkle)
    selected: list[dict] = []
    if len(ty) > 0:
        order = np.argsort(-twinkle_amp[ty, tx])
        for idx in order:
            y0, x0 = int(ty[idx]), int(tx[idx])
            if any((y0 - p["y"]) ** 2 + (x0 - p["x"]) ** 2 < 100 for p in selected):
                continue
            col = peak_rgb[y0, x0]
            selected.append(
                {
                    "x": x0,
                    "y": y0,
                    "color": [float(col[0]), float(col[1]), float(col[2])],
                    "phase": float((x0 * 0.17 + y0 * 0.23) % (2.0 * math.pi)),
                }
            )
            if len(selected) >= 28:
                break

    return stage_rgba, fg_prop_mask, selected


def chroma_key_santa(img_path: Path) -> np.ndarray:
    """Load a 1024x1024 #00FF00 chroma-keyed Santa JPG and return crisp RGBA."""
    rgb = np.asarray(Image.open(img_path).convert("RGB"), dtype=np.float32)
    h, w, _ = rgb.shape

    # Sample green backdrop from 4 corners
    border = np.concatenate(
        [
            rgb[:16, :16].reshape(-1, 3),
            rgb[:16, -16:].reshape(-1, 3),
            rgb[-16:, :16].reshape(-1, 3),
            rgb[-16:, -16:].reshape(-1, 3),
        ],
        axis=0,
    )
    bg_rgb = np.median(border, axis=0)

    r, g, b = rgb[:, :, 0], rgb[:, :, 1], rgb[:, :, 2]
    max_rb = np.maximum(r, b)
    g_ex = g - max_rb

    # Santa has NO green wardrobe items (only red/white/skin/gold/black), so
    # aggressive chroma keying with neutral-white & dark-leather protection stays hole-free.
    is_neutral_white = (max_rb > 135.0) & (np.minimum(r, b) > 105.0) & (g_ex < 34.0)
    definite_bg = (g_ex > 46.0) & (g > 110.0) & (~is_neutral_white)

    # Dilate potential edge zone outward from background into 5px fringe
    edge_band = dilate_mask(definite_bg, 5) & (~definite_bg)

    # Soft linear alpha in edge transition band
    alpha = np.where(definite_bg, 0.0, 1.0).astype(np.float32)
    # Feather based on green dominance inside edge band only (interior stays 100% opaque!)
    lo, hi = 12.0, 48.0
    band_alpha = np.clip((hi - g_ex) / (hi - lo), 0.0, 1.0)
    # White fur edge pixels tolerate slightly higher green bounce before losing opacity
    white_factor = np.clip((np.minimum(r, b) - 90.0) / 80.0, 0.0, 1.0)
    band_alpha = np.clip(band_alpha + 0.25 * white_factor, 0.0, 1.0)
    alpha = np.where(edge_band, band_alpha, alpha)

    # Light single-pixel alpha smooth on outer fringe to kill JPG 8x8 ringing
    alpha_blur = box_blur_2d(alpha, 1)
    fringe = dilate_mask(definite_bg, 3)
    alpha = np.where(fringe, alpha_blur, alpha)
    alpha = np.clip(alpha, 0.0, 1.0)

    # Clean green despill across fringe + slight studio bounce on white beard
    spill_target = 0.54 * r + 0.46 * b + 1.5
    excess = np.maximum(0.0, g - spill_target)
    # Stronger despill in outer fringe/white fur, mild in deep shadows
    despill_strength = np.where(edge_band | (g_ex > 6.0), 0.92, 0.45)
    g_clean = g - excess * despill_strength
    rgb_clean = np.dstack([r, np.clip(g_clean, 0.0, 255.0), b])

    # Unmix residual background color on partially transparent fringe pixels
    a_safe = np.maximum(alpha, 0.08)[..., None]
    unmixed = (rgb_clean - (1.0 - alpha[..., None]) * bg_rgb[None, None, :]) / a_safe
    use_unmix = (alpha > 0.03) & (alpha < 0.85)
    rgb_clean = np.where(use_unmix[..., None], np.clip(unmixed, 0.0, 255.0), rgb_clean)
    rgb_clean = np.where(alpha[..., None] > 0.015, rgb_clean, 0.0)

    return np.dstack([rgb_clean, alpha * 255.0]).astype(np.uint8)


def place_santa_on_canvas(santa_rgba: np.ndarray, spec: dict) -> tuple[np.ndarray, dict]:
    """Crop, scale, and register high-res Santa sprite onto a 384x384 RGBA layer."""
    alpha = santa_rgba[:, :, 3]
    ys, xs = np.where(alpha > 20)
    y0, y1 = int(ys.min()), int(ys.max()) + 1
    x0, x1 = int(xs.min()), int(xs.max()) + 1

    crop = Image.fromarray(santa_rgba[y0:y1, x0:x1], mode="RGBA")
    cw, ch = crop.size
    target_h = int(spec["target_height"])
    scale = target_h / float(ch)
    target_w = max(1, int(round(cw * scale)))

    resized = crop.resize((target_w, target_h), Image.Resampling.LANCZOS)

    # Center horizontally around body torso weighted centroid (rather than extreme outstretched hand)
    arr = np.asarray(resized, dtype=np.float32)
    # Find feet horizontal median in bottom 15% to ground naturally under body center
    foot_rows = int(max(4, target_h * 0.14))
    fa = arr[-foot_rows:, :, 3] > 30.0
    if np.any(fa):
        _, fx = np.where(fa)
        feet_cx = float(fx.mean())
    else:
        feet_cx = target_w * 0.5

    paste_x = int(round(spec["center_x"] - feet_cx))
    paste_y = int(round(spec["foot_y"] - target_h))

    # Clamp safely within canvas margins
    paste_x = max(8, min(OUT_SIDE - target_w - 8, paste_x))
    paste_y = max(4, min(OUT_SIDE - target_h - 4, paste_y))

    canvas = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    canvas.paste(resized, (paste_x, paste_y), resized)

    meta = {
        "x0": paste_x,
        "y0": paste_y,
        "x1": paste_x + target_w,
        "y1": paste_y + target_h,
        "w": target_w,
        "h": target_h,
        "cx": paste_x + feet_cx,
        "foot_y": paste_y + target_h,
    }
    return np.asarray(canvas, dtype=np.float32), meta


def warp_rgba_bilinear(src: np.ndarray, dx: np.ndarray, dy: np.ndarray) -> np.ndarray:
    """Inverse-map RGBA float32 array with displacement field (dx, dy) in pure NumPy."""
    h, w, _ = src.shape
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    sx = np.clip(xx - dx, 0.0, w - 1.001)
    sy = np.clip(yy - dy, 0.0, h - 1.001)

    x0 = np.floor(sx).astype(np.int32)
    y0 = np.floor(sy).astype(np.int32)
    x1 = np.minimum(x0 + 1, w - 1)
    y1 = np.minimum(y0 + 1, h - 1)

    fx = (sx - x0)[..., None]
    fy = (sy - y0)[..., None]

    # Premultiply alpha before interpolation to prevent dark/color bleeding on edges
    src_pm = src.copy()
    src_pm[:, :, :3] *= src[:, :, 3:4] / 255.0

    p00 = src_pm[y0, x0]
    p10 = src_pm[y0, x1]
    p01 = src_pm[y1, x0]
    p11 = src_pm[y1, x1]

    out_pm = (
        p00 * (1.0 - fx) * (1.0 - fy)
        + p10 * fx * (1.0 - fy)
        + p01 * (1.0 - fx) * fy
        + p11 * fx * fy
    )
    out = np.zeros_like(out_pm)
    a = out_pm[:, :, 3:4]
    valid = a > 1.0
    out[:, :, :3] = np.where(valid, np.clip(out_pm[:, :, :3] * 255.0 / np.maximum(a, 1.0), 0.0, 255.0), 0.0)
    out[:, :, 3:4] = np.clip(a, 0.0, 255.0)
    return out


def soft_blob(xx: np.ndarray, yy: np.ndarray, cx: float, cy: float, rx: float, ry: float) -> np.ndarray:
    d2 = ((xx - cx) / max(rx, 1.0)) ** 2 + ((yy - cy) / max(ry, 1.0)) ** 2
    return np.exp(-0.5 * np.minimum(d2, 24.0)).astype(np.float32)


def rotate_around(
    xx: np.ndarray, yy: np.ndarray, px: float, py: float, deg: float, weight: np.ndarray
) -> tuple[np.ndarray, np.ndarray]:
    rad = math.radians(deg)
    rx = xx - px
    ry = yy - py
    cos_a = math.cos(rad)
    sin_a = math.sin(rad)
    dx = (rx * (cos_a - 1.0) - ry * sin_a) * weight
    dy = (rx * sin_a + ry * (cos_a - 1.0)) * weight
    return dx, dy


def draw_sparkle(overlay: ImageDraw.ImageDraw, x: float, y: float, size: float, color: tuple[int, int, int, int]) -> None:
    if size <= 0.6 or color[3] <= 4:
        return
    r = size
    pts = [
        (x, y - r),
        (x + r * 0.24, y - r * 0.24),
        (x + r, y),
        (x + r * 0.24, y + r * 0.24),
        (x, y + r),
        (x - r * 0.24, y + r * 0.24),
        (x - r, y),
        (x - r * 0.24, y - r * 0.24),
    ]
    overlay.polygon(pts, fill=color)


def deform_idle(xx, yy, m, t):
    th = 2.0 * math.pi * t
    w_torso = soft_blob(xx, yy, m["x0"] + m["w"] * 0.5, m["y0"] + m["h"] * 0.50, m["w"] * 0.42, m["h"] * 0.28)
    w_head = soft_blob(xx, yy, m["x0"] + m["w"] * 0.5, m["y0"] + m["h"] * 0.22, m["w"] * 0.32, m["h"] * 0.16)
    w_pom = soft_blob(xx, yy, m["x0"] + m["w"] * 0.72, m["y0"] + m["h"] * 0.23, m["w"] * 0.18, m["h"] * 0.14)
    w_mug = soft_blob(xx, yy, m["x0"] + m["w"] * 0.63, m["y0"] + m["h"] * 0.43, m["w"] * 0.20, m["h"] * 0.15)
    # Breathe + cozy sip nod + cocoa steam
    dx = np.zeros_like(xx)
    dy = -2.2 * math.sin(th) * w_torso - 2.6 * math.sin(th - 0.5) * w_head
    dx += 1.6 * math.sin(th + 0.8) * w_pom
    dy += 1.5 * math.cos(th + 0.8) * w_pom
    rdx, rdy = rotate_around(xx, yy, m["x0"] + m["w"] * 0.58, m["y0"] + m["h"] * 0.47, 5.0 * math.sin(th), w_mug)
    dx += rdx
    dy += rdy

    overlay = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    # 3 gentle curling steam puffs rising seamlessly above cocoa mug
    mug_x = m["x0"] + m["w"] * 0.71
    mug_y = m["y0"] + m["h"] * 0.37
    for k in range(3):
        p = (t + k / 3.0) % 1.0
        sy = mug_y - 3.0 - p * 26.0
        sx = mug_x + math.sin(2.0 * math.pi * (p + k * 0.25)) * 4.5
        a = int(115 * math.sin(math.pi * p))
        rad = 3.2 + p * 5.0
        od.ellipse((sx - rad, sy - rad * 0.8, sx + rad, sy + rad * 0.8), fill=(255, 250, 240, a))
    overlay = overlay.filter(ImageFilter.GaussianBlur(radius=2.2))
    return dx, dy, overlay


def deform_sway(xx, yy, m, t):
    th = 2.0 * math.pi * t
    w_body = np.clip((m["foot_y"] - yy) / max(m["h"] * 0.85, 1.0), 0.0, 1.0)
    dx, dy = rotate_around(xx, yy, m["cx"], m["foot_y"] - 8.0, 3.6 * math.sin(th), w_body)
    dy += -3.0 * (0.5 - 0.5 * math.cos(2.0 * th)) * w_body
    # Snap fingers right & left hands + heel tap
    w_lhand = soft_blob(xx, yy, m["x0"] + m["w"] * 0.14, m["y0"] + m["h"] * 0.45, m["w"] * 0.16, m["h"] * 0.16)
    w_rhand = soft_blob(xx, yy, m["x0"] + m["w"] * 0.85, m["y0"] + m["h"] * 0.39, m["w"] * 0.16, m["h"] * 0.16)
    w_heel = soft_blob(xx, yy, m["x0"] + m["w"] * 0.27, m["foot_y"] - 10.0, m["w"] * 0.16, m["h"] * 0.10)
    dy += -4.5 * math.sin(2.0 * th) * w_lhand + 4.5 * math.sin(2.0 * th) * w_rhand
    dy += -3.2 * max(0.0, math.sin(2.0 * th)) * w_heel

    overlay = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    snap_pulse = max(0.0, math.sin(2.0 * th - 0.3))
    if snap_pulse > 0.25:
        draw_sparkle(
            od,
            m["x0"] + m["w"] * 0.88,
            m["y0"] + m["h"] * 0.31,
            5.5 * snap_pulse,
            (255, 226, 130, int(190 * snap_pulse)),
        )
    return dx, dy, overlay


def deform_dance_b(xx, yy, m, t):
    th = 2.0 * math.pi * t
    w_body = np.clip((m["foot_y"] - yy) / max(m["h"] * 0.82, 1.0), 0.0, 1.0)
    dx, dy = rotate_around(xx, yy, m["cx"], m["foot_y"] - 6.0, 4.8 * math.sin(th), w_body)
    # Bouncy jig hop
    hop = abs(math.sin(2.0 * th))
    dy += -6.0 * hop * np.clip((m["foot_y"] - yy) / max(m["h"], 1.0), 0.15, 1.0)
    # Knee pump
    w_knee = soft_blob(xx, yy, m["x0"] + m["w"] * 0.26, m["y0"] + m["h"] * 0.76, m["w"] * 0.22, m["h"] * 0.16)
    dy += -6.5 * math.sin(2.0 * th) * w_knee
    # Rhythm clap pulse (hands come together twice per loop)
    w_hands = soft_blob(xx, yy, m["x0"] + m["w"] * 0.22, m["y0"] + m["h"] * 0.33, m["w"] * 0.20, m["h"] * 0.16)
    clap = 0.5 + 0.5 * math.cos(2.0 * th)
    dx += (4.0 * (1.0 - clap) - 1.5) * w_hands
    dy += -3.5 * math.sin(2.0 * th) * w_hands

    overlay = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    beat_hit = max(0.0, math.cos(2.0 * th)) ** 2
    if beat_hit > 0.25:
        hx = m["x0"] + m["w"] * 0.17
        hy = m["y0"] + m["h"] * 0.28
        draw_sparkle(od, hx - 10, hy - 8, 6.0 * beat_hit, (255, 240, 165, int(215 * beat_hit)))
        draw_sparkle(od, hx + 12, hy - 14, 4.2 * beat_hit, (255, 195, 120, int(185 * beat_hit)))
    return dx, dy, overlay


def deform_accent(xx, yy, m, t):
    th = 2.0 * math.pi * t
    w_body = np.clip((m["foot_y"] - yy) / max(m["h"] * 0.90, 1.0), 0.0, 1.0)
    dx, dy = rotate_around(xx, yy, m["cx"], m["foot_y"] - 8.0, 3.8 * math.sin(th), w_body)
    # Brisk double bell ring around shoulder/elbow
    w_bell = soft_blob(xx, yy, m["x0"] + m["w"] * 0.20, m["y0"] + m["h"] * 0.42, m["w"] * 0.22, m["h"] * 0.20)
    bdx, bdy = rotate_around(
        xx, yy, m["x0"] + m["w"] * 0.31, m["y0"] + m["h"] * 0.44, 14.0 * math.sin(2.0 * th), w_bell
    )
    dx += bdx
    dy += bdy

    overlay = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    ring = abs(math.sin(2.0 * th))
    if ring > 0.3:
        bx = m["x0"] + m["w"] * 0.12
        by = m["y0"] + m["h"] * 0.36
        draw_sparkle(od, bx - 10, by - 4, 6.8 * ring, (255, 232, 118, int(225 * ring)))
        draw_sparkle(od, bx + 11, by - 12, 4.5 * ring, (255, 248, 200, int(200 * ring)))
    return dx, dy, overlay


def deform_handoff(xx, yy, m, t):
    th = 2.0 * math.pi * t
    w_body = np.clip((m["foot_y"] - yy) / max(m["h"] * 0.90, 1.0), 0.0, 1.0)
    dx, dy = rotate_around(xx, yy, m["cx"], m["foot_y"] - 10.0, 2.4 * math.sin(th), w_body)
    # Warm maestro welcoming open-hand sweep
    w_larm = soft_blob(xx, yy, m["x0"] + m["w"] * 0.26, m["y0"] + m["h"] * 0.46, m["w"] * 0.18, m["h"] * 0.16)
    w_rarm = soft_blob(xx, yy, m["x0"] + m["w"] * 0.72, m["y0"] + m["h"] * 0.46, m["w"] * 0.18, m["h"] * 0.16)
    sweep = math.sin(th)
    dx += (-5.5 * sweep) * w_larm + (5.5 * sweep) * w_rarm
    dy += (-4.0 * math.cos(th)) * (w_larm + w_rarm)

    overlay = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    for k in range(3):
        p = (t + k / 3.0) % 1.0
        mx = m["x0"] + m["w"] * (0.38 + 0.24 * p)
        my = m["y0"] + m["h"] * 0.44 - math.sin(math.pi * p) * 14.0
        a = int(190 * math.sin(math.pi * p))
        draw_sparkle(od, mx, my, 3.8 + 1.5 * math.sin(math.pi * p), (255, 224, 130, a))
    return dx, dy, overlay


def deform_skip(xx, yy, m, t):
    th = 2.0 * math.pi * t
    w_body = np.clip((m["foot_y"] - yy) / max(m["h"] * 0.85, 1.0), 0.0, 1.0)
    # Snappy lateral twist & hop recoil
    dx, dy = rotate_around(xx, yy, m["cx"], m["foot_y"] - 8.0, 6.2 * math.sin(th), w_body)
    dx += 7.0 * math.sin(th) * w_body
    dy += -4.5 * abs(math.sin(th)) * w_body
    # Whip follow-through on trailing pom-pom
    w_pom = soft_blob(xx, yy, m["x0"] + m["w"] * 0.82, m["y0"] + m["h"] * 0.30, m["w"] * 0.18, m["h"] * 0.16)
    dx += 4.5 * math.sin(th - 0.7) * w_pom
    dy += 3.5 * math.cos(th - 0.7) * w_pom

    overlay = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    vel = abs(math.cos(th))
    if vel > 0.35:
        draw_sparkle(
            od,
            m["x0"] + m["w"] * 0.86,
            m["y0"] + m["h"] * 0.26,
            4.8 * vel,
            (255, 236, 175, int(175 * vel)),
        )
    return dx, dy, overlay


def deform_farewell(xx, yy, m, t):
    th = 2.0 * math.pi * t
    w_body = np.clip((m["foot_y"] - yy) / max(m["h"] * 0.90, 1.0), 0.0, 1.0)
    dx, dy = rotate_around(xx, yy, m["cx"], m["foot_y"] - 8.0, 2.6 * math.sin(th), w_body)
    # Smooth waving forearm + hand on upper-left quadrant
    w_wave = soft_blob(xx, yy, m["x0"] + m["w"] * 0.17, m["y0"] + m["h"] * 0.29, m["w"] * 0.22, m["h"] * 0.22)
    wdx, wdy = rotate_around(
        xx, yy, m["x0"] + m["w"] * 0.31, m["y0"] + m["h"] * 0.42, 13.5 * math.sin(2.0 * th), w_wave
    )
    dx += wdx
    dy += wdy
    # Gentle smile head tilt
    w_head = soft_blob(xx, yy, m["x0"] + m["w"] * 0.56, m["y0"] + m["h"] * 0.22, m["w"] * 0.28, m["h"] * 0.18)
    hdx, hdy = rotate_around(xx, yy, m["x0"] + m["w"] * 0.55, m["y0"] + m["h"] * 0.34, 4.0 * math.sin(th), w_head)
    dx += hdx
    dy += hdy

    overlay = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    wave_glow = 0.5 + 0.5 * math.sin(2.0 * th)
    draw_sparkle(
        od,
        m["x0"] + m["w"] * 0.10,
        m["y0"] + m["h"] * 0.16,
        3.5 + 2.5 * wave_glow,
        (255, 234, 165, int(100 + 110 * wave_glow)),
    )
    return dx, dy, overlay


def draw_note(od: ImageDraw.ImageDraw, x: float, y: float, size: float, color: tuple[int, int, int, int], double: bool = False) -> None:
    """Small eighth note (or beamed pair) for the music overlays."""
    if size <= 1.0 or color[3] <= 4:
        return
    hw, hh = size * 0.42, size * 0.30
    stem = max(1, int(round(size * 0.14)))
    heads = [(x, y), (x + size * 0.95, y - size * 0.22)] if double else [(x, y)]
    for hx, hy in heads:
        od.ellipse((hx - hw, hy - hh, hx + hw, hy + hh), fill=color)
        od.line((hx + hw - stem * 0.5, hy, hx + hw - stem * 0.5, hy - size * 1.45), fill=color, width=stem)
    tx, ty = heads[0][0] + hw - stem * 0.5, heads[0][1] - size * 1.45
    if double:
        ex, ey = heads[1][0] + hw - stem * 0.5, heads[1][1] - size * 1.45
        od.polygon([(tx, ty), (ex, ey), (ex, ey + size * 0.28), (tx, ty + size * 0.28)], fill=color)
    else:
        od.polygon([(tx, ty), (tx + size * 0.55, ty + size * 0.42), (tx + size * 0.42, ty + size * 0.62), (tx, ty + size * 0.34)], fill=color)


def body_weight(yy, m, reach: float = 0.88):
    return np.clip((m["foot_y"] - yy) / max(m["h"] * reach, 1.0), 0.0, 1.0)


def deform_beer(xx, yy, m, t):
    """Toast with the raised mug, then a sip: forearm and mug turn around the elbow."""
    th = 2.0 * math.pi * t
    X = lambda f: m["x0"] + m["w"] * f
    Y = lambda f: m["y0"] + m["h"] * f
    dx, dy = rotate_around(xx, yy, m["cx"], m["foot_y"] - 8.0, 2.4 * math.sin(th), body_weight(yy, m))
    # Toast (up and out) in the first half, sip towards the beard in the second.
    toast = -7.5 * max(0.0, math.sin(th)) + 8.5 * max(0.0, -math.sin(th))
    w_arm = soft_blob(xx, yy, X(0.16), Y(0.16), m["w"] * 0.17, m["h"] * 0.17)
    adx, ady = rotate_around(xx, yy, X(0.14), Y(0.33), toast, w_arm)
    dx += adx
    dy += ady
    # Belly laugh jiggle and a happy nod.
    w_belly = soft_blob(xx, yy, X(0.57), Y(0.58), m["w"] * 0.26, m["h"] * 0.14)
    dy += 1.8 * math.sin(4.0 * th) * w_belly
    dx += 1.2 * math.sin(4.0 * th + 0.6) * w_belly
    w_head = soft_blob(xx, yy, X(0.60), Y(0.22), m["w"] * 0.22, m["h"] * 0.15)
    hdx, hdy = rotate_around(xx, yy, X(0.58), Y(0.34), 3.2 * math.sin(th + 0.4), w_head)
    dx += hdx
    dy += hdy

    overlay = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    # Foam bubbles rising from the mug, a seamless loop.
    mx, my = X(0.17), Y(0.03) - 2.0 * max(0.0, math.sin(th))
    for k in range(5):
        p = (t * 2.0 + k / 5.0) % 1.0
        bx = mx + math.sin(2.0 * math.pi * (p + k * 0.37)) * 4.0 + (k - 2) * 2.2
        by = my - p * 22.0
        r = 1.4 + 1.6 * p
        a = int(200 * math.sin(math.pi * p))
        od.ellipse((bx - r, by - r, bx + r, by + r), outline=(255, 251, 236, a), fill=(255, 246, 214, a // 3))
    clink = max(0.0, math.sin(th)) ** 6
    if clink > 0.2:
        draw_sparkle(od, X(0.08), Y(0.02), 6.0 * clink, (255, 232, 140, int(220 * clink)))
    return dx, dy, overlay


def deform_guitar(xx, yy, m, t):
    """Four strums per loop, head bob, boot tap and the neck swinging ±3°."""
    th = 2.0 * math.pi * t
    X = lambda f: m["x0"] + m["w"] * f
    Y = lambda f: m["y0"] + m["h"] * f
    beat = math.sin(4.0 * th)
    bounce = abs(math.sin(4.0 * th))
    wb = body_weight(yy, m, 0.86)
    dx, dy = rotate_around(xx, yy, m["cx"], m["foot_y"] - 6.0, 2.2 * math.sin(2.0 * th), wb)
    dy += -2.6 * bounce * wb
    w_neck = soft_blob(xx, yy, X(0.66), Y(0.40), m["w"] * 0.30, m["h"] * 0.13)
    ndx, ndy = rotate_around(xx, yy, X(0.30), Y(0.55), 3.0 * math.sin(2.0 * th), w_neck)
    dx += ndx
    dy += ndy
    w_strum = soft_blob(xx, yy, X(0.15), Y(0.50), m["w"] * 0.11, m["h"] * 0.08)
    dy += 5.0 * beat * w_strum
    dx += 1.5 * math.cos(4.0 * th) * w_strum
    w_head = soft_blob(xx, yy, X(0.48), Y(0.15), m["w"] * 0.20, m["h"] * 0.14)
    hdx, hdy = rotate_around(xx, yy, X(0.48), Y(0.29), 4.0 * math.sin(2.0 * th), w_head)
    dx += hdx
    dy += hdy + 2.2 * bounce * w_head
    w_boot = soft_blob(xx, yy, X(0.20), Y(0.88), m["w"] * 0.14, m["h"] * 0.09)
    dy += -4.0 * max(0.0, beat) * w_boot

    overlay = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    colors = [(255, 226, 120), (255, 255, 255), (255, 170, 160)]
    for k in range(3):
        p = (t + k / 3.0) % 1.0
        nx = X(0.42) + p * m["w"] * 0.45 + math.sin(2.0 * math.pi * (p + k * 0.3)) * 4.0
        ny = Y(0.46) - p * m["h"] * 0.42
        a = int(230 * math.sin(math.pi * p))
        draw_note(od, nx, ny, 6.5 + 2.0 * math.sin(math.pi * p), colors[k] + (a,), double=(k == 1))
    return dx, dy, overlay


def deform_sing(xx, yy, m, t):
    """Open arm rising and falling at the shoulder, mic swaying, head tilting, notes from the mouth."""
    th = 2.0 * math.pi * t
    X = lambda f: m["x0"] + m["w"] * f
    Y = lambda f: m["y0"] + m["h"] * f
    dx, dy = rotate_around(xx, yy, m["cx"], m["foot_y"] - 8.0, 2.0 * math.sin(th), body_weight(yy, m))
    w_arm = soft_blob(xx, yy, X(0.84), Y(0.31), m["w"] * 0.18, m["h"] * 0.12)
    adx, ady = rotate_around(xx, yy, X(0.64), Y(0.34), -7.0 * math.sin(th), w_arm)
    dx += adx
    dy += ady
    w_mic = soft_blob(xx, yy, X(0.16), Y(0.24), m["w"] * 0.13, m["h"] * 0.13)
    mdx, mdy = rotate_around(xx, yy, X(0.10), Y(0.40), 3.5 * math.sin(2.0 * th), w_mic)
    dx += mdx
    dy += mdy
    w_head = soft_blob(xx, yy, X(0.41), Y(0.15), m["w"] * 0.20, m["h"] * 0.14)
    hdx, hdy = rotate_around(xx, yy, X(0.42), Y(0.30), 4.5 * math.sin(th + 0.5), w_head)
    dx += hdx
    dy += hdy

    overlay = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    for k in range(3):
        p = (t + k / 3.0) % 1.0
        nx = X(0.46) + p * m["w"] * 0.40
        ny = Y(0.18) - p * m["h"] * 0.20 + math.sin(2.0 * math.pi * (p * 1.5 + k * 0.2)) * 5.0
        a = int(225 * math.sin(math.pi * p))
        draw_note(od, nx, ny, 6.0 + 2.5 * math.sin(math.pi * p), (255, 236, 170, a), double=(k == 2))
    return dx, dy, overlay


def deform_tickle(xx, yy, m, t):
    """Belly laugh: three fast side-to-side shakes per loop, belly bounce, head shake."""
    th = 2.0 * math.pi * t
    X = lambda f: m["x0"] + m["w"] * f
    Y = lambda f: m["y0"] + m["h"] * f
    shake = math.sin(3.0 * th)
    wb = body_weight(yy, m, 0.90)
    dx, dy = rotate_around(xx, yy, m["cx"], m["foot_y"] - 6.0, 3.0 * shake, wb)
    dx += 2.5 * shake * wb * wb
    dy += -2.0 * abs(math.sin(6.0 * th)) * wb
    w_belly = soft_blob(xx, yy, X(0.45), Y(0.55), m["w"] * 0.30, m["h"] * 0.14)
    dy += 2.6 * math.sin(6.0 * th) * w_belly
    w_head = soft_blob(xx, yy, X(0.55), Y(0.17), m["w"] * 0.24, m["h"] * 0.15)
    hdx, hdy = rotate_around(xx, yy, X(0.55), Y(0.31), 5.0 * math.sin(6.0 * th + 0.4), w_head)
    dx += hdx
    dy += hdy
    w_knee = soft_blob(xx, yy, X(0.20), Y(0.82), m["w"] * 0.15, m["h"] * 0.10)
    dy += -3.0 * max(0.0, math.sin(3.0 * th)) * w_knee

    overlay = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    # Laugh strokes popping beside the face, alternating sides, plus sparkles.
    hx, hy = X(0.55), Y(0.17)
    for k, side in enumerate((-1.0, 1.0, -1.0, 1.0)):
        p = (t * 3.0 + k * 0.25) % 1.0
        a = int(220 * math.sin(math.pi * p))
        if a <= 8:
            continue
        r = m["w"] * (0.30 + 0.12 * p)
        cx = hx + side * r
        cy = hy - 6.0 - k * 3.0
        od.arc((cx - 6, cy - 6, cx + 6, cy + 6), 200 if side < 0 else -20, 340 if side < 0 else 120, fill=(255, 244, 214, a), width=2)
        od.line((cx + side * 4, cy - 9, cx + side * 9, cy - 13), fill=(255, 244, 214, a), width=2)
    for k in range(2):
        p = (t * 2.0 + k * 0.5) % 1.0
        draw_sparkle(od, hx + (k * 2 - 1) * m["w"] * 0.36, hy - 18 - p * 10, 4.5 * math.sin(math.pi * p), (255, 228, 150, int(210 * math.sin(math.pi * p))))
    return dx, dy, overlay


DEFORMERS: dict[str, Callable] = {
    "idle": deform_idle,
    "sway": deform_sway,
    "dance-b": deform_dance_b,
    "accent": deform_accent,
    "handoff": deform_handoff,
    "skip-turn": deform_skip,
    "farewell": deform_farewell,
    "beer": deform_beer,
    "guitar": deform_guitar,
    "sing": deform_sing,
    "tickle": deform_tickle,
}


def render_twinkle_stage(stage_rgba: np.ndarray, lights: list[dict], t: float) -> Image.Image:
    """Return stage RGBA with softly pulsing Christmas tree & star twinkle lights."""
    if not lights:
        return Image.fromarray(stage_rgba, mode="RGBA")
    glow = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    gd = ImageDraw.Draw(glow)
    for spot in lights:
        pulse = 0.5 + 0.5 * math.sin(2.0 * math.pi * t * 2.0 + spot["phase"])
        a = int(35 + 140 * (pulse ** 1.6))
        c = spot["color"]
        r = 1.6 + 2.2 * pulse
        x, y = spot["x"], spot["y"]
        gd.ellipse((x - r, y - r, x + r, y + r), fill=(int(c[0]), int(c[1]), int(c[2]), a))
    glow = glow.filter(ImageFilter.GaussianBlur(radius=1.2))
    out = Image.fromarray(stage_rgba, mode="RGBA")
    out.alpha_composite(glow)
    return out


def composite_ground_shadow(base_img: Image.Image, m: dict, dx_shift: float = 0.0) -> None:
    """Paint a subtle grounded contact shadow under Santa's boots."""
    sh = Image.new("RGBA", (OUT_SIDE, OUT_SIDE), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sh)
    cx = m["cx"] + dx_shift
    cy = m["foot_y"] - 2.0
    rx = max(32.0, m["w"] * 0.24)
    ry = 7.0
    sd.ellipse((cx - rx, cy - ry, cx + rx, cy + ry), fill=(12, 8, 6, 72))
    sh = sh.filter(ImageFilter.GaussianBlur(radius=3.8))
    base_img.alpha_composite(sh)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        while chunk := fh.read(65536):
            h.update(chunk)
    return h.hexdigest()


def build_qa_sheet(
    stage_rgba: np.ndarray,
    clips_samples: list[tuple[str, list[Image.Image]]],
    qa_out: Path,
) -> None:
    """Create a dark-navy + checkerboard contact sheet for human visual QA."""
    cell = 192
    cols = 5  # stage + 4 keyframes
    rows = len(clips_samples) + 1
    pad = 8
    header = 26
    sheet_w = pad + cols * (cell + pad)
    sheet_h = pad + rows * (cell + header + pad)

    sheet = Image.new("RGBA", (sheet_w, sheet_h), (12, 22, 42, 255))
    draw = ImageDraw.Draw(sheet)

    # Row 0: clean extracted stage on dark navy AND checkerboard
    stage_im = Image.fromarray(stage_rgba, mode="RGBA").resize((cell, cell), Image.Resampling.LANCZOS)
    chk = Image.new("RGBA", (cell, cell), (32, 38, 52, 255))
    cd = ImageDraw.Draw(chk)
    for gy in range(0, cell, 16):
        for gx in range(0, cell, 16):
            if ((gx // 16) + (gy // 16)) % 2 == 0:
                cd.rectangle((gx, gy, gx + 15, gy + 15), fill=(52, 60, 78, 255))

    y0 = pad
    draw.text((pad, y0 + 4), "Stage Plate (Clean Navy vs Checker)", fill=(235, 240, 250, 255))
    navy_tile = Image.new("RGBA", (cell, cell), (11, 22, 44, 255))
    navy_tile.alpha_composite(stage_im)
    sheet.alpha_composite(navy_tile, (pad, y0 + header))
    chk_tile = chk.copy()
    chk_tile.alpha_composite(stage_im)
    sheet.alpha_composite(chk_tile, (pad + cell + pad, y0 + header))

    for r_idx, (clip_id, kframes) in enumerate(clips_samples, start=1):
        ry = pad + r_idx * (cell + header + pad)
        draw.text((pad, ry + 4), f"Clip: {clip_id}", fill=(255, 224, 150, 255))
        for c_idx, kf in enumerate(kframes):
            thumb = kf.resize((cell, cell), Image.Resampling.LANCZOS)
            tile = (chk.copy() if c_idx == len(kframes) - 1 else Image.new("RGBA", (cell, cell), (11, 22, 44, 255)))
            tile.alpha_composite(thumb)
            sheet.alpha_composite(tile, (pad + c_idx * (cell + pad), ry + header))

    qa_out.parent.mkdir(parents=True, exist_ok=True)
    sheet.convert("RGB").save(qa_out, quality=92)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--artifact-dir", type=Path, default=DEFAULT_ARTIFACT_DIR)
    parser.add_argument("--new-artifact-dir", type=Path, default=NEW_ARTIFACT_DIR,
                        help="keyframes of clips marked source_dir=new (0.23.2)")
    parser.add_argument("--only", default="",
                        help="comma-separated clip ids to render; every other clip keeps its file and manifest entry")
    parser.add_argument(
        "--qa-out",
        type=Path,
        default=DEFAULT_ARTIFACT_DIR / "scratch" / "santa_clips_qa.png",
    )
    args = parser.parse_args()

    santa_main = SEASONAL_DIR / "santa.webp"
    if not santa_main.is_file():
        print(f"ERROR: missing {santa_main}", file=sys.stderr)
        return 1

    print("1/4 Extracting stage plate & twinkle lights from santa.webp...")
    stage_rgba, fg_prop_mask, lights = extract_stage_from_santa_webp(santa_main)
    fg_layer_rgba = np.where(fg_prop_mask[..., None], stage_rgba, 0).astype(np.uint8)
    fg_layer_img = Image.fromarray(fg_layer_rgba, mode="RGBA")

    yy, xx = np.mgrid[0:OUT_SIDE, 0:OUT_SIDE].astype(np.float32)

    clips_samples: list[tuple[str, list[Image.Image]]] = []
    manifest_clips: list[dict] = []

    # Record existing untouched dance-a clip first
    main_im = Image.open(santa_main)
    main_frames = getattr(main_im, "n_frames", 81)
    manifest_clips.append(
        {
            "id": "dance-a",
            "file": "santa.webp",
            "asset": "seasonal/santa.webp",
            "qrc": "qrc:/companion/resources/seasonal/santa.webp",
            "poses": ["dance-a"],
            "frames": int(main_frames),
            "durationMs": 40,
            "width": OUT_SIDE,
            "height": OUT_SIDE,
            "bytes": santa_main.stat().st_size,
            "sha256": sha256_file(santa_main),
            "title": "Papai Noel celebracao principal (clipe original)",
        }
    )

    only = {c.strip() for c in args.only.split(",") if c.strip()}
    unknown = only - {spec["id"] for spec in CLIP_SPECS}
    if unknown:
        print(f"ERROR: unknown clip ids {sorted(unknown)}", file=sys.stderr)
        return 1
    previous = {}
    if MANIFEST_PATH.is_file():
        previous = {c["id"]: c for c in json.loads(MANIFEST_PATH.read_text(encoding="utf-8"))["clips"]}

    print(f"2/4 Keying and animating {len(only) or len(CLIP_SPECS)} dedicated 3D Santa clips...")
    total_added_bytes = 0
    for spec in CLIP_SPECS:
        if only and spec["id"] not in only:
            kept = previous.get(spec["id"])
            path = SEASONAL_DIR / spec["file"]
            if kept is None or not path.is_file() or sha256_file(path) != kept["sha256"]:
                print(f"ERROR: {spec['id']} is not being rendered and has no matching file/manifest entry", file=sys.stderr)
                return 1
            manifest_clips.append(kept)
            total_added_bytes += kept["bytes"]
            print(f"  = {spec['file']:<22} kept (sha256 {kept['sha256'][:12]}…)")
            continue
        base_dir = args.new_artifact_dir if spec.get("source_dir") == "new" else args.artifact_dir
        src_path = base_dir / spec["source"]
        if not src_path.is_file():
            print(f"ERROR: missing generated keyframe {src_path}", file=sys.stderr)
            return 1

        cutout_rgba = chroma_key_santa(src_path)
        base_santa, meta = place_santa_on_canvas(cutout_rgba, spec)
        deform_fn = DEFORMERS[spec["id"]]

        n_frames = int(spec["frames"])
        duration_ms = int(spec["duration_ms"])
        rendered_frames: list[Image.Image] = []

        for idx in range(n_frames):
            t = idx / float(n_frames)
            dx, dy, fx_overlay = deform_fn(xx, yy, meta, t)
            warped_arr = warp_rgba_bilinear(base_santa, dx, dy)
            warped_img = Image.fromarray(np.clip(warped_arr, 0, 255).astype(np.uint8), mode="RGBA")

            frame = render_twinkle_stage(stage_rgba, lights, t)
            composite_ground_shadow(frame, meta, dx_shift=float(dx[int(meta["foot_y"] - 10), int(meta["cx"])]))
            frame.alpha_composite(warped_img)
            if fx_overlay is not None:
                frame.alpha_composite(fx_overlay)
            # Keep far-left foreground ornament edge cleanly in front of Santa if overlapped
            frame.alpha_composite(fg_layer_img)
            rendered_frames.append(frame)

        out_path = SEASONAL_DIR / spec["file"]
        rendered_frames[0].save(
            out_path,
            format="WEBP",
            save_all=True,
            append_images=rendered_frames[1:],
            duration=duration_ms,
            loop=0,
            lossless=False,
            quality=WEBP_QUALITY,
            alpha_quality=WEBP_ALPHA_QUALITY,
            method=WEBP_METHOD,
            minimize_size=True,
        )
        size_bytes = out_path.stat().st_size
        total_added_bytes += size_bytes
        print(f"  - {spec['file']:<22} {n_frames:2d}f @ {duration_ms:3d}ms = {size_bytes/1024:6.1f} KiB")

        sample_indices = sorted(set([0, n_frames // 4, n_frames // 2, (3 * n_frames) // 4]))[:4]
        clips_samples.append((spec["id"], [rendered_frames[i] for i in sample_indices]))

        manifest_clips.append(
            {
                "id": spec["id"],
                "file": spec["file"],
                "asset": f"seasonal/{spec['file']}",
                "qrc": f"qrc:/companion/resources/seasonal/{spec['file']}",
                "poses": spec["poses"],
                "frames": n_frames,
                "durationMs": duration_ms,
                "width": OUT_SIDE,
                "height": OUT_SIDE,
                "bytes": size_bytes,
                "sha256": sha256_file(out_path),
                "title": spec["title"],
            }
        )

    pose_map: dict[str, str] = {}
    for clip in manifest_clips:
        for p in clip["poses"]:
            pose_map[p] = clip["id"]

    manifest = {
        "version": 1,
        "defaultClip": "dance-a",
        "poses": pose_map,
        "clips": manifest_clips,
        "provenance": {
            "baseStage": "resources/seasonal/santa.webp",
            "generator": "packaging/generate-santa-clips.py",
            "license": "MIT",
        },
    }
    MANIFEST_PATH.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    print("3/4 Mirroring seasonal assets to Android...")
    ANDROID_SEASONAL_DIR.mkdir(parents=True, exist_ok=True)
    for item in SEASONAL_DIR.iterdir():
        if item.is_file():
            target = ANDROID_SEASONAL_DIR / item.name
            if not target.is_file() or target.read_bytes() != item.read_bytes():
                shutil.copy2(item, target)

    print("4/4 Writing QA contact sheet...")
    build_qa_sheet(stage_rgba, clips_samples, args.qa_out)
    print(f"DONE. {len(CLIP_SPECS)} clips = {total_added_bytes / (1024*1024):.2f} MiB. QA: {args.qa_out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
