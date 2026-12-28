#!/usr/bin/env python3
"""Creates sharp versions of the pictures of the rounds in the scenario selection.

The game content has a small icon (24 x 24) and a title picture (200 x 150) for its rounds and folders. Real-ESRGAN
redraws them like the game graphics, see tools/highres/create_pictures.py. Afterwards they are corrected until they give
the original again when they are made smaller, and get the texture of the originals back. The game content itself stays as it
is, because devices with different content cannot play together.

Written to planet/Mobile.c4g, do not edit these files by hand:
  ScenarioIcons.png   the standard icons of planet/Graphics.c4g/StartupScenSelIcons.png, followed by those of single rounds
  ScenarioIcons.txt   the icon of each round
  RoundPictures.c4g   the title pictures. "Practise touch controls" does not have an original: its picture shows a scene
                      of the round and is not changed by this script.

Usage:
    pip install torch spandrel numpy scipy pillow
    tools/scenario_icons/create_pictures.py --models FOLDER [--content FOLDER] [--compare FOLDER]

FOLDER contains the same models as for tools/highres/create_pictures.py. --compare writes sheets that show each picture
next to its original.
"""

import argparse
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter, maximum_filter, median_filter, minimum_filter

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tools/highres"))
import create_pictures as highres  # noqa: E402

TARGET = ROOT / "planet/Mobile.c4g"
ICON_SIZE, ICON_MARGIN = 24, 1  # of the originals; nothing of the neighbour may shine through
CELL = (ICON_SIZE + 2 * ICON_MARGIN) * highres.FACTOR  # the same as ScenePictureSize in C4Startup.cpp
COLUMNS = 12
PIXELS, GRAIN = 0.9, 0.8  # how much of the texture of the originals the pictures show
TITLE_SIZE = (1200, 900)  # as large as they are shown on an iPad
TRIM = {"Worlds_Chasm": 2}  # columns on the right that are white by mistake

HEADER = """# The icons of the rounds in ScenarioIcons.png, counted row by row. The first ones are the standard icons.
# Written by tools/scenario_icons/create_pictures.py. Do not edit."""


def find_file(folder: Path, name: str) -> Path | None:
    return next((path for path in sorted(folder.iterdir()) if path.name.lower() == name), None)


def resize(picture: np.ndarray, size: tuple[int, int], method: Image.Resampling) -> np.ndarray:
    return np.stack([np.asarray(Image.fromarray(picture[..., i].astype(np.float32), "F").resize(size, method))
                     for i in range(picture.shape[2])], -1)


def restore_texture(color: np.ndarray, original: np.ndarray, clear_edges: bool = False) -> np.ndarray:
    """The networks draw clear shapes, but surfaces become too smooth. Brings back the pixels of the original, and adds a
    fine grain where the original has a texture. In large pictures, too much of it would fray the outlines."""
    size = (color.shape[1], color.shape[0])
    pixels = resize(original, size, Image.Resampling.NEAREST) - resize(original, size, Image.Resampling.BICUBIC)
    light = original.mean(2)
    texture = np.sqrt(gaussian_filter((light - gaussian_filter(light, 0.9)) ** 2, 1.2))
    edges = np.zeros_like(light)
    if clear_edges:
        texture = median_filter(np.abs(light - gaussian_filter(light, 0.9)), 5) * 1.48  # the outlines do not count
        edges = np.clip((maximum_filter(light, 5) - minimum_filter(light, 5) - 0.15) / 0.25, 0, 1)
        edges = gaussian_filter(edges, 0.7)
    edges = resize(edges[..., None], size, Image.Resampling.BILINEAR)
    noise = np.random.default_rng(1).standard_normal(color.shape[:2]).astype(np.float32)
    noise = gaussian_filter(noise, 0.7) - gaussian_filter(noise, 2.2)
    grain = resize(texture[..., None], size, Image.Resampling.BICUBIC).clip(0, 0.05) * (noise / noise.std())[..., None]
    return (color + PIXELS * (1 - 0.6 * edges) * pixels + GRAIN * (1 - 0.75 * edges) * grain).clip(0, 1)


def create_icon(icon: Image.Image, colors: highres.Network, shapes: highres.Network) -> Image.Image:
    square = Image.new("RGBA", (ICON_SIZE, ICON_SIZE))
    square.paste(icon, ((ICON_SIZE - icon.width) // 2, (ICON_SIZE - icon.height) // 2))
    # The networks need some space around the picture
    border = ICON_MARGIN + 3
    rgba = np.pad(np.asarray(square), ((border, border), (border, border), (0, 0)))
    color, opacity = highres.create(rgba, colors, shapes)
    original = highres.spread(rgba[..., :3].astype(np.float32) / 255, rgba[..., 3] > 100)
    color = restore_texture(np.asarray(color.convert("RGB"), np.float32) / 255, original)
    color = Image.fromarray((color * 255 + 0.5).astype(np.uint8))
    if opacity:
        color.putalpha(opacity)
    cut = 3 * highres.FACTOR
    return color.convert("RGBA").crop((cut, cut, cut + CELL, cut + CELL))


def remove_dither(picture: Image.Image) -> Image.Image:
    """Some originals only have 256 colors, with patterns of dots in place of the others. Smooths areas without edges,
    such as the sky. The earth has a grain of its own, which is not as fine as the dots, and stays."""
    rgb = np.asarray(picture.convert("RGB"), np.float32) / 255
    smooth = np.stack([gaussian_filter(rgb[..., i], 0.85) for i in range(3)], -1)
    wide = np.stack([gaussian_filter(rgb[..., i], 1.6) for i in range(3)], -1)
    # In a dithered area, the dots disappear in the mean of a few pixels
    difference = np.abs(smooth - wide).max(2)
    structure = np.sqrt(gaussian_filter(difference ** 2, 1.5))[..., None]
    share = np.clip((0.021 - structure) / 0.01, 0, 1)
    result = rgb + share * (smooth * 0.5 + wide * 0.5 - rgb)
    return Image.fromarray((result * 255 + 0.5).astype(np.uint8)).convert("RGBA")


def create_title(title: Image.Image, colors: highres.Network, shapes: highres.Network) -> Image.Image:
    if title.width * 3 > title.height * 4:
        width = title.height * 4 // 3
        title = title.crop(((title.width - width) // 2, 0, (title.width + width) // 2, title.height))
    rgba = np.asarray(title)
    original = rgba[..., :3].astype(np.float32) / 255
    color, opacity = highres.create(rgba, colors, shapes)
    color = np.asarray(color, np.float32) / 255
    if opacity:
        original = highres.spread(original, rgba[..., 3] > 100)
    else:
        # One network draws clear edges, the other one leaves the earth as it is
        color = highres.correct((color + np.asarray(highres.create(rgba, shapes, shapes)[0], np.float32) / 255) / 2, original)
    if color.shape[1] < TITLE_SIZE[0]:
        color = shapes(color, np.ones(color.shape[:2], bool))
    color = restore_texture(resize(color, TITLE_SIZE, Image.Resampling.LANCZOS).clip(0, 1), original, clear_edges=True)
    result = Image.fromarray((color * 255 + 0.5).astype(np.uint8))
    if opacity:
        result.putalpha(opacity.resize(TITLE_SIZE, Image.Resampling.LANCZOS))
    return result


def write_sheets(folder: Path, pairs: list[tuple[str, Image.Image, Image.Image]]) -> None:
    """The original is on the left"""
    folder.mkdir(parents=True, exist_ok=True)
    for number in range(0, len(pairs), 12):
        sheet = Image.new("RGB", (2000, 1520), (60, 70, 90))
        for index, (name, *pictures) in enumerate(pairs[number:number + 12]):
            x, y = index % 3 * 667, index // 3 * 380
            for side, picture in enumerate(pictures):
                picture = picture.convert("RGBA").resize((330, 330 * picture.height // picture.width), Image.Resampling.BICUBIC)
                sheet.paste(picture, (x + side * 332, y), picture)
            ImageDraw.Draw(sheet).text((x + 4, y + 334), name)
        sheet.save(folder / f"{number // 12:02}.png")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--content", type=Path, default=ROOT / "build/content", help="the game content")
    parser.add_argument("--models", type=Path, required=True)
    parser.add_argument("--compare", type=Path, help="folder for sheets with the originals and the new pictures")
    parser.add_argument("--only", help="only the title picture with this name, such as Worlds_Goldmine; repeat with commas. "
                                           "\"icons\" stands for all icons")
    args = parser.parse_args()
    colors, shapes = (highres.Network(args.models / f"{name}.pth") for name in ("RealESRGAN_x4plus", "realesr-general-x4v3"))

    standard = Image.open(ROOT / "planet/Graphics.c4g/StartupScenSelIcons.png").convert("RGBA")
    originals = [standard.crop((x, 0, x + ICON_SIZE, ICON_SIZE)) for x in range(0, standard.width, ICON_SIZE)]
    names = [f"Standard icon {index}" for index in range(len(originals))]
    lines, titles = [HEADER], []
    pictures = TARGET / "RoundPictures.c4g"
    pictures.mkdir(exist_ok=True)

    folders = sorted(args.content.glob("*.c4f"))
    rounds = [(folder, path) for folder in folders for path in sorted([*folder.glob("*.c4s"), *(ROOT / "planet" / folder.name).glob("*.c4s")])]
    for folder, path in rounds:
        if icon := find_file(path, "icon.png"):
            number = len(originals)
            originals.append(Image.open(icon).convert("RGBA"))
            names.append(f"{folder.name}/{path.name}")
        else:
            core = (path / "Scenario.txt").read_text(encoding="latin-1")
            number = int(match[1]) if (match := re.search(r"^Icon=(\d+)", core, re.MULTILINE)) else 0
        lines.append(f"{folder.name}/{path.name} {number}")
    for name, path in [(folder.stem, folder) for folder in folders] + [(f"{folder.stem}_{path.stem}", path) for folder, path in rounds]:
        if args.only and name not in args.only.split(","):
            continue
        if not (file := find_file(path, "title.png")):
            print(f"{name} has no picture")
            continue
        original = Image.open(file)
        original = remove_dither(original) if original.mode == "P" else original.convert("RGBA")
        original = original.crop((0, 0, original.width - TRIM.get(name, 0), original.height))
        title = create_title(original, colors, shapes)
        for old in pictures.glob(f"{name}.*"):
            old.unlink()
        if title.mode == "RGBA":
            title.save(pictures / f"{name}.png", optimize=True)
        else:
            title.save(pictures / f"{name}.jpg", quality=80, optimize=True)
        titles.append((name, original, title))
        print(name, flush=True)
    if args.only and "icons" not in args.only.split(","):
        return

    icons = [create_icon(icon, colors, shapes) for icon in originals]
    sheet = Image.new("RGBA", (COLUMNS * CELL, -(-len(icons) // COLUMNS) * CELL))
    for index, icon in enumerate(icons):
        sheet.paste(icon, (index % COLUMNS * CELL, index // COLUMNS * CELL))
    sheet.save(TARGET / "ScenarioIcons.png", optimize=True)
    (TARGET / "ScenarioIcons.txt").write_text("\n".join(lines) + "\n", encoding="ascii")
    if args.compare:
        write_sheets(args.compare, titles)
        cut = ICON_MARGIN * highres.FACTOR
        write_sheets(args.compare / "icons", [(name, original, icon.crop((cut, cut, CELL - cut, CELL - cut)))
                                              for name, original, icon in zip(names, originals, icons)])


if __name__ == "__main__":
    main()
