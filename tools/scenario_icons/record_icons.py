#!/usr/bin/env python3
"""Record the pictures of the rounds in the scenario selection from the game itself.

Every round of the game content that scenes.json names is started and stopped after a few seconds. The engine
then saves a picture of its whole landscape, and the part that scenes.json chooses becomes the picture of the round.
All pictures are in planet/Mobile.c4g/ScenarioIcons.png; ScenarioIcons.txt tells which round each belongs to.
A wider part around it becomes the large picture next to the description, in planet/Mobile.c4g/RoundPictures.c4g.
Folders show four of their rounds there. All of this is written by this script; do not edit them by hand. The game content itself stays as it is, because devices
with different content cannot play together.

scenes.json has these values for each round:
  part      left, top and width of the square part, in pixels of the landscape
  title     left, top and width of the large picture, which is 4:3; around the middle of part if not given
  icon      number of the standard icon (Icon= in Scenario.txt) that the picture stands for in rounds without one
  players   how many players take part, 1 if not given
  seed      for landscapes that are created at random, 1 if not given
  frame     when the picture is taken, 150 if not given (36 are a second)
  script    C4Script that sets the scene at the beginning

The game runs with the detailed graphics in highres.

Needs a build for Linux, the game content (tools/pack_game_data.py puts it into build/content), Pillow, xdotool,
openbox and an X server with OpenGL. The engine does not run as root.

  tools/scenario_icons/record_icons.py --jobs 3 --keep /tmp/landscapes

Name rounds to record only these, such as Worlds.c4f/Goldmine.c4s. The pictures of the others are taken from --keep,
a folder for the pictures of the landscapes. After a change of "part" alone, --crop does without the game.
"""
from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import queue
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(REPO / "tools"))
import pack_game_data  # noqa: E402

TARGET = REPO / "planet" / "Mobile.c4g"
SIZE = 128  # of a picture, the same as in C4Startup.cpp
MARGIN = 2  # empty, so that the edges are smooth and neighbours do not shine through
RADIUS = 26
COLUMNS = 10
TITLE_SIZE = (640, 480)  # of the large pictures
TITLE_WIDTH = (240, 340)  # least and most of the landscape that they show
TITLE_GAP = 8  # between the four rounds of a folder
LOADING_TIME = 8  # seconds, for the detailed graphics
SCALE = 2  # pixels for each pixel of the landscape
FIRST_DISPLAY = 60
COLORS = (0x2f5bd0, 0xd03030, 0x30a030, 0xe0c020)

CONFIG = """[General]
Language="DE,US"
LanguageEx="DE,US"
FirstStart=false

[Graphics]
ResolutionX=900
ResolutionY=600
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

HEADER = """# The rounds in ScenarioIcons.png, row by row. The number is the standard icon that a picture stands for in other rounds.
# Written by tools/scenario_icons/record_icons.py from tools/scenario_icons/scenes.json. Do not edit."""


def prepare_round(folder: Path, scene: dict) -> None:
    """Lets a copy of the round begin the same way every time, and stop for the picture"""
    core = folder / "Scenario.txt"
    text = core.read_bytes().decode("latin1")
    core.write_bytes(re.sub(r"^MissionAccess=.*\n", "", text, flags=re.M).encode("latin1"))
    # Without this file, the engine takes the time as the seed
    (folder / "Parameters.txt").write_text(f"[Parameters]\nRandomSeed={scene.get('seed', 1)}\nControlRate=1\n")

    script = next((path for path in folder.iterdir() if path.name.lower() == "script.c"), folder / "Script.c")
    text = script.read_bytes().decode("latin1") if script.exists() else ""
    begin = 'AddEffect("RecordIcon", 0, 1, 1);'
    text, found = re.subn(r"^(\s*(?:public |protected |private )?(?:func )?Initialize\s*(?:\([^)]*\)\s*\{|:))", rf"\1 {begin} ", text, count=1, flags=re.M)
    if not found:
        text += f"\nfunc Initialize() {{ {begin} return(1); }}\n"
    text += f"""
global func FxRecordIconTimer(object pTarget, int iNumber, int iTime)
{{
	if (iTime == 20) {{ {scene.get('script', '').replace("'", '"')} }}
	if (iTime == {scene.get('frame', 150)}) {{ Log("RecordIcon"); PauseGame(); }}
}}
"""
    script.write_bytes(text.encode("latin1"))


def prepare_game(folder: Path, content: Path, highres: Path, name: str, scene: dict) -> list[str]:
    (folder / highres.name).symlink_to(highres)
    for group in ("Graphics.c4g", "System.c4g", "Mobile.c4g"):
        (folder / group).symlink_to(REPO / "planet" / group)
    parent = name.split("/")[0]
    for path in content.iterdir():
        if path.suffix in (".c4d", ".c4f", ".c4g") and path.name not in ("Music.c4g", parent):
            (folder / path.name).symlink_to(path)
    (folder / parent).mkdir()
    for path in (content / parent).iterdir():
        if path.suffix != ".c4s":
            (folder / parent / path.name).symlink_to(path)
    source = content / name
    shutil.copytree(source if source.exists() else REPO / "planet" / name, folder / name)
    prepare_round(folder / name, scene)
    (folder / "home" / ".legacyclonk").mkdir(parents=True)
    (folder / "home" / ".legacyclonk" / "config").write_text(CONFIG)
    players = []
    for number in range(scene.get("players", 1)):
        player = folder / f"Player{number}.c4p"
        player.mkdir()
        (player / "Player.txt").write_text(
            f'[Player]\nName="Player {number}"\n\n[Preferences]\nColor={number}\nColorDw={COLORS[number]}\nControl={number}\nAutoStopControl=1\nMouse=0\n')
        players.append(player.name)
    return players


def record(name: str, scene: dict, engine: Path, content: Path, highres: Path, display: int, target: Path) -> None:
    with tempfile.TemporaryDirectory(prefix="legacyclonk-icon-") as temporary:
        folder = Path(temporary)
        players = prepare_game(folder, content, highres, name, scene)
        (folder / "clonk").symlink_to(engine)
        environment = dict(os.environ, HOME=str(folder / "home"), DISPLAY=f":{display}", SDL_AUDIODRIVER="dummy",
                           LEGACYCLONK_DISPLAY_SCALE=str(SCALE), LEGACYCLONK_HIDE_DISPLAY="1")
        output = folder / "output.txt"
        with open(output, "w") as log:
            game = subprocess.Popen(["./clonk", "/fullscreen", "/nonetwork", name, *players], cwd=folder, env=environment, stdout=log, stderr=log)
        try:
            pressed, warm, deadline = 0.0, False, time.monotonic() + 180
            while True:
                time.sleep(0.3)
                text = output.read_text(errors="replace")
                if game.poll() is not None or time.monotonic() > deadline:
                    raise RuntimeError(f"{name}: there is no picture\n{text[-1500:]}")
                pictures = list(folder.rglob("Screenshot*.png"))
                if len(pictures) > warm and sum("Screenshot" in line for line in text.splitlines()) > warm:  # the engine logs it when the file is complete
                    if warm:
                        shutil.move(max(pictures, key=lambda path: path.stat().st_mtime_ns), target)
                        return
                    # The first picture only makes the engine load the detailed graphics of everything in it
                    warm, pressed = True, time.monotonic() - 15 + LOADING_TIME
                if "RecordIcon" in text and time.monotonic() - pressed > 15:
                    time.sleep(0.5)
                    subprocess.run(["xdotool", "key", "ctrl+F9"], env=environment, check=False)
                    pressed = time.monotonic()
        finally:
            game.kill()
            game.wait()


def record_all(scenes: dict[str, dict], engine: Path, content: Path, highres: Path, folder: Path, jobs: int) -> None:
    servers, displays = [], queue.Queue()
    try:
        for display in range(FIRST_DISPLAY, FIRST_DISPLAY + jobs):
            servers.append(subprocess.Popen(["Xvfb", f":{display}", "-screen", "0", "1800x1200x24"], stderr=subprocess.DEVNULL))
            displays.put(display)
        time.sleep(2)
        for display in range(FIRST_DISPLAY, FIRST_DISPLAY + jobs):
            servers.append(subprocess.Popen(["openbox"], env=dict(os.environ, DISPLAY=f":{display}"), stderr=subprocess.DEVNULL))

        def work(name: str) -> None:
            display = displays.get()
            try:
                record(name, scenes[name], engine, content, highres, display, landscape_file(folder, name))
                print(name, flush=True)
            finally:
                displays.put(display)

        with ThreadPoolExecutor(jobs) as pool:
            list(pool.map(work, scenes))
    finally:
        for server in reversed(servers):
            server.terminate()
            server.wait()


def landscape_file(folder: Path, name: str) -> Path:
    return folder / (name.replace("/", "_") + ".png")


def make_picture(landscape: Path, part: list[int]):
    """The part of the landscape with round corners and a fine bright rim"""
    from PIL import Image, ImageChops, ImageDraw
    x, y, width = (value * SCALE for value in part)
    with Image.open(landscape) as image:
        if x < 0 or y < 0 or x + width > image.width or y + width > image.height:
            raise ValueError(f"{landscape.name}: {part} is not inside of the landscape of {image.width // SCALE}x{image.height // SCALE}")
        inner = SIZE - 2 * MARGIN
        scene = image.convert("RGB").crop((x, y, x + width, y + width)).resize((inner, inner), Image.Resampling.LANCZOS)

    def rounded(inset: float):
        fine = 8
        mask = Image.new("L", (inner * fine, inner * fine), 0)
        ImageDraw.Draw(mask).rounded_rectangle([inset * fine, inset * fine, (inner - inset) * fine - 1, (inner - inset) * fine - 1], (RADIUS - inset) * fine, fill=255)
        return mask.resize((inner, inner), Image.Resampling.LANCZOS)
    outside = rounded(0)
    rim = ImageChops.subtract(outside, rounded(2)).point(lambda value: value * 45 // 100)
    scene.paste((255, 255, 255), (0, 0), rim)
    # The color continues under the transparent edge. Otherwise it would become dark when the picture is scaled.
    picture = scene.resize((SIZE, SIZE), Image.Resampling.BILINEAR).convert("RGBA")
    picture.paste(scene, (MARGIN, MARGIN))
    alpha = Image.new("L", (SIZE, SIZE), 0)
    alpha.paste(outside, (MARGIN, MARGIN))
    picture.putalpha(alpha)
    return picture


def make_title(landscape: Path, scene: dict):
    from PIL import Image
    with Image.open(landscape) as image:
        if "title" in scene:
            left, top, width = scene["title"]
        else:
            x, y, size = scene["part"]
            width = min(max(size * 2, TITLE_WIDTH[0]), TITLE_WIDTH[1], image.width // SCALE, image.height // SCALE * 4 // 3)
            left, top = x + size / 2 - width / 2, y + size / 2 - width * 3 / 8
        height = width * 3 / 4
        left = min(max(left, 0), image.width / SCALE - width)
        top = min(max(top, 0), image.height / SCALE - height)
        box = [round(value * SCALE) for value in (left, top, left + width, top + height)]
        return image.convert("RGB").crop(box).resize(TITLE_SIZE, Image.Resampling.LANCZOS)


def write_titles(folder: Path, scenes: dict[str, dict]) -> int:
    from PIL import Image, ImageOps
    target = TARGET / "RoundPictures.c4g"
    target.mkdir(exist_ok=True)
    for old in target.glob("*.jpg"):
        old.unlink()
    parents: dict[str, list] = {}
    with ThreadPoolExecutor() as pool:
        titles = list(pool.map(lambda name: make_title(landscape_file(folder, name), scenes[name]), scenes))
    for name, picture in zip(scenes, titles):
        parent, round_name = (part.rsplit(".", 1)[0] for part in name.split("/"))
        picture.save(target / f"{parent}_{round_name}.jpg", quality=82, optimize=True)
        parents.setdefault(parent, []).append(picture)
    for parent, pictures in parents.items():
        chosen = [pictures[index * len(pictures) // 4] for index in range(4)] if len(pictures) >= 4 else pictures
        sheet = Image.new("RGB", TITLE_SIZE, (20, 28, 40))
        width, height = ((value - TITLE_GAP) // 2 for value in TITLE_SIZE)
        for index, picture in enumerate(chosen):
            # the last one of an odd number takes the whole row
            wide = index == len(chosen) - 1 and index % 2 == 0
            size = (TITLE_SIZE[0] if wide else width, height)
            sheet.paste(ImageOps.fit(picture, size, Image.Resampling.LANCZOS), (index % 2 * (width + TITLE_GAP), index // 2 * (height + TITLE_GAP)))
        sheet.save(target / f"{parent}.jpg", quality=82, optimize=True)
    return sum(path.stat().st_size for path in target.iterdir())


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("rounds", nargs="*", help="only these rounds")
    parser.add_argument("--engine", type=Path, default=REPO / "build" / "clonk")
    parser.add_argument("--content", type=Path, default=REPO / "build" / "content")
    parser.add_argument("--jobs", type=int, default=2, help="how many games run at the same time")
    parser.add_argument("--keep", type=Path, help="folder for the pictures of the landscapes")
    parser.add_argument("--crop", action="store_true", help="only cut the pictures in --keep again")
    args = parser.parse_args()
    scenes = json.loads((HERE / "scenes.json").read_text(encoding="utf-8"))
    for name in args.rounds:
        if name not in scenes:
            parser.error(f"scenes.json does not have {name}")
    if (args.rounds or args.crop) and not args.keep:
        parser.error("the pictures of the other rounds are needed, see --keep")
    content = args.content.resolve()
    missing = [f"{path.parent.name}/{path.name}" for path in sorted(content.glob("*.c4f/*.c4s")) if f"{path.parent.name}/{path.name}" not in scenes]
    if missing:
        print("There is no scene for", ", ".join(missing), file=sys.stderr)

    from PIL import Image
    with tempfile.TemporaryDirectory(prefix="legacyclonk-landscapes-") as temporary:
        folder = args.keep or Path(temporary)
        folder.mkdir(parents=True, exist_ok=True)
        if not args.crop:
            with tempfile.TemporaryDirectory(prefix="legacyclonk-highres-") as packed:
                highres = Path(packed) / pack_game_data.HIGHRES
                pack_game_data.write_highres({path.name: path for path in content.iterdir() if path.is_dir()}, highres)
                highres.parent.chmod(0o755)
                record_all({name: scene for name, scene in scenes.items() if not args.rounds or name in args.rounds},
                           args.engine.resolve(), content, highres, folder, args.jobs)
        sheet = Image.new("RGBA", (COLUMNS * SIZE, -(-len(scenes) // COLUMNS) * SIZE))
        lines = [HEADER]
        title_size = write_titles(folder, scenes)
        for index, (name, scene) in enumerate(scenes.items()):
            sheet.paste(make_picture(landscape_file(folder, name), scene["part"]), (index % COLUMNS * SIZE, index // COLUMNS * SIZE))
            lines.append(f"{name} {scene['icon']}" if "icon" in scene else name)
    sheet.save(TARGET / "ScenarioIcons.png", optimize=True)
    (TARGET / "ScenarioIcons.txt").write_text("\n".join(lines) + "\n", encoding="ascii")
    print(f"{len(scenes)} pictures, {(TARGET / 'ScenarioIcons.png').stat().st_size // 1024} KB, large ones {title_size // 1024} KB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
