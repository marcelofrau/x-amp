"""Makes the pictures of the About screen and the Emblem visualizer (X-Amp/Assets/about) from the artwork in docs/assets.

    python scripts/make-about-art.py        (needs Pillow and numpy)

backdrop.jpg  the waveform background without its painted bars and waves; the app draws live ones
sprites.png   emblem, lit bolt, wordmark, wordmark silhouette and a soft dot, at the places
              listed in X-Amp/UI/EmblemScene.cpp
"""
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
ART = ROOT / "docs" / "assets"
OUT = ROOT / "X-Amp" / "Assets" / "about"


def smoothstep(low, high, x):
    t = np.clip((x - low) / (high - low), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def backdrop():
    picture = Image.open(ART / "Gemini_Generated_Image_f9ad1217db567004.jpeg").convert("RGB")
    picture = picture.resize((1920, 1080), Image.Resampling.LANCZOS)
    # An opening takes out whatever is thinner than its window: bars, curves, dots.
    smooth = picture.filter(ImageFilter.MinFilter(23)).filter(ImageFilter.MaxFilter(23))
    smooth = smooth.filter(ImageFilter.GaussianBlur(14))
    y, x = np.mgrid[0:1080, 0:1920]
    x, y = x / 1920.0, y / 1080.0
    band = smoothstep(0.51, 0.55, y) * (1.0 - smoothstep(0.71, 0.75, y))
    sides = 1.0 - smoothstep(0.34, 0.40, x) * (1.0 - smoothstep(0.60, 0.66, x))
    mask = (band * sides)[..., None]
    mixed = np.asarray(picture, float) * (1.0 - mask) + np.asarray(smooth, float) * mask
    grain = np.random.default_rng(7).normal(0.0, 0.8, mixed.shape[:2])[..., None]
    Image.fromarray(np.clip(mixed + grain, 0, 255).astype(np.uint8)).save(OUT / "backdrop.jpg", quality=92)


def sprites():
    sheet = Image.new("RGBA", (1536, 1304))

    emblem = Image.open(ART / "Gemini_Generated_Image_e8eae94eca5f66fc.png").convert("RGBA")
    emblem = emblem.resize((768, 768), Image.Resampling.LANCZOS)
    pixels = np.asarray(emblem, float) / 255.0
    y, x = np.mgrid[0:768, 0:768] / 767.0
    radius = np.hypot(x - 0.498, y - 0.498)
    pixels = pixels.copy()
    pixels[..., 3] *= 1.0 - smoothstep(0.470, 0.498, radius)
    sheet.paste(Image.fromarray((pixels * 255).astype(np.uint8)), (0, 0))

    # The bolt is what is bright and orange away from the rim.
    red, green, blue = pixels[..., 0], pixels[..., 1], pixels[..., 2]
    bolt = smoothstep(0.45, 0.75, red) * smoothstep(0.25, 0.50, red - blue) * (1.0 - smoothstep(0.40, 0.425, radius))
    core = Image.fromarray((bolt * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1))
    near = np.asarray(core.filter(ImageFilter.GaussianBlur(14)), float) / 255.0
    far = np.asarray(core.filter(ImageFilter.GaussianBlur(42)), float) / 255.0
    core = np.asarray(core, float) / 255.0
    alpha = np.clip(np.maximum(core * 0.85, near * 0.75 + far * 0.7), 0.0, 1.0)
    alpha *= 1.0 - smoothstep(0.44, 0.495, radius)
    hot = np.stack([np.ones_like(red), 0.55 + 0.42 * green, 0.14 + 0.45 * green], axis=-1)
    halo = np.array([1.0, 0.45, 0.08])
    colour = halo * (1.0 - core[..., None]) + hot * core[..., None]
    lit = np.dstack([np.clip(colour, 0, 1), alpha])
    sheet.paste(Image.fromarray((lit * 255).astype(np.uint8)), (768, 0))

    words = Image.open(ART / "Gemini_Generated_Image_f9ad1217db567004.png").convert("RGBA")
    words = np.asarray(words.crop((840, 1130, 1850, 1385)), float)
    words = words.copy()
    words[..., 3] = np.clip((words[..., 3] - 6.0) * 255.0 / 249.0, 0, 255)
    sheet.paste(Image.fromarray(words.astype(np.uint8)), (8, 776))
    words[..., :3] = 255
    sheet.paste(Image.fromarray(words.astype(np.uint8)), (8, 1040))

    y, x = np.mgrid[0:256, 0:256] / 127.5 - 1.0
    dot = np.clip(1.0 - np.hypot(x, y), 0.0, 1.0) ** 2.2
    soft = np.dstack([np.ones((256, 256, 3)), dot])
    sheet.paste(Image.fromarray((soft * 255).astype(np.uint8)), (1100, 800))
    sheet.save(OUT / "sprites.png", optimize=True)


OUT.mkdir(parents=True, exist_ok=True)
backdrop()
sprites()
