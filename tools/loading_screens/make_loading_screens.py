#!/usr/bin/env python3
"""Makes sharp versions of the small loading screens of the game content.

The originals have 800 x 600 pixels or less. They are enlarged fourfold with Real-ESRGAN
(https://github.com/xinntao/Real-ESRGAN, BSD license), and the colors are taken from the original.
The results are in planet/Mobile.c4g because the checksums of the game content have to stay the same for
network games. planet/Mobile.c4g/Loaders.txt tells the engine which picture belongs to which original, and
which part of it remains visible on wide screens (see C4LoaderScreen::LoadBackground).

Needs NumPy, Pillow, ncnn (pip) and the folder "models" of realesrgan-ncnn-vulkan-20220424-ubuntu.zip from
https://github.com/xinntao/Real-ESRGAN/releases/tag/v0.2.5.0. One picture takes about 3 minutes.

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
GRAPHICS = ROOT / "planet/Graphics.c4g"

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


def enlarge(picture, models: Path):
    import ncnn
    import numpy as np
    from PIL import Image, ImageFilter

    net = ncnn.Net()
    net.load_param(str(models / "realesrgan-x4plus.param"))
    net.load_model(str(models / "realesrgan-x4plus.bin"))
    pixels = np.asarray(picture)
    height, width = pixels.shape[:2]
    tile, border = 200, 16
    padded = np.pad(pixels, ((border, border), (border, border), (0, 0)), "reflect")
    result = np.zeros((height * 4, width * 4, 3), np.uint8)
    for y in range(0, height, tile):
        for x in range(0, width, tile):
            h, w = min(tile, height - y), min(tile, width - x)
            part = padded[y:y + h + 2 * border, x:x + w + 2 * border].transpose(2, 0, 1).astype(np.float32) / 255
            part = np.ascontiguousarray(part)  # ncnn.Mat uses its memory, so it has to stay until the result is there
            extractor = net.create_extractor()
            extractor.input("data", ncnn.Mat(part))
            output = np.array(extractor.extract("output")[1])[:, border * 4:(border + h) * 4, border * 4:(border + w) * 4]
            result[y * 4:(y + h) * 4, x * 4:(x + w) * 4] = np.clip(output.transpose(1, 2, 0) * 255 + 0.5, 0, 255).astype(np.uint8)

    # The network makes dark areas darker: keep its details, but the brightness and colors of the original
    def smooth(image):
        return np.asarray(image.filter(ImageFilter.GaussianBlur(4)), np.int16)

    sharp = Image.fromarray(result)
    difference = smooth(picture) - smooth(sharp.resize(picture.size, Image.Resampling.BOX))
    if np.abs(difference).max() > 60:
        raise ValueError("The result does not look like the original")
    for channel in range(3):
        change = Image.fromarray(difference[:, :, channel].astype(np.float32)).resize(sharp.size, Image.Resampling.BICUBIC)
        result[:, :, channel] = np.clip(result[:, :, channel] + np.asarray(change) + 0.5, 0, 255).astype(np.uint8)
    return Image.fromarray(result)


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
                enlarge(picture, args.models).save(TARGET / f"{path.stem}.jpg", quality=90, subsampling=0, optimize=True)
    write_table(args.content)


if __name__ == "__main__":
    main()
