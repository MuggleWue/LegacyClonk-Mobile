#!/usr/bin/env python3
"""Write the help in the game (C4HelpDlg) from the game content.

Animals, structures, items and more come from the definitions of the content packages: name, description,
picture, value, energy and components. The basics and the gestures are written by hand in basics.txt,
basicsDE.txt and basicsUS.txt. The results are Help.txt, HelpDE.txt, HelpUS.txt and HelpPictures.png
in planet/Mobile.c4g. Do not edit them; run this script instead:

  python3 -I tools/help/update_help.py <folder with https://github.com/legacyclonk/content>

Needs Pillow. Texts and pictures of the content are under CC BY-NC 4.0, see clonk_content_license.txt there.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import sys

from PIL import Image

HERE = Path(__file__).resolve().parent
TARGET = HERE.parents[1] / "planet" / "Mobile.c4g"

PACKAGES = ("Objects", "FarWorlds", "Fantasy", "Knights", "Western", "Hazard")
CATEGORIES = (("Animals", "Paw"), ("Structures", "Home"), ("Vehicles", "Cart"), ("Weapons", "Sword"), ("Items", "Tool"),
              ("Materials", "Cube"), ("Food", "Tap"), ("Plants", "Leaf"), ("Magic", "Star"), ("Rules", "Flag"))
# Parts of other objects, which players never meet by themselves
HIDDEN_FOLDERS = re.compile(r"/(Menus?|Effects?|Helpers?|Environment|Basements?|Deco|Lights|Screens|States|Burned|Dead|Curses|Quests|Spirits|Dialogs?|Internal)\.c4d", re.I)

# Helper objects that look like something players meet
SKIPPED = {"KFLD", "SHFD", "WARP", "TRCT"}

# Texts that name keys link to the explanation of what to do instead on a touch screen.
KEY_NAMES = re.compile(r"doppel|doppelt '|[\"'](werfen|graben|rauf|runter|links|rechts|dig|throw|up|down|left|right)[\"']|taste|kommando|double.{0,8}dig|dig.{0,3}double|\bkeys?\b", re.I)

CELL = 128  # pixels of a picture in the sheet
COLUMNS = 16
OWNER_COLOR = (46, 92, 220)


def read(path: Path) -> str:
    return path.read_bytes().decode("cp1252", "replace") if path.is_file() else ""


def read_values(text: str) -> dict[str, str]:
    values: dict[str, str] = {}
    section = ""
    for line in text.splitlines():
        line = line.strip()
        if line.startswith("["):
            section = line.strip("[]")
        elif "=" in line:
            key, value = line.split("=", 1)
            values.setdefault(key.strip() if section == "DefCore" else f"{section}.{key.strip()}", value.strip())
    return values


def read_sections(path: Path) -> list[tuple[str, dict[str, str]]]:
    sections: list[tuple[str, dict[str, str]]] = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("["):
            sections.append((line[1:-1], {}))
        elif "=" in line and not line.startswith("#"):
            key, value = line.split("=", 1)
            sections[-1][1][key] = value
    return sections


def clean(text: str) -> str:
    text = re.sub(r"</?[cib](\s[^>]*)?>|\{\{\w+\}\}", "", text)
    lines = [line.strip() for line in text.replace("\r", "").split("\n")]
    return "|".join(lines).strip("|").replace("|||", "||")


def names(folder: Path, values: dict[str, str]) -> dict[str, str]:
    result = dict(re.findall(r"^(DE|US):(.*?)\s*$", read(folder / "Names.txt"), re.M))
    fallback = result.get("US") or result.get("DE") or values.get("Name", "")
    return {"DE": result.get("DE") or fallback, "US": result.get("US") or fallback}


def picture(folder: Path, values: dict[str, str]) -> Image.Image | None:
    path = folder / "Graphics.png"
    if not path.is_file():
        return None
    sheet = Image.open(path).convert("RGBA")
    x, y, width, height = ([int(value) for value in re.findall(r"-?\d+", values.get("Picture", ""))] + [0] * 4)[:4]
    if not width or not height:
        # Without a picture, the engine shows the first phase.
        x, y, width, height = 0, 0, int(values.get("Width", 0) or 0), int(values.get("Height", 0) or 0)
    if not width or not height or x + width > sheet.width or y + height > sheet.height:
        return None
    overlay = folder / "Overlay.png"
    if overlay.is_file():
        colored = Image.open(overlay).convert("RGBA").crop((x, y, x + width, y + height))
        gray = colored.convert("L")
        tinted = Image.merge("RGBA", (*(gray.point(lambda value, part=part: value * part // 160 if value * part // 160 < 256 else 255) for part in OWNER_COLOR), colored.getchannel("A")))
        base = sheet.crop((x, y, x + width, y + height))
        base.alpha_composite(tinted)
        image = base
    else:
        image = sheet.crop((x, y, x + width, y + height))
    box = image.getchannel("A").getbbox()
    if not box or (box[2] - box[0]) * (box[3] - box[1]) < 16:
        return None
    image = image.crop(box)
    # The pictures are small. Smooth enlarging looks better on a sharp display than large pixels.
    factor = min((CELL - 4) / image.width, (CELL - 4) / image.height)
    premultiplied = image.convert("RGBa").resize((max(round(image.width * factor), 1), max(round(image.height * factor), 1)), Image.Resampling.LANCZOS)
    return premultiplied.convert("RGBA")


def category(folder: Path, values: dict[str, str]) -> str | None:
    flags = values.get("Category", "")
    path = "/" + folder.as_posix()
    if "C4D_Goal" in flags or "C4D_Rule" in flags:
        return "Rules"
    if HIDDEN_FOLDERS.search(path + "/"):
        return None
    if "C4D_Magic" in flags:
        return "Magic"
    if "Vegetation.c4d" in path:
        return "Plants"
    if "C4D_Living" in flags:
        return None if values.get("CrewMember", "0") != "0" else "Animals"
    if "C4D_Structure" in flags:
        return "Structures" if "C4D_SelectBuilding" in flags or "C4D_SelectKnowledge" in flags else None
    if "C4D_Vehicle" in flags:
        return "Vehicles" if "C4D_Select" in flags else None
    if "C4D_Object" in flags and "C4D_Select" in flags:
        if re.search(r"/(Weapons|Arrow\w*|Grenade\w*|Defense|Armor|Flints?)\.c4d", path, re.I):
            return "Weapons"
        if re.search(r"/(Foodstuff|Food|Kitchen)\.c4d", path, re.I):
            return "Food"
        return "Materials" if "Materials.c4d" in path else "Items"
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("content", type=Path)
    content = parser.parse_args().content

    entries: dict[str, list[dict]] = {name: [] for name, _ in CATEGORIES}
    known: dict[str, dict] = {}
    pictures: dict[str, Image.Image | None] = {}
    seen: set[tuple[str, str]] = set()
    for package in PACKAGES:
        root = content / f"{package}.c4d"
        package_name = names(root, {"Name": package}) if (root / "Names.txt").is_file() else dict(re.findall(r"^(DE|US):(.*?)\s*$", read(root / "Title.txt"), re.M))
        for path in sorted(root.rglob("DefCore.txt")):
            folder = path.parent
            values = read_values(read(path))
            identifier = values.get("id", "")
            if not re.fullmatch(r"\w{4}", identifier) or identifier in pictures:
                continue
            pictures[identifier] = picture(folder, values)
            group = category(folder.relative_to(content), values)
            texts = {language: clean(read(folder / f"Desc{language}.txt")) for language in ("DE", "US")}
            texts = {language: text or texts["US"] or texts["DE"] for language, text in texts.items()}
            title = names(folder, values)
            if identifier in SKIPPED or not group or not pictures[identifier] or len(texts["DE"]) < 12 or (group, title["DE"]) in seen:
                continue
            seen.add((group, title["DE"]))
            known[identifier] = entry = {"id": identifier, "name": title, "text": texts, "package": package_name, "values": values}
            entries[group].append(entry)

    facts = ["# Written by tools/help/update_help.py from the game content (CC BY-NC 4.0). Do not edit."]
    texts = {language: [facts[0]] for language in ("DE", "US")}
    cells: list[Image.Image] = []
    numbers: dict[str, int] = {}

    def add_picture(identifier: str) -> None:
        image = pictures.get(identifier)
        if not image:
            print(f"There is no picture of {identifier}", file=sys.stderr)
            return
        if identifier not in numbers:
            numbers[identifier] = len(cells)
            cells.append(image)
        facts.append(f"Picture={numbers[identifier]}")

    manual = {language: read_sections(HERE / f"basics{language}.txt") for language in ("DE", "US")}
    for name, values in read_sections(HERE / "basics.txt"):
        facts += ["", f"[{name}]"]
        facts += [f"{key}={value}" for key, value in values.items() if key != "Picture"]
        if "Picture" in values:
            add_picture(values["Picture"])
        for target in filter(None, values.get("See", "").split(",")):
            if target not in known and target not in dict(manual["DE"]):
                print(f"[{name}] links to {target}, which has no entry", file=sys.stderr)
    for language, sections in manual.items():
        for name, values in sections:
            texts[language] += ["", f"[{name}]", *(f"{key}={value}" for key, value in values.items())]
    for group, symbol in CATEGORIES:
        facts += ["", f"[Category_{group}]", f"Symbol={symbol}"]
        for entry in sorted(entries[group], key=lambda entry: entry["name"]["DE"]):
            values = entry["values"]
            facts += ["", f"[{entry['id']}]"]
            add_picture(entry["id"])
            if group not in ("Rules", "Magic") and values.get("Value", "0") != "0":
                facts.append(f"Value={values['Value']}")
            if group == "Magic" and values.get("Value", "0") != "0":
                facts.append(f"Magic={values['Value']}")
            if group == "Animals" and values.get("Physical.Energy"):
                facts.append(f"Energy={int(values['Physical.Energy']) // 1000}")
            if group in ("Structures", "Vehicles", "Weapons", "Items"):
                parts = [part.split("=") for part in re.split(r"[;,]", values.get("Components", "")) if "=" in part]
                if parts:
                    facts.append("Cost=" + ",".join(f"{part[0].strip()}:{part[1].strip()}" for part in parts))
            if any(KEY_NAMES.search(text) for text in entry["text"].values()):
                facts.append("See=Touch_Words")
            for language in texts:
                texts[language] += ["", f"[{entry['id']}]", f"Name={entry['name'][language]}", f"Text={entry['text'][language]}"]
                if entry["package"].get(language):
                    texts[language].append(f"Package={entry['package'][language]}")

    sheet = Image.new("RGBA", (COLUMNS * CELL, -(-len(cells) // COLUMNS) * CELL))
    for number, image in enumerate(cells):
        x, y = number % COLUMNS * CELL, number // COLUMNS * CELL
        sheet.paste(image, (x + (CELL - image.width) // 2, y + (CELL - image.height) // 2))
    sheet.quantize(256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.FLOYDSTEINBERG).convert("RGBA").save(TARGET / "HelpPictures.png", optimize=False)
    for name, lines in (("Help", facts), ("HelpDE", texts["DE"]), ("HelpUS", texts["US"])):
        (TARGET / f"{name}.txt").write_bytes(("\n".join(lines) + "\n").encode("cp1252", "replace"))
    print(", ".join(f"{group}: {len(entries[group])}" for group, _ in CATEGORIES), f"- {len(cells)} pictures, {sheet.width}x{sheet.height}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
