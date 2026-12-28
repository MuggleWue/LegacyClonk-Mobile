#!/usr/bin/env python3
"""Packs the game data for the apps: the groups of planet/ and the game content.

The game content is https://github.com/legacyclonk/content at the commit below. It is downloaded to
build/content unless --content names a copy. MIDI music is replaced (see tools/music), and the
exercises for touch screens are added to the tutorial.

Usage:
    tools/pack_game_data.py --directory FOLDER    the groups as files (iOS/iPadOS, Sailfish OS)
    tools/pack_game_data.py --android ASSETS      game-data.zip, game-data.version and menu/

The groups are the same as those of c4group. This script does without, because the compiler that the
engine needs is not available everywhere. The times in the groups are always the same, so the same data
results in the same files.
"""

import argparse
import hashlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONTENT_URL = "https://github.com/legacyclonk/content"
CONTENT_COMMIT = "bcfdcbe3b9c86c2574d301cc74fbbb6e9b33ef75"
CONTENT_TIME = 1785672636

ENGINE_GROUPS = ("Graphics.c4g", "Mobile.c4g", "System.c4g")
# Its music is a folder: the engine keeps packed music in memory, but reads files bit by bit.
MUSIC = "Music.c4g"
CONTENT_GROUPS = (
    "Fantasy.c4d", "Fantasy.c4f", "FarWorlds.c4d", "FarWorlds.c4f", "Hazard.c4d", "Hazard.c4f", "Knights.c4d",
    "Knights.c4f", "Material.c4g", "Melees.c4f", "Missions.c4f", "Objects.c4d", "Races.c4f", "Sound.c4g",
    "Tutorial.c4f", "Western.c4d", "Western.c4f", "Worlds.c4f",
)
# Shown while the data is unpacked, see StartActivity.kt
MENU_FILES = {
    "background.png": "Graphics.c4g/LoaderGoldmine1.png",
    "logo.png": "Graphics.c4g/Logo.png",
}

# Pictures with four times the resolution, see tools/highres and src/C4SharpGraphics.cpp
HIGHRES = "HighRes.dat"
HIGHRES_MAGIC = b"LCSHARP1"

MAGIC = b"\x1e\x8c"
HEADER_ID = b"RedWolf Design GrpFolder"
MAKER = b"LegacyClonk Mobile"
CRC_NEW = 2


def read_sort_lists() -> list[tuple[re.Pattern, list[re.Pattern]]]:
    """The order of the files in a group matches the order in which the engine reads them."""

    def wildcard(pattern: str) -> re.Pattern:
        return re.compile("".join({"*": ".*", "?": "."}.get(c, re.escape(c)) for c in pattern), re.IGNORECASE | re.DOTALL)

    source = (ROOT / "src/C4Components.h").read_text(encoding="utf-8").replace("\\\n", " ")
    macros = {}

    def evaluate(expression: str) -> str:
        return "".join(part[1:-1] if part.startswith('"') else macros[part] for part in re.findall(r'"[^"]*"|\w+', expression))

    for name, value in re.findall(r"^#define[ \t]+(C4(?:CFN|FLS)_\w+)[ \t]+(.+?)[ \t]*(?://.*)?$", source, re.MULTILINE):
        macros[name] = evaluate(value)
    table = re.search(r"C4CFN_FLS\[\] =\s*\{(.*?)nullptr, nullptr", (ROOT / "src/C4Group.cpp").read_text(encoding="utf-8"), re.DOTALL)
    entries = [evaluate(entry) for entry in re.sub(r"//.*", "", table[1]).split(",") if entry.strip()]
    if len(entries) < 20 or len(entries) % 2:
        raise ValueError("The lists in C4Group.cpp and C4Components.h have changed")
    return [(wildcard(group), [wildcard(name) for name in files.split("|")]) for group, files in zip(entries[::2], entries[1::2])]


SORT_LISTS = read_sort_lists()


def scramble(data: bytes) -> bytes:
    result = bytearray(byte ^ 237 for byte in data)
    for i in range(0, len(result) - 2, 3):
        result[i], result[i + 2] = result[i + 2], result[i]
    return bytes(result)


def lower(name: bytes) -> bytes:
    return bytes(c + 32 if 65 <= c <= 90 else c for c in name)


def build_group(folder: Path) -> tuple[bytes, int]:
    """Returns the uncompressed group and its checksum, like C4Group::Save and C4Group::EntryCRC32"""
    files = next((files for group, files in SORT_LISTS if group.fullmatch(folder.name)), [])

    def rank(path: Path) -> int:
        return next((i for i, pattern in enumerate(files) if pattern.fullmatch(path.name)), len(files))

    paths = sorted((path for path in folder.iterdir() if path.name.lower() not in ("cvs", "thumbs.db", ".ds_store")),
                   key=lambda path: (rank(path), lower(path.name.encode())))
    entries, contents, offset, group_crc = [], [], 0, 0
    names = set()
    for path in paths:
        name = path.name.encode()
        if len(name) > 255 or lower(name) in names:
            raise ValueError(f"The name of {path} is too long, or used twice")
        names.add(lower(name))
        if path.is_dir():
            data, crc = build_group(path)
        else:
            data = path.read_bytes()
            crc = zlib.crc32(name, zlib.crc32(data)) if data else 0
        # Packed is only used by old versions
        entries.append(struct.pack("<260s5iIbIb26x", name, 0, path.is_dir(), len(data), 0, offset, CONTENT_TIME, CRC_NEW, crc, 0))
        contents.append(data)
        offset += len(data)
        group_crc ^= crc
    header = struct.pack("<28s3i32s32s2i92x", HEADER_ID, 1, 2, len(entries), MAKER, b"", CONTENT_TIME, 0)
    return scramble(header) + b"".join(entries) + b"".join(contents), group_crc


def pack_group(folder: Path, target: Path) -> None:
    data, _ = build_group(folder)
    compressor = zlib.compressobj(9, zlib.DEFLATED, zlib.MAX_WBITS + 16)
    target.write_bytes(MAGIC + (compressor.compress(data) + compressor.flush())[2:])


def get_content(folder: Path | None) -> Path:
    if folder:
        if not (folder / "Objects.c4d").is_dir():
            raise ValueError(f"{folder} is not the unpacked game content")
        return folder
    folder = ROOT / "build/content"

    def git(*args: str) -> str:
        return subprocess.run(["git", "-C", str(folder), *args], check=True, stdout=subprocess.PIPE, text=True).stdout.strip()

    folder.mkdir(parents=True, exist_ok=True)
    if not (folder / ".git").is_dir():
        git("init", "-q")
        git("remote", "add", "origin", CONTENT_URL)
    if subprocess.run(["git", "-C", str(folder), "rev-parse", "-q", "--verify", "HEAD"], stdout=subprocess.PIPE, text=True,
                      check=False).stdout.strip() != CONTENT_COMMIT:
        print(f"Downloading the game content {CONTENT_COMMIT[:12]}", flush=True)
        git("fetch", "-q", "--depth", "1", "origin", CONTENT_COMMIT)
        git("checkout", "-q", "-f", CONTENT_COMMIT)
    return folder


def check_font(path: Path) -> None:
    """The engine does not start with a damaged font, for example after git has converted its line ends"""
    data = path.read_bytes()
    count = int.from_bytes(data[4:6], "big")
    tables = [struct.unpack_from(">4s3I", data, 12 + 16 * i) for i in range(count)] if len(data) >= 12 + 16 * count else []
    if not tables:
        raise ValueError(f"{path} is not a font")
    for name, checksum, offset, size in tables:
        table = data[offset:offset + size]
        if name == b"head":
            table = table[:8] + bytes(4) + table[12:]  # the checksum of the whole file is not part of it
        table += bytes(-len(table) % 4)
        if offset + size > len(data) or sum(struct.unpack(f">{len(table) // 4}I", table)) & 0xffffffff != checksum:
            raise ValueError(f"{path} is damaged in the table {name.decode(errors='replace')}")


def prepare(content: Path, work: Path) -> dict[str, Path]:
    """Copies the content and changes it for the apps. Returns the folders to be packed."""
    copy = work / "content"
    copy.mkdir()
    for name in (*CONTENT_GROUPS, MUSIC):
        shutil.copytree(content / name, copy / name)
    subprocess.run([sys.executable, str(ROOT / "tools/music/replace_midi.py"), str(copy)], check=True, stdout=subprocess.DEVNULL)
    for path in (ROOT / "planet/Tutorial.c4f").iterdir():
        if (copy / "Tutorial.c4f" / path.name).exists():
            raise ValueError(f"The game content has a {path.name} of its own now")
        shutil.copytree(path, copy / "Tutorial.c4f" / path.name)
    folders = {name: ROOT / "planet" / name for name in ENGINE_GROUPS}
    for folder in folders.values():
        for font in folder.glob("*.ttf"):
            check_font(font)
    folders.update((name, copy / name) for name in CONTENT_GROUPS)
    return folders


def get_picture_size(data: bytes) -> tuple[int, int]:
    if data.startswith(b"\x89PNG"):
        return struct.unpack_from(">II", data, 16)
    # A JPEG has the size in the first frame header
    position = 2
    while not 0xC0 <= data[position + 1] <= 0xC2:
        position += 2 + int.from_bytes(data[position + 2:position + 4], "big")
    height, width = struct.unpack_from(">HH", data, position + 5)
    return width, height


def write_highres(folders: dict[str, Path], target: Path) -> int:
    """Packs the detailed versions of the pictures that are in the game data. Others would never be found."""
    used = {}
    for folder in folders.values():
        for path in folder.rglob("*"):
            if path.suffix.lower() in (".png", ".jpg", ".jpeg"):
                data = path.read_bytes()
                if data.startswith((b"\x89PNG", b"\xff\xd8")):
                    used[zlib.crc32(data), len(data)] = get_picture_size(data)
    entries, contents = [], []
    for path in sorted((ROOT / "highres").glob("*.jpg")):
        checksum, size, part = path.stem.split("-")
        original = used.get((int(checksum, 16), int(size)))
        if not original:
            continue
        color = path.read_bytes()
        opacity = path.with_suffix(".png").read_bytes() if path.with_suffix(".png").exists() else b""
        width, height = get_picture_size(color)
        if ((width, height) not in [(original[0] * factor, original[1] * factor) for factor in (2, 4)]
                or opacity and get_picture_size(opacity) != (width, height)):
            raise ValueError(f"{path} has a wrong size")
        entries.append((int(checksum, 16), int(size), int(part), *original, len(color), len(opacity)))
        contents += [color, opacity]
    offset = len(HIGHRES_MAGIC) + 4 + 32 * len(entries)
    with target.open("wb") as file:
        file.write(HIGHRES_MAGIC + struct.pack("<I", len(entries)))
        for *key, color_size, opacity_size in entries:
            file.write(struct.pack("<8I", *key, offset, color_size, opacity_size))
            offset += color_size + opacity_size
        file.writelines(contents)
    return len(entries)


def write_directory(target: Path, folders: dict[str, Path], music: Path) -> None:
    if target.exists():
        if any(target.iterdir()) and not (target / "System.c4g").exists():
            raise ValueError(f"{target} does not look like packed game data; not replacing it")
        shutil.rmtree(target)
    target.mkdir(parents=True)
    for name, folder in sorted(folders.items()):
        pack_group(folder, target / name)
    shutil.copytree(music, target / MUSIC)
    print(f"Packed {write_highres(folders, target / HIGHRES)} detailed pictures")


def write_android(assets: Path, packed: Path) -> None:
    assets.mkdir(parents=True, exist_ok=True)
    digest = hashlib.sha256()
    files = sorted(path for path in packed.rglob("*") if path.is_file())
    with zipfile.ZipFile(assets / "game-data.zip", "w", zipfile.ZIP_STORED) as archive:
        for path in files:
            name, data = path.relative_to(packed).as_posix(), path.read_bytes()
            digest.update(f"{name}\t{hashlib.sha256(data).hexdigest()}\n".encode())
            archive.writestr(zipfile.ZipInfo(name), data)
    (assets / "game-data.version").write_text(digest.hexdigest() + "\n", encoding="ascii")
    menu = assets / "menu"
    shutil.rmtree(menu, ignore_errors=True)
    menu.mkdir()
    for name, source in MENU_FILES.items():
        shutil.copyfile(ROOT / "planet" / source, menu / name)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--content", type=Path, help="a copy of the game content")
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--directory", type=Path)
    target.add_argument("--android", type=Path)
    args = parser.parse_args()

    content = get_content(args.content)
    with tempfile.TemporaryDirectory(prefix="legacyclonk-data-") as temp:
        work = Path(temp)
        folders = prepare(content, work)
        packed = args.directory or work / "packed"
        write_directory(packed, folders, work / "content" / MUSIC)
        if args.android:
            write_android(args.android, packed)
        size = sum(path.stat().st_size for path in packed.rglob("*") if path.is_file())
        print(f"Packed {len(folders)} groups and the music, {size / 1e6:.0f} MB -> {args.directory or args.android}")


if __name__ == "__main__":
    main()
