#!/usr/bin/env python3
"""Creates the detailed versions of the game graphics in highres/, with four times the resolution (twice for very large ones).

Real-ESRGAN (https://github.com/xinntao/Real-ESRGAN, BSD license) redraws the pictures. Afterwards they are corrected
until they give the original again when they are made smaller, so shapes, sizes and colors stay the same.
Pictures that are already there are kept. The result is packed by tools/pack_game_data.py.

Usage:
    pip install torch spandrel numpy scipy pillow
    tools/highres/create_pictures.py --models FOLDER [--content FOLDER] [--only PATTERN] [--limit SECONDS]

FOLDER contains RealESRGAN_x4plus.pth (v0.1.0) and realesr-general-x4v3.pth (v0.2.5.0) from the releases of Real-ESRGAN.
"""

import argparse
import fnmatch
import re
import sys
import time
import zlib
from io import BytesIO
from pathlib import Path

import numpy as np
import torch
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter, maximum_filter
from spandrel import ModelLoader

ROOT = Path(__file__).resolve().parent.parent.parent
TARGET = ROOT / "highres"
FACTOR = 4
TILE, BORDER = 96, 10
WHOLE, WITHOUT_OWNER_COLOR, OWNER_COLOR = range(3)  # C4SharpPart

# Of planet/Graphics.c4g: what belongs to the game itself. Menus are designed for the resolution of the display.
ENGINE_PICTURES = ("Arrow", "Build", "Captain", "Construction", "Control", "Crew", "Energy", "Exit", "Fire", "Flag", "Hand",
                   "Magic", "Menu", "Options", "Player", "Rank", "Score", "SelectMark", "Wealth")
ENGINE_SKIES = ("Clouds1", "Clouds2", "Fog1", "Mountains", "Pollute1", "Pyroclastic1", "Pyroclastic2")
ENGINE_SPLIT = ("Crew", "Flag", "Player")  # see C4GraphicsResource::Init
# Larger pictures only get twice the resolution, because they would need too much memory
MAX_PIXELS = 700_000
GRAIN = 1.1


def is_owner_color(rgb: np.ndarray) -> np.ndarray:
    """The same decision as ClrByOwner in C4Surface.cpp, with its integers"""
    r, g, b = (rgb[..., i].astype(np.int32) for i in range(3))
    high, low = np.maximum(np.maximum(r, g), b), np.minimum(np.minimum(r, g), b)
    light = ((high + low) * 255 + 255) // 510
    delta = np.maximum(high - low, 1)
    total = np.maximum(high + low, 1)
    saturation = np.where(light <= 127, (delta * 255 + total // 2) // total,
                          (delta * 255 + (510 - high - low) // 2) // np.maximum(510 - high - low, 1))
    dr, dg, db = (((high - c) * 42 + delta // 2) // delta for c in (r, g, b))
    hue = np.where(r == high, db - dg, np.where(g == high, 85 + dr - db, 170 + dg - dr))
    hue = np.where(hue < 0, hue + 255, hue)
    return (high != low) & (hue >= 145) & (hue <= 175) & (saturation > 100)


class Network:
    def __init__(self, path: Path):
        self.model = ModelLoader(device="cpu").load_from_file(str(path)).model.eval()

    @torch.inference_mode()
    def __call__(self, picture: np.ndarray, needed: np.ndarray) -> np.ndarray:
        """Enlarges the tiles of a picture that contain needed pixels"""
        height, width = picture.shape[:2]
        padded = np.pad(picture, ((BORDER, BORDER), (BORDER, BORDER), (0, 0)), "edge").astype(np.float32)
        result = enlarge(picture)
        for top in range(0, height, TILE):
            for left in range(0, width, TILE):
                part = needed[top:top + TILE, left:left + TILE]
                if not part.any():
                    continue
                rows, columns = np.flatnonzero(part.any(1)), np.flatnonzero(part.any(0))
                y0, y1 = top + rows[0], top + rows[-1] + 1
                x0, x1 = left + columns[0], left + columns[-1] + 1
                source = torch.from_numpy(padded[y0:y1 + 2 * BORDER, x0:x1 + 2 * BORDER].transpose(2, 0, 1)[None].copy())
                # Several times faster on processors that support it, and hardly less exact
                with torch.autocast("cpu", dtype=torch.bfloat16):
                    output = self.model(source)[0].float().numpy().transpose(1, 2, 0)
                b = BORDER * FACTOR
                result[y0 * FACTOR:y1 * FACTOR, x0 * FACTOR:x1 * FACTOR] = output[b:-b, b:-b]
        return np.clip(result, 0, 1)


def enlarge(picture: np.ndarray) -> np.ndarray:
    size = (picture.shape[1] * FACTOR, picture.shape[0] * FACTOR)
    return np.stack([np.asarray(Image.fromarray(picture[..., i].astype(np.float32), "F").resize(size, Image.BICUBIC))
                     for i in range(picture.shape[2])], -1)


def reduce(picture: np.ndarray) -> np.ndarray:
    height, width, channels = picture.shape
    return picture.reshape(height // FACTOR, FACTOR, width // FACTOR, FACTOR, channels).mean((1, 3))


def correct(picture: np.ndarray, original: np.ndarray) -> np.ndarray:
    for _ in range(3):
        picture = np.clip(picture + 0.8 * enlarge(original - reduce(picture)), 0, 1)
    return picture


def spread(rgb: np.ndarray, solid: np.ndarray) -> np.ndarray:
    """Continues the colors into the transparent area, so that no other color shines through at the edges"""
    if solid.all() or not solid.any():
        return rgb
    rows, columns = distance_transform_edt(~solid, return_distances=False, return_indices=True)
    return rgb[rows, columns]


def create(rgba: np.ndarray, colors: Network, shapes: Network) -> tuple[Image.Image, Image.Image | None]:
    picture = rgba.astype(np.float32) / 255
    alpha = picture[..., 3]
    visible = alpha > 0
    threshold = 0.4 if (alpha >= 0.4).any() else 0.0
    rgb = spread(picture[..., :3], alpha > threshold if threshold else visible)
    needed = maximum_filter(visible, 3)
    result = correct(colors(rgb, needed), rgb)
    if not needed.all():
        # Nobody sees these colors. Soft ones make small files.
        soft = enlarge(np.dstack([gaussian_filter(rgb[..., i], 5) for i in range(3)]))
        result = np.where(np.kron(needed, np.ones((FACTOR, FACTOR), bool))[..., None], result, soft)
    color = Image.fromarray((np.clip(result, 0, 1) * 255 + 0.5).astype(np.uint8))
    if (alpha == 1).all():
        return color, None

    opacity = correct(shapes(np.repeat(alpha[..., None], 3, 2), needed).mean(2, keepdims=True), alpha[..., None])[..., 0]
    # Remove faint traces of the correction, but keep pictures that are meant to be faint, e.g. smoke
    if alpha.max() > 0.9:
        opacity = np.clip((opacity - 0.06) / 0.88, 0, 1)
    opacity = np.where(np.kron(needed, np.ones((FACTOR, FACTOR), bool)), opacity, 0)
    levels = 51
    return color, Image.fromarray((np.rint(opacity * levels) * (255 // levels)).astype(np.uint8))


def create_tile(rgba: np.ndarray, shapes: Network) -> tuple[Image.Image, Image.Image | None]:
    """The textures of the materials are repeated, so their borders have to fit together"""
    margin = 16
    # The other network sees a woven pattern in the noise
    pictures = create(np.pad(rgba, ((margin, margin), (margin, margin), (0, 0)), "wrap"), shapes, shapes)
    # Rough materials lose their grain when they are enlarged. New grain is as strong as the original one at each place.
    height, width = rgba.shape[:2]
    light = rgba[..., :3].mean(2).astype(np.float32)
    grain = light - gaussian_filter(light, 1.2, mode="wrap")
    strength = np.sqrt(gaussian_filter(grain ** 2, 3, mode="wrap"))
    strength = enlarge(np.pad(strength, margin, "wrap")[..., None])
    noise = np.random.default_rng(1).standard_normal((height * FACTOR, width * FACTOR))
    noise = gaussian_filter(noise, 0.8, mode="wrap") - gaussian_filter(noise, 2.4, mode="wrap")
    noise = np.pad(noise / noise.std(), margin * FACTOR, "wrap")[..., None]
    color = np.clip(np.asarray(pictures[0]) + noise * np.clip(strength, 0, 40) * GRAIN, 0, 255)
    pictures = (Image.fromarray((color + 0.5).astype(np.uint8)), pictures[1])
    box = (margin * FACTOR, margin * FACTOR, (margin + rgba.shape[1]) * FACTOR, (margin + rgba.shape[0]) * FACTOR)
    return tuple(picture and picture.crop(box) for picture in pictures)


def is_split(path: Path) -> bool:
    """Whether the engine moves the blue pixels to a surface of their own"""
    if path.parent == ROOT / "planet/Graphics.c4g":
        return path.stem in ENGINE_SPLIT
    core = path.parent / "DefCore.txt"
    if path.stem.lower().startswith("overlay") or not core.exists():
        return False
    if not re.search(r"^ColorByOwner=[1-9]", core.read_text(encoding="latin-1"), re.MULTILINE):
        return False
    overlay = re.sub("^(graphics|portrait)", "overlay", path.stem.lower()) + ".png"
    return not any(other.name.lower() == overlay for other in path.parent.iterdir())


def find_pictures(content: Path) -> list[Path]:
    names = re.compile(r"(graphics|overlay|portrait|rank|sky).*\.(png|jpe?g)", re.IGNORECASE)
    engine = [ROOT / f"planet/Graphics.c4g/{name}.png" for name in ENGINE_PICTURES]
    engine += [ROOT / f"planet/Graphics.c4g/{name}.jpg" for name in ENGINE_SKIES]
    game = sorted(path for path in content.rglob("*") if path.is_file() and (
        names.fullmatch(path.name) or path.parent.name == "Material.c4g" and path.suffix.lower() == ".png"))
    order = ("Material.c4g", "Objects.c4d", "Worlds.c4f", "Missions.c4f", "Tutorial.c4f", "Races.c4f", "Melees.c4f", "Knights.c4d", "Western.c4d", "Fantasy.c4d")
    game.sort(key=lambda path: next((i for i, name in enumerate(order) if name in path.parts), len(order)))
    return engine + game


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--content", type=Path, default=ROOT / "build/content", help="the game content")
    parser.add_argument("--models", type=Path, required=True)
    parser.add_argument("--only", default="*", help="pattern for the paths of the pictures")
    parser.add_argument("--limit", type=float, default=float("inf"), help="stop after this many seconds")
    args = parser.parse_args()

    colors, shapes = Network(args.models / "RealESRGAN_x4plus.pth"), Network(args.models / "realesr-general-x4v3.pth")
    TARGET.mkdir(exist_ok=True)
    start = time.monotonic()
    pictures = [path for path in find_pictures(args.content) if fnmatch.fnmatch(path.as_posix(), args.only)]
    for number, path in enumerate(pictures, 1):
        if time.monotonic() - start > args.limit:
            print(f"Stopped before picture {number} of {len(pictures)}")
            sys.exit(3)
        data = path.read_bytes()
        name = f"{zlib.crc32(data):08x}-{len(data)}"
        rgba = np.asarray(Image.open(BytesIO(data)).convert("RGBA"))
        large = rgba.shape[0] * rgba.shape[1] > MAX_PIXELS
        # Clouds have no fine lines, so the small and fast network is enough
        fast = large or path.stem.lower().startswith("sky") or path.stem in ENGINE_SKIES
        parts = {WHOLE: rgba}
        if is_split(path):
            blue = is_owner_color(rgba[..., :3]) & (rgba[..., 3] > 0)
            base, overlay = rgba.copy(), rgba.copy()
            base[blue] = 0
            overlay[..., :3] = rgba[..., 2:3]
            overlay[~blue] = 0
            parts = {WITHOUT_OWNER_COLOR: base, OWNER_COLOR: overlay}
        for part, picture in parts.items():
            target = TARGET / f"{name}-{part}.jpg"
            if target.exists():
                continue
            if not picture[..., 3].any():
                continue
            color, opacity = create_tile(picture, shapes) if path.parent.name == "Material.c4g" else create(picture, shapes if fast else colors, shapes)
            if large:
                color, opacity = (image and image.reduce(2) for image in (color, opacity))
            if opacity:
                opacity.save(target.with_suffix(".png"), optimize=True)
            color.save(target, quality=84, subsampling=0 if color.width * color.height < 1_000_000 else 2, optimize=True)
        print(f"{number}/{len(pictures)} {time.monotonic() - start:.0f} s {path}", flush=True)


if __name__ == "__main__":
    main()
