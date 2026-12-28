#!/usr/bin/env python3
"""Record the animated scenes of the touch gestures in the help from the game itself.

The engine plays each scene of gestures.json on a small stage (Gestures.c4s) and is operated with the
gestures that the help shows: the same path of the finger moves the Clonk here and is drawn there.
Fingers, stick and menus are not part of the pictures; C4HelpSceneView.cpp draws them.

Each scene becomes one JPEG in planet/Mobile.c4g: the whole picture of the beginning, and below it
only those parts of the following pictures that differ from it. HelpScenes.txt tells when to show them.
Both are written by this script; do not edit them by hand.

Needs a build for Linux, the game content (https://github.com/legacyclonk/content), Pillow, NumPy, ffmpeg
and an X display of the size of the pictures with OpenGL ES and XTest:

  xvfb-run -s "-screen 0 1120x520x24" python3 tools/help/record_gestures.py --engine build/clonk --content ../content

A mouse stands in for the finger, so one finger can be recorded at a time. If a scene needs a second one,
"script" of the scene lets the Clonk do what it brings about.
Name scenes to record only these, such as Touch_Throw. With --check, nothing is recorded; it is only
checked that every scene is complete.
"""
from __future__ import annotations

import argparse
import ctypes
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
PICTURES = REPO / "planet" / "Mobile.c4g"
TEXT = PICTURES / "HelpScenes.txt"

SIZE = (1120, 520)  # of the pictures and of the window
STAGE = (280, 130)  # landscape pixels
GROUND = 105
MAP_ZOOM = 5
POINT = 1.38  # pixels per density-independent point, as if the scene filled the screen of a phone
FPS = 19
BLOCK = 16  # of JPEG: parts at multiples of it look the same as in the whole picture
SHEET_WIDTH = 2048  # every device can use textures of this width
KINDS = ("stick", "tap", "hold", "swipe", "aim", "jump", "drag")
EARTH = 31  # Earth-Rough in TEXMAP.TXT
WITHOUT_SCENE = {"Touch_Commands", "Touch_Words"}

CONFIG = """[General]
Language="DE,US"
LanguageEx="DE,US"
FirstStart=false

[Graphics]
ResolutionX={0}
ResolutionY={1}
Scale=100
DisplayMode=Window
ShowCrewNames=false
ShowCrewCNames=false

[Sound]
Sound=false
Music=false

[Network]
AutomaticUpdate=false
"""

HEADER = """# Animated scenes of the touch gestures in the help (C4HelpScene), one for each entry of Help.txt with this name.
# Written by tools/help/record_gestures.py from tools/help/gestures.json. Do not edit.
# Finger: kind, then time (ms) and position of each point. View: time, centre and zoom (percent). Menu: from, to.
# Part: x, y, width, height in the picture. Frame: time, then number and position of each part."""


class Mouse:
    """Moves the pointer of the X display"""

    def __init__(self) -> None:
        self.x11 = ctypes.CDLL("libX11.so.6")
        self.test = ctypes.CDLL("libXtst.so.6")
        self.x11.XOpenDisplay.restype = ctypes.c_void_p
        self.display = ctypes.c_void_p(self.x11.XOpenDisplay(None))
        if not self.display:
            raise RuntimeError("There is no X display")

    def move(self, x: int, y: int) -> None:
        self.test.XTestFakeMotionEvent(self.display, -1, x, y, ctypes.c_ulong(0))
        self.x11.XFlush(self.display)

    def press(self, down: bool) -> None:
        self.test.XTestFakeButtonEvent(self.display, 1, int(down), ctypes.c_ulong(0))
        self.x11.XFlush(self.display)


def position(path: list[list[int]], at: float) -> tuple[int, int]:
    for (t0, x0, y0), (t1, x1, y1) in zip(path, path[1:]):
        if at <= t1:
            part = max(at - t0, 0) / max(t1 - t0, 1)
            return round(x0 + (x1 - x0) * part), round(y0 + (y1 - y0) * part)
    return path[-1][1], path[-1][2]


def touch(fingers: list[dict], start: float, mouse: Mouse) -> None:
    """Play the paths of the fingers in real time, one after the other"""
    for finger in fingers:
        path = finger["path"]
        while (time.monotonic() - start) * 1000 < path[0][0]:
            time.sleep(0.004)
        mouse.move(*position(path, 0))
        mouse.press(True)
        while (at := (time.monotonic() - start) * 1000) < path[-1][0]:
            mouse.move(*position(path, at))
            time.sleep(0.008)
        mouse.move(*path[-1][1:])
        mouse.press(False)


def make_landscape(scene: dict, target: Path) -> None:
    """The ground, with a step or a cliff if the scene needs one"""
    import numpy as np
    from PIL import Image
    pixels = np.zeros((STAGE[1] // MAP_ZOOM, STAGE[0] // MAP_ZOOM), dtype=np.uint8)
    for column in range(pixels.shape[1]):
        top = next((y for x0, x1, y in scene.get("ground", []) if x0 <= column * MAP_ZOOM < x1), scene.get("level", GROUND))
        pixels[top // MAP_ZOOM:, column] = 128 + EARTH
    image = Image.fromarray(pixels, "P")
    image.putpalette(bytes(range(256)) * 3)
    image.save(target)


def prepare_game(folder: Path, content: Path, scene: dict) -> None:
    for name in ("Graphics.c4g", "System.c4g", "Mobile.c4g"):
        (folder / name).symlink_to(REPO / "planet" / name)
    for name in ("Objects.c4d", "Material.c4g", "Sound.c4g", "Music.c4g"):
        if (content / name).exists():
            (folder / name).symlink_to((content / name).resolve())
    (folder / "home" / ".legacyclonk").mkdir(parents=True)
    (folder / "home" / ".legacyclonk" / "config").write_text(CONFIG.format(*(round(length / POINT) for length in SIZE)))
    player = folder / "Help.c4p"
    player.mkdir()
    (player / "Player.txt").write_text("[Player]\nName=\"Clonk\"\n\n[Preferences]\nColor=0\nColorDw=2644700\nControl=0\nAutoStopControl=1\nMouse=1\n")
    stage = folder / "Gestures.c4s"
    shutil.copytree(HERE / "Gestures.c4s", stage)
    make_landscape(scene, stage / "Map.bmp")
    script = stage / "Script.c"
    script.write_text(script.read_text() + "\nfunc PrepareScene()\n{\n\tg_iGround = " + str(scene.get("level", GROUND)) + ";\n\t" + scene["prepare"].replace("'", '"') + "\n}\n"
                      + "\nfunc PlayScene(int iTime)\n{\n\t" + scene.get("script", "") + "\n}\n")


def record(name: str, scene: dict, engine: Path, content: Path, mouse: Mouse) -> list[tuple[int, "np.ndarray"]]:
    """Pictures of the scene with their time in milliseconds"""
    import numpy as np
    with tempfile.TemporaryDirectory() as temporary:
        folder = Path(temporary)
        prepare_game(folder, content, scene)
        (folder / "clonk").symlink_to(engine)
        environment = dict(os.environ, HOME=str(folder / "home"), SDL_AUDIODRIVER="dummy", LEGACYCLONK_TOUCH="1", LEGACYCLONK_DISPLAY_SCALE=str(POINT), LEGACYCLONK_HIDE_DISPLAY="1")
        mouse.move(560, 60)
        log = open(folder / "output.txt", "w")
        game = subprocess.Popen(["./clonk", "/fullscreen", "Gestures.c4s", "Help.c4p"], cwd=folder, env=environment, stdout=log, stderr=log)
        grab = None
        try:
            time.sleep(9)
            if game.poll() is not None:
                raise RuntimeError((folder / "output.txt").read_text())
            grab = subprocess.Popen(
                ["ffmpeg", "-loglevel", "error", "-f", "x11grab", "-draw_mouse", "0", "-framerate", str(2 * FPS), "-video_size", f"{SIZE[0]}x{SIZE[1]}",
                 "-i", f"{os.environ['DISPLAY']}+0,0", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], stdout=subprocess.PIPE)
            frames = []
            length = SIZE[0] * SIZE[1] * 3
            grab.stdout.read(length)
            start = time.monotonic()
            player = None
            if not scene.get("still"):
                player = threading.Thread(target=touch, args=([finger for finger in scene["fingers"] if not finger.get("scripted")], start, mouse))
                player.start()
            next_time = 0
            while next_time < scene["length"]:
                data = grab.stdout.read(length)
                at = (time.monotonic() - start) * 1000
                if at >= next_time:
                    frames.append((round(at), np.frombuffer(data, dtype=np.uint8).reshape(SIZE[1], SIZE[0], 3)))
                    next_time += 1000 / FPS
                    if scene.get("still"):
                        break
            if player:
                player.join()
        finally:
            for process in (grab, game):
                if process:
                    process.kill()
                    process.wait()
            log.close()
    print(f"{name}: {len(frames)} pictures")
    return frames


def changed_parts(picture, base) -> list[tuple[int, int, int, int]]:
    """Rectangles (left, top, right, bottom) of whole blocks that contain everything that differs"""
    import numpy as np
    different = (np.abs(picture.astype(np.int16) - base).max(axis=2) > 6)
    # What is at the border of a part must be the same as around it, or the border would be visible.
    grown = different.copy()
    for shift in (1, 2, 3):
        grown[shift:] |= different[:-shift]
        grown[:-shift] |= different[shift:]
    sideways = grown.copy()
    for shift in (1, 2, 3):
        sideways[:, shift:] |= grown[:, :-shift]
        sideways[:, :-shift] |= grown[:, shift:]
    rows, columns = -(-SIZE[1] // BLOCK), SIZE[0] // BLOCK
    padded = np.zeros((rows * BLOCK, SIZE[0]), dtype=bool)
    padded[:SIZE[1]] = sideways
    blocks = padded.reshape(rows, BLOCK, columns, BLOCK).any(axis=(1, 3))
    parts = [(int(x), int(y), int(x) + 1, int(y) + 1) for y, x in zip(*np.nonzero(blocks))]

    def area(part):
        return (part[2] - part[0]) * (part[3] - part[1])
    # Join parts as long as this adds little that has not changed.
    joined = True
    while joined:
        joined = False
        result: list[tuple[int, int, int, int]] = []
        for part in parts:
            for index, other in enumerate(result):
                union = (min(part[0], other[0]), min(part[1], other[1]), max(part[2], other[2]), max(part[3], other[3]))
                if area(union) <= area(part) + area(other) + 6:
                    result[index] = union
                    joined = True
                    break
            else:
                result.append(part)
        parts = result
    return [(x0 * BLOCK, y0 * BLOCK, x1 * BLOCK, min(y1 * BLOCK, SIZE[1])) for x0, y0, x1, y1 in parts]


def pack(frames: list[tuple[int, "np.ndarray"]]):
    """The sheet with all parts, the parts and the frames"""
    import numpy as np
    from PIL import Image
    base = frames[0][1]
    parts, pictures, known, shown = [], [], {}, []
    for at, picture in frames:
        frame = []
        for x0, y0, x1, y1 in changed_parts(picture, base):
            piece = picture[y0:y1, x0:x1]
            key = (piece.shape, piece.tobytes())
            if key not in known:
                known[key] = len(pictures)
                pictures.append(piece)
            frame.append((known[key], x0, y0))
        if not shown or shown[-1][1] != frame:
            shown.append((at, frame))
    # Highest first, in rows
    places: list[tuple[int, int]] = [(0, 0)] * len(pictures)
    x, y, row = SIZE[0], 0, SIZE[1]
    right = True  # beside the whole picture first
    for index in sorted(range(len(pictures)), key=lambda i: -pictures[i].shape[0]):
        height, width = pictures[index].shape[:2]
        height = -(-height // BLOCK) * BLOCK
        if x + width > SHEET_WIDTH or (right and y + height > SIZE[1]):
            x, y, row, right = 0, -(-(y + row) // BLOCK) * BLOCK, 0, False
        places[index] = (x, y)
        x += width
        row = max(row, height)
    sheet_height = -(-max([SIZE[1]] + [y + p.shape[0] for (_, y), p in zip(places, pictures)]) // BLOCK) * BLOCK
    sheet = np.zeros((sheet_height, SHEET_WIDTH if pictures else SIZE[0], 3), dtype=np.uint8)
    sheet[:SIZE[1], :SIZE[0]] = base
    for (px, py), picture in zip(places, pictures):
        sheet[py:py + picture.shape[0], px:px + picture.shape[1]] = picture
        parts.append((px, py, picture.shape[1], picture.shape[0]))
    return Image.fromarray(sheet), parts, shown


def numbers(values) -> str:
    return ",".join(str(value) for value in values)


def describe(name: str, scene: dict, parts, frames) -> list[str]:
    lines = [f"[{name}]", f"Picture=Help{scene.get('picture', name)}.jpg", f"Size={numbers(SIZE)}", f"Length={scene['length']}"]
    lines += [f"Finger={finger['kind']},{numbers(value for point in finger['path'] for value in point)}" for finger in scene["fingers"]]
    if "view" in scene:
        lines.append("View=" + numbers(round(value * 100) if index == 3 else value for point in scene["view"] for index, value in enumerate(point)))
    if "menu" in scene:
        lines.append("Menu=" + numbers(scene["menu"]))
    lines += [f"Part={numbers(part)}" for part in parts]
    lines += [f"Frame={numbers([at, *(value for part in frame for value in part)])}" for at, frame in frames]
    return lines


def read_sections() -> dict[str, list[str]]:
    sections: dict[str, list[str]] = {}
    if TEXT.exists():
        for line in TEXT.read_text(encoding="utf-8").splitlines():
            if line.startswith("["):
                current = sections[line[1:-1]] = [line]
            elif line and not line.startswith("#"):
                current.append(line)
    return sections


def check(scenes: dict[str, dict]) -> list[str]:
    sections = read_sections()
    entries = re.findall(r"^\[(Touch_\w+)\]", (TEXT.parent / "Help.txt").read_text(encoding="utf-8"), re.M)
    errors = [f"HelpScenes.txt: [{name}] was not recorded" for name in scenes if name not in sections]
    errors += [f"HelpScenes.txt: [{name}] is not in gestures.json" for name in sections if name not in scenes and name not in WITHOUT_SCENE]
    errors += [f"Help.txt: there is no scene for [{name}]" for name in entries if name not in scenes and name not in WITHOUT_SCENE]
    errors += [f"Help.txt: the scene {name} has no entry" for name in scenes if name not in entries]
    for name, scene in scenes.items():
        errors += [f"gestures.json: {name} has a finger of an unknown kind" for finger in scene["fingers"] if finger["kind"] not in KINDS]
        # The help must not show another gesture than the one that was recorded.
        manual = [line for line in describe(name, scene, [], [])]
        if [line for line in sections.get(name, []) if not line.startswith(("Part=", "Frame="))] not in ([], manual):
            errors.append(f"gestures.json: {name} has changed since it was recorded")
        if not (PICTURES / f"Help{scene.get('picture', name)}.jpg").is_file():
            errors.append(f"Mobile.c4g: the picture of {name} is missing")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("scenes", nargs="*", help="only these scenes")
    parser.add_argument("--check", action="store_true", help="only check that all scenes are there")
    parser.add_argument("--engine", type=Path, default=REPO / "build" / "clonk")
    parser.add_argument("--content", type=Path, default=REPO.parent / "content")
    args = parser.parse_args()
    scenes = json.loads((HERE / "gestures.json").read_text(encoding="utf-8"))
    for name in args.scenes:
        if name not in scenes:
            parser.error(f"there is no scene {name}")
    if not args.check:
        sections = read_sections()
        mouse = Mouse()
        for name, scene in scenes.items():
            if args.scenes and name not in args.scenes:
                continue
            parts, frames = [], []
            if "prepare" in scene:
                sheet, parts, frames = pack(record(name, scene, args.engine.resolve(), args.content.resolve(), mouse))
                path = PICTURES / f"Help{name}.jpg"
                sheet.save(path, quality=88, subsampling=0, optimize=True)
                print(f"  {sheet.width}x{sheet.height}, {len(parts)} parts, {path.stat().st_size // 1024} KB")
            sections[name] = describe(name, scene, parts, frames)
        TEXT.write_text("\n\n".join([HEADER, *("\n".join(sections[name]) for name in scenes if name in sections)]) + "\n", encoding="utf-8")
    errors = check(scenes)
    for error in errors:
        print(error, file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
