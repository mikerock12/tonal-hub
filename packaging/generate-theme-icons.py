"""Launcher icons per theme from resources/themes.json (Android drawables).

The Tonal Azul icon keeps the original drawable (ic_tonal.xml). Every other
theme gets ic_tonal_<id>.xml: a circle in the theme accent and the sound bars
in the theme's on-accent color (contrast checked by tests/themes/check_themes.py).
A theme with "iconImage" (a square PNG under resources/, such as the Christmas
icon with the Santa hat) gets ic_tonal_<id>.png in every density instead; the
Windows window icon reads the same PNG (App::themedIcon).
Run after editing the theme catalog; --check only verifies the files.
"""
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RES = ROOT / 'android/app/src/main/res'
DRAWABLES = RES / 'drawable'
# 48 dp launcher icon in each density bucket.
DENSITIES = {'mdpi': 48, 'hdpi': 72, 'xhdpi': 96, 'xxhdpi': 144, 'xxxhdpi': 192}
TEMPLATE = '''<vector xmlns:android="http://schemas.android.com/apk/res/android" android:width="48dp" android:height="48dp" android:viewportWidth="48" android:viewportHeight="48">
    <path android:fillColor="{accent}" android:pathData="M24,0A24,24 0,1 0,24 48A24,24 0,1 0,24 0" />
    <path android:strokeColor="{bars}" android:strokeWidth="3" android:strokeLineCap="round" android:pathData="M12,20L12,28M18,14L18,34M24,10L24,38M30,16L30,32M36,21L36,27" />
</vector>
'''


def themes():
    return json.loads((ROOT / 'resources/themes.json').read_text(encoding='utf-8'))['themes']


def expected():
    return {f"ic_tonal_{t['id']}.xml": TEMPLATE.format(accent=t['accent'].upper(), bars=t['onAccent'].upper())
            for t in themes() if t['id'] != 'tonal' and not t.get('iconImage')}


def expected_images():
    """{Path of the density PNG: (source PNG, pixel size)} for themes with an icon image."""
    out = {}
    for t in themes():
        if t.get('iconImage'):
            for density, size in DENSITIES.items():
                out[RES / f'drawable-{density}' / f"ic_tonal_{t['id']}.png"] = (ROOT / 'resources' / t['iconImage'], size)
    return out


def png_size(path):
    head = path.read_bytes()[:24]
    if head[:8] != b'\x89PNG\r\n\x1a\n':
        return None
    return struct.unpack('>II', head[16:24])


def stale_files():
    stale = [name for name, text in expected().items()
             if not (DRAWABLES / name).exists() or (DRAWABLES / name).read_bytes().decode('utf-8').replace('\r\n', '\n') != text]
    for path, (source, size) in expected_images().items():
        if not path.exists() or png_size(path) != (size, size):
            stale.append(str(path.relative_to(RES)))
        if (DRAWABLES / path.name.replace('.png', '.xml')).exists():
            stale.append(f'drawable/{path.stem}.xml (replaced by the PNG)')
    return stale


def main():
    if '--check' in sys.argv:
        stale = stale_files()
        print('THEME_ICONS_STALE ' + ' '.join(stale) if stale else f'THEME_ICONS_PASS {len(expected()) + len(expected_images())} icons')
        return 1 if stale else 0
    for name, text in expected().items():
        (DRAWABLES / name).write_text(text, encoding='utf-8', newline='\n')
    images = expected_images()
    if images:
        from PIL import Image  # only needed to write; --check reads the PNG header
        for path, (source, size) in images.items():
            path.parent.mkdir(exist_ok=True)
            Image.open(source).convert('RGBA').resize((size, size), Image.LANCZOS).save(path, optimize=True)
            (DRAWABLES / path.name.replace('.png', '.xml')).unlink(missing_ok=True)
    print(f'wrote {len(expected())} vector icons and {len(images)} PNG icons')
    return 0


if __name__ == '__main__':
    sys.exit(main())
