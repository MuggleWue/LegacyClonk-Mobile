# Options of SDL2_mixer for the apps, the same on Android, iOS and SailfishOS:
#   cmake -C tools/music/sdl_mixer.cmake -S SDL_mixer ...
# Version 2.8.0 or newer, with the submodule external/libxmp.
#
# Ogg Vorbis, MP3 and WAV come with SDL2_mixer itself, tracker music (it, mod, s3m, xm)
# with libxmp. MIDI would need a large set of instruments, see replace_midi.py.

set(SDL2MIXER_VENDORED ON CACHE BOOL "")
set(SDL2MIXER_DEPS_SHARED OFF CACHE BOOL "")
set(SDL2MIXER_VORBIS STB CACHE STRING "")
set(SDL2MIXER_MP3 ON CACHE BOOL "")
set(SDL2MIXER_MP3_MINIMP3 ON CACHE BOOL "")
set(SDL2MIXER_MOD ON CACHE BOOL "")
set(SDL2MIXER_MOD_XMP ON CACHE BOOL "")
set(SDL2MIXER_MIDI OFF CACHE BOOL "")
set(SDL2MIXER_OPUS OFF CACHE BOOL "")
set(SDL2MIXER_FLAC OFF CACHE BOOL "")
set(SDL2MIXER_WAVPACK OFF CACHE BOOL "")
set(SDL2MIXER_SAMPLES OFF CACHE BOOL "")
