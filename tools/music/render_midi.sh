#!/usr/bin/env bash
# Renders a MIDI file as Ogg Vorbis, with about the volume of the other music.
# The results are part of the repository, so this is only needed for new music.
#
# Usage: tools/music/render_midi.sh music.mid music.ogg
# Needed on Ubuntu: fluidsynth fluid-soundfont-gm ffmpeg vorbis-tools

set -euo pipefail

SOUNDFONT="${SOUNDFONT:-/usr/share/sounds/sf2/FluidR3_GM.sf2}"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

fluidsynth -q -ni -g 0.5 -r 44100 -T wav -F "$WORK/raw.wav" "$SOUNDFONT" "$1"
ffmpeg -v error -i "$WORK/raw.wav" -af "loudnorm=I=-18:TP=-1.5:LRA=11,aresample=44100" -ac 2 "$WORK/normalized.wav"
oggenc -Q -q 1 -o "$2" "$WORK/normalized.wav"
