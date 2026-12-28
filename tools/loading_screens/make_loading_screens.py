#!/usr/bin/env python3
"""Makes sharp versions of the small loading screens of the game content.

The originals have 800 x 600 pixels or less. They are enlarged fourfold with Real-ESRGAN
(https://github.com/xinntao/Real-ESRGAN, BSD license), and then get the colors and the texture of the original.
The results are in planet/Mobile.c4g because the checksums of the game content have to stay the same for
network games. planet/Mobile.c4g/Loaders.txt tells the engine which picture belongs to which original, and
which part of it remains visible on wide screens (see C4LoaderScreen::LoadBackground).

Needs NumPy, SciPy, Pillow, ncnn (pip) and the folder "models" of realesrgan-ncnn-vulkan-20220424-ubuntu.zip from
https://github.com/xinntao/Real-ESRGAN/releases/tag/v0.2.5.0. One picture takes about 5 minutes.

Usage:
    python3 -I tools/loading_screens/make_loading_screens.py CONTENT MODELS [NAME...]
    python3 -I tools/loading_screens/make_loading_screens.py CONTENT --table    only write Loaders.txt

CONTENT is a copy of https://github.com/legacyclonk/content, NAME limits the work to some originals.
"""

import argparse
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
TARGET = ROOT / "planet/Mobile.c4g"
FACTOR = 4
PIXELS, GRAIN = 0.9, 1.2  # how much of the texture of the original the pictures show

# Original, visible part on wide screens (0: top, 1: bottom), needs a sharp version
PICTURES = (
    ("Fantasy.c4f/LoaderFantasy1.jpg", 0.72, True),
    ("Fantasy.c4f/LoaderFantasy2.jpg", 0.45, True),
    ("Fantasy.c4f/LoaderFantasy3.jpg", 0.45, True),
    ("FarWorlds.c4f/Arctic.c4s/LoaderArctic1.jpg", 0.35, True),
    ("FarWorlds.c4f/Deep.c4s/LoaderDeep1.png", 0.5, False),
    ("Hazard.c4f/LoaderTank.jpg", 0.35, True),
    ("Knights.c4f/LoaderKnights1.jpg", 0.4, True),
    ("Knights.c4f/LoaderKnights2.jpg", 0.35, True),
    ("Knights.c4f/LoaderKnights3.jpg", 0.4, True),
    ("Western.c4f/LoaderWestern1.png", 0.45, True),
    ("Western.c4f/LoaderWestern1.jpg", 0.45, True),  # the same picture
    ("Western.c4f/LoaderWestern2.jpg", 0.4, True),
    ("Graphics.c4g/LoaderGoldmine1.png", 0.2, False),
    ("Graphics.c4g/LoaderSky1.jpg", 0.35, True),
    ("Graphics.c4g/LoaderWatercave1.png", 0.6, False),
)


def original(content: Path, name: str) -> Path:
    return ROOT / "planet" / name if name.startswith("Graphics.c4g/") else content / name


def redraw(picture, models: Path):
    """Enlarges the picture with the network, in tiles that overlap and blend into each other"""
    import ncnn
    import numpy as np

    net = ncnn.Net()
    net.load_param(str(models / "realesrgan-x4plus.param"))
    net.load_model(str(models / "realesrgan-x4plus.bin"))
    pixels = np.asarray(picture)
    height, width = pixels.shape[:2]
    tile, border, blend = 200, 40, 24
    padded = np.pad(pixels, ((border, border), (border, border), (0, 0)), "reflect")
    result = np.zeros((height * FACTOR, width * FACTOR, 3), np.float32)
    weights = np.zeros((height * FACTOR, width * FACTOR, 1), np.float32)

    def ramp(start: int, end: int, size: int):
        """Weights for the pixels start - blend to end + blend of one direction, without the part outside of the picture"""
        position = (np.arange((start - blend) * FACTOR, (end + blend) * FACTOR) + 0.5) / FACTOR
        weight = np.clip(np.minimum(position - start + blend, end + blend - position) / (2 * blend), 0, 1)
        inside = (position > 0) & (position < size)
        return weight[inside].astype(np.float32), inside

    for y in range(0, height, tile):
        for x in range(0, width, tile):
            h, w = min(tile, height - y), min(tile, width - x)
            part = padded[y:y + h + 2 * border, x:x + w + 2 * border].transpose(2, 0, 1).astype(np.float32) / 255
            part = np.ascontiguousarray(part)  # ncnn.Mat uses its memory, so it has to stay until the result is there
            extractor = net.create_extractor()
            extractor.input("data", ncnn.Mat(part))
            cut = (border - blend) * FACTOR
            output = np.array(extractor.extract("output")[1])[:, cut:-cut, cut:-cut].transpose(1, 2, 0)
            (rows, inside_y), (columns, inside_x) = ramp(y, y + h, height), ramp(x, x + w, width)
            weight = (rows[:, None] * columns[None, :])[..., None]
            top, left = max(y - blend, 0) * FACTOR, max(x - blend, 0) * FACTOR
            area = np.s_[top:top + len(rows), left:left + len(columns)]
            result[area] += output[inside_y][:, inside_x] * weight
            weights[area] += weight
    return np.clip(result / weights, 0, 1)


def restore_texture(sharp, original):
    """The network draws clear shapes, but surfaces become too smooth. Brings back the texture and the pixels of the original
    and adds a fine grain that is as strong as its texture. Edges stay as they are, or they would get frayed.

    The same idea as in tools/scenario_icons/create_pictures.py, adapted to large pictures."""
    import numpy as np
    from PIL import Image
    from scipy.ndimage import gaussian_filter, maximum_filter, median_filter, minimum_filter

    def resize(picture, filter=Image.Resampling.BICUBIC):
        size = (picture.shape[1] * FACTOR, picture.shape[0] * FACTOR)
        channels = [Image.fromarray(picture[..., i].astype(np.float32)).resize(size, filter) for i in range(picture.shape[2])]
        return np.stack([np.asarray(channel) for channel in channels], -1)

    height, width, channels = original.shape
    corrected = sharp
    for _ in range(3):
        reduced = corrected.reshape(height, FACTOR, width, FACTOR, channels).mean((1, 3))
        corrected = np.clip(corrected + 0.8 * resize(original - reduced), 0, 1)

    light = original.mean(2)
    contrast = maximum_filter(light, 5) - minimum_filter(light, 5)
    no_edge = resize(gaussian_filter(np.clip((0.4 - contrast) / 0.25, 0, 1), 1)[..., None]).clip(0, 1)
    texture = gaussian_filter(1.5 * median_filter(np.abs(light - gaussian_filter(light, 0.9)), 5), 1)
    pixels = np.clip(resize(original, Image.Resampling.NEAREST) - resize(original), -0.08, 0.08)
    pixels *= resize(np.clip(texture / 0.012, 0, 1)[..., None]) * no_edge

    noise = np.random.default_rng(1).standard_normal(sharp.shape[:2]).astype(np.float32)
    noise = gaussian_filter(noise, 0.7) - gaussian_filter(noise, 2.2)
    faint = 0.008 * np.clip(gaussian_filter(light, 3) / 0.25, 0, 1)
    strength = resize(np.clip(texture, 0, 0.035)[..., None]) * no_edge + resize(faint[..., None])
    grain = strength * (noise / noise.std())[..., None]
    return np.clip(sharp + (0.15 + 0.6 * no_edge) * (corrected - sharp) + PIXELS * pixels + GRAIN * grain, 0, 1)


def enlarge(picture, models: Path):
    import numpy as np
    from PIL import Image

    original = np.asarray(picture).astype(np.float32) / 255
    sharp = redraw(picture, models)
    height, width, channels = original.shape
    if np.abs(sharp.reshape(height, FACTOR, width, FACTOR, channels).mean((1, 3)) - original).mean() > 0.06:
        raise ValueError("The result does not look like the original")
    return Image.fromarray((restore_texture(sharp, original) * 255 + 0.5).astype(np.uint8))


def write_table(content: Path) -> None:
    lines = ["# Written by tools/loading_screens/make_loading_screens.py",
             "# Original, its checksum, visible part on wide screens (0: top, 1: bottom), sharp version"]
    for name, focus, small in PICTURES:
        path = original(content, name)
        # Like C4Group::CalcCRC32
        checksum = zlib.crc32(path.name.encode(), zlib.crc32(path.read_bytes()))
        lines.append(f"{path.name} {checksum:08x} {focus}" + (f" {path.stem}.jpg" if small else ""))
    (TARGET / "Loaders.txt").write_text("\n".join(lines) + "\n", encoding="ascii")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("content", type=Path)
    parser.add_argument("models", type=Path, nargs="?")
    parser.add_argument("names", nargs="*")
    parser.add_argument("--table", action="store_true")
    args = parser.parse_args()
    if not args.table:
        if not args.models:
            parser.error("the folder with the models is missing")
        from PIL import Image

        done = set()
        for name, _, small in PICTURES:
            path = original(args.content, name)
            if not small or path.stem in done or (args.names and path.name not in args.names):
                continue
            done.add(path.stem)
            print(f"Enlarging {name}", flush=True)
            with Image.open(path) as picture:
                picture = picture.convert("RGB")
                if path.stem == "LoaderTank":
                    # The original has a bright line at the right edge
                    width, height = picture.size
                    picture.paste(picture.crop((width - 3, 0, width - 2, height)).resize((2, height)), (width - 2, 0))
                enlarge(picture, args.models).save(TARGET / f"{path.stem}.jpg", quality=88, optimize=True)
    write_table(args.content)


if __name__ == "__main__":
    main()
