# Building the apps

The apps for Android, iOS/iPadOS and Sailfish OS are built from the same engine in `src`. The CI
(`.github/workflows/ci.yml`) builds all of them for every pull request.

| System | Command | Result |
| --- | --- | --- |
| Android 9 or newer | `cd android && ./gradlew assemblePreview` | `android/app/build/outputs/apk/preview/app-preview.apk` |
| iOS and iPadOS 16.3 or newer | `tools/ios/build.sh simulator` or `device` | `build/ios` |
| Sailfish OS 5.1 or newer, 64-bit ARM | `tools/sailfishos/build.sh` | `build/sailfishos/harbour-legacyclonk-<version>-1.aarch64.rpm` |

The scripts download the libraries with fixed versions and checksums and build them first (`tools/dependencies.sh`).
The beginning of each script lists what has to be installed and which settings it knows.
How a version is signed and published is described in [releases.md](releases.md).

## Game data

`tools/pack_game_data.py` packs `planet` and a fixed release of the [game content](https://github.com/legacyclonk/content)
into the app. The content is licensed under CC BY-NC 4.0.
Texts, fonts and help pages of the mobile version are in `planet/Mobile.c4g`. `planet/System.c4g` has to stay the same
as in LegacyClonk: devices with other system files cannot play together.

The pictures of the game content are small, and their size is part of the game. `highres` therefore contains the same
pictures with four times the resolution (twice for very large ones). They are packed into `HighRes.dat` and only used
for drawing; `src/C4SharpGraphics.cpp` finds them by the checksum of the original. `src/C4SharpLandscape.cpp` draws the
materials of the landscape with them. The pictures alone would look too smooth: when
one is loaded, `RestoreTexture` adds the pixels and the grain of the original. Without the file, or if "Detailed graphics" is switched off, the game shows the
originals. After a change of `CONTENT_COMMIT`, run `tools/highres/create_pictures.py` again: it creates the pictures
that are missing.

## Android

Needs the Android SDK with the NDK version from `android/app/build.gradle.kts`, CMake and Ninja.

- `assemblePreview` builds "LegacyClonk Test". It is signed with the debug key and can be installed next to the real app.
- `assembleRelease` builds the unsigned app, see [releases.md](releases.md).
- `legacyclonk.abis=x86_64` in `android/local.properties` builds for an emulator on a computer,
  `legacyclonk.content=<folder>` uses game content that is already there.

## iOS and iPadOS

Needs a Mac with Xcode, CMake and Ninja. `tools/ios/build.sh device --project-only` prepares a project for Xcode.

The app contains no encryption of its own: checksums come from CommonCrypto and there are no connections to servers.
OpenSSL and curl are therefore not part of it, and games on the internet, the league and the public chat are left out.
`tools/ios/test_start.sh` starts the app for the simulator on an iPad and an iPhone and checks that it has the right size
from the first picture on.
`-DLC_PREVIEW_IOS=ON` shows these reduced menus in a test build for a computer.

## Sailfish OS

Needs Linux with an x86-64 processor. SDL2 draws with Wayland and OpenGL ES; `src/C4Sailfish.cpp` adds the parts that
SDL2 has no support for: the orientation, the keyboard, links and the visibility of the app.
The app always gets a portrait window and turns the picture itself (`src/C4PictureBuffer.h`).

`tools/sailfishos/test/run.py` starts the app on a computer with a stand-in for the home screen and checks the
touchscreen, turning the device, the keyboard, a link and the way to the background and back.

## Trying the mobile version on a computer

The test client (see the [README](../README.md)) knows these environment variables:

| Variable | Meaning |
| --- | --- |
| `LEGACYCLONK_TOUCH=1` | the mouse works like a finger |
| `LEGACYCLONK_DISPLAY_SCALE=2.6` | pixels per unit of the display, for sharp menus |
| `LEGACYCLONK_SAFE_INSETS=90,0,90,30` | parts of the picture that a cutout or the home indicator covers: left, top, right, bottom |
| `LEGACYCLONK_PICTURE_BUFFER=1` | draw into a buffer first, like on iOS and Sailfish OS |

## Finding errors

Options > Log shows the log of the app and saves it as a file. The log names the device, errors, connections and slow
frames, and it notes if the app did not end properly the last time.

During a round, `[PERF]` lines say every minute how long a frame took and what the time was spent on. A long "output"
means that the graphics chip is too slow; a long time for "game", "world", "interface" or "glass" is spent by the processor.
