# Music and sounds in the apps

The engine plays both with SDL2_mixer. `sdl_mixer.cmake` has the options for building it, which are the same
for Android, iOS and SailfishOS. It plays Ogg Vorbis, MP3, WAV and tracker music (it, mod, s3m, xm).

## MIDI

The packs Western and Fantasy of the [game content](https://github.com/legacyclonk/content) have MIDI music,
which the apps can't play. Run this on a copy of the content before packing it for an app:

```bash
tools/music/replace_midi.py path/to/content
```

- Western gets the recordings from `Western.c4f` in this folder.
- Fantasy gets the recordings of the same pieces from `Knights.c4f` of the content.

The script fails if a new piece has no recording yet. Create it with `render_midi.sh` and put it here under the
same path as in the content.

## Authors and license

The music in `Western.c4f` is by Florian Boos (Flobby) and part of the Clonk game content, licensed under
[CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/), see `licenses/clonk_content_license.txt`.
Changes: rendered from the MIDI files with FluidSynth and the SoundFont Fluid R3 GM by Frank Wen (MIT license),
adjusted in volume and saved as Ogg Vorbis.
