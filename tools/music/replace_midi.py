#!/usr/bin/env python3
"""Replaces the MIDI music of the game content by Ogg Vorbis files.

SDL_mixer needs a large set of instruments for MIDI, which the mobile apps
don't include, so such music would be silent. Run this on a copy of
https://github.com/legacyclonk/content before packing it for an app:

    tools/music/replace_midi.py path/to/content

Fails if there is MIDI music without a replacement, so that new music in the
content is noticed when an app is built.
"""

import shutil
import sys
from pathlib import Path

RECORDINGS = Path(__file__).resolve().parent


def find_replacement(content: Path, midi: Path) -> Path | None:
    candidates = [
        midi.with_suffix(".ogg"),
        RECORDINGS / midi.relative_to(content).with_suffix(".ogg"),
        # Knights has recordings of the pieces that Fantasy has as MIDI
        content / "Knights.c4f" / "Music.c4g" / (midi.stem + ".ogg"),
    ]
    return next((path for path in candidates if path.is_file()), None)


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    content = Path(sys.argv[1]).resolve()
    if not (content / "Music.c4g").is_dir():
        print(f"{content} is not the unpacked game content", file=sys.stderr)
        return 1

    missing = []
    for midi in sorted(p for p in content.rglob("*") if p.suffix.lower() in (".mid", ".midi")):
        name = midi.relative_to(content)
        replacement = find_replacement(content, midi)
        if not replacement:
            missing.append(name)
            continue
        target = midi.with_suffix(".ogg")
        if replacement != target:
            shutil.copyfile(replacement, target)
        midi.unlink()
        print(f"{name} -> {target.name}")

    for name in missing:
        print(f"No replacement for {name}, see tools/music/README.md", file=sys.stderr)
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
