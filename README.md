# LegacyClonk Mobile

![Logo](planet/Graphics.c4g/Logo.png)

LegacyClonk Mobile brings [LegacyClonk](https://github.com/legacyclonk/LegacyClonk) to phones and tablets.
LegacyClonk is a fan project based on Clonk Rage and stays compatible with existing Clonk Rage content.

<table>
<tr>
<td width="50%"><img src="docs/screenshots/home.jpg" alt="Home screen with large cards for playing, learning, network games and help"><br>Home screen</td>
<td width="50%"><img src="docs/screenshots/play.jpg" alt="List of scenario folders with a title picture and a description"><br>Choosing a round</td>
</tr>
<tr>
<td width="50%"><img src="docs/screenshots/game.jpg" alt="A Clonk in a landscape, with the display for touchscreens"><br>In the game</td>
<td width="50%"><img src="docs/screenshots/help.jpg" alt="Help page that shows a gesture"><br>Help with animated scenes</td>
</tr>
<tr>
<td width="50%"><img src="docs/screenshots/player.jpg" alt="Dialog with name, color and picture of a new player"><br>New player with an own picture</td>
<td width="50%"><img src="docs/screenshots/settings.jpg" alt="Settings with switches"><br>Settings</td>
</tr>
</table>

## Platforms

LegacyClonk Mobile is made for **Android** (9 or newer), **iOS/iPadOS** (16.3 or newer) and **Sailfish OS** (5.1 or newer).
There is no release yet. How to build the apps is described in [docs/apps.md](docs/apps.md).

There are no versions for Windows, Linux or macOS, and no editor.
If you want to play on a computer, use [LegacyClonk](https://clonkspot.org/lc-en) itself.

The engine can still be built on Linux and macOS, but only to develop and test it:

| Build | Linux | macOS |
| --- | --- | --- |
| `clonk`, the game in a window (SDL) | yes | no |
| `clonk` with `-DUSE_CONSOLE=ON`, the dedicated server without graphics | yes | yes |
| `c4group`, which packs the game data | yes | yes |

These builds are not published. The CI (`.github/workflows/ci.yml`) builds them and the apps for every pull request and starts the server.

## Controls

The left side of the screen moves the Clonk: put a thumb on it and drag. The right side is for actions: tap, hold and swipe to use, dig and throw.
The buttons at the bottom right show what the Clonk can do at the moment. The round "Practise touch controls" explains everything step by step, and Help shows each gesture in an animated scene.
Keyboard, mouse and gamepad work as well.

The help is in `planet/Mobile.c4g`. `tools/help/update_help.py` creates its pages about animals, structures and items from the game content, and `tools/help/record_gestures.py` records the scenes.

## Players

Players can have their own picture: tap Players > New (or Properties) > Change picture, choose a photo, then move it with one finger and zoom with two.
Android and iOS show their own photo picker, so the app needs no permission and only gets the chosen photo. Sailfish OS lists the folders Pictures and Downloads (`src/C4ImagePicker.h`, `src/C4StartupPortraitDlg.h`).

## Saved games

"Save game" in the player menu opens a window with a picture of the round, the date and the time (`src/C4SaveGameDlg.h`). Every saved game is a new file in `Savegames.c4f`, so none is overwritten.
"Load game" on the home screen, or Start Game > Savegames, lists all saved games with their pictures, the latest one first. They are continued or deleted there. Saved games of older versions are listed, too.

## Network games

### Playing in the same Wi-Fi

Devices in the same Wi-Fi or local network can play together, also without internet: one player chooses Network > Wi-Fi game, the others see the game under Network and join it.
Android, iPhone, iPad and Sailfish OS can play together. All devices need the same engine version (the one with four numbers); games of other versions are listed, but cannot be joined.
LegacyClonk on a computer can take part, too, if its engine version is the same.

If no game is found, check that the devices are not in a guest network and that a firewall does not block UDP port 11114 (search) and the ports 11111 to 11113 (game). The ports can be changed in Options > Network.
iPhone and iPad ask once whether the app may find devices on the local network. This can be changed later in the settings of the system under Privacy & Security > Local Network.

Games on the internet, the league and the public chat are only available on Android and Sailfish OS. The app for iPhone and iPad plays in the local network only and contacts no servers.

### Safety

The connection is not encrypted: others in the same network can read chat messages and the password of a game. Do not use a password that you also use elsewhere.

Offensive words in the chat, in names and in game titles are replaced by asterisks (German and English word list in `src/C4WordFilter.cpp`).
Players can be blocked and reported: hold the finger on their name in the lobby, or use the buttons in the network list during the game. Blocked players stay blocked in later games. Their messages and games are hidden, and they cannot join games of the player who has blocked them. Options > Network shows the list.
To recognize them, each app gives itself a random number that it shows to the other devices.
A report opens the mail app with a prepared message to the publisher, as there is no server for it.
Games on the internet are listed and published only after the player has agreed to a few rules. `src/C4Moderation.h` is the place to start in the code.

On iOS and macOS, the checksums come from Apple's CommonCrypto, so that the app contains no encryption of its own.

New texts belong in `planet/Mobile.c4g`. `planet/System.c4g` has to stay the same as in LegacyClonk, because only devices with the same content can play together.

## Test build

You need CMake, Ninja and **g++ ≥ 15.1** (Linux) or the **open source clang++ ≥ 22.1** (macOS: `brew install llvm@22 ninja`).

Extract the [pre-built dependencies](https://github.com/legacyclonk/deps/releases/latest) into a folder called `deps` next to `CMakeLists.txt`, so that there are folders `deps/include`, `deps/lib`, etc.
Then run `./fix_paths.sh` in this folder.

### Linux
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
```

Add `-DUSE_CONSOLE=ON` to the first command for the dedicated server.

Add `-DUSE_TESTS=ON` to build the tests, too, and run them with `ctest --test-dir build`.
Together with `-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined` they also find reads and writes outside of buffers, for example with damaged game files.

### macOS
```bash
export LLVM_PREFIX="$(brew --prefix llvm@22)"
export NINJA_PREFIX="$(brew --prefix ninja)"
cmake -B build -DUSE_CONSOLE=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_TOOLCHAIN_FILE=$PWD/autobuild/platforms/clang_mac.cmake
cmake --build build
```

### Game folder
The engine needs its game data next to it. Create a folder outside of the repository and link everything into it:

```bash
mkdir ~/clonk
ln -s "$PWD/build/clonk" "$PWD/planet/Graphics.c4g" "$PWD/planet/Mobile.c4g" "$PWD/planet/System.c4g" ~/clonk
```

Scenarios and objects are in the [content repository](https://github.com/legacyclonk/content). Extract `lc_content.zip` from its [latest release](https://github.com/legacyclonk/content/releases/latest) into the same folder.
Then start `./clonk` there. [docs/apps.md](docs/apps.md) shows how to try the touchscreen controls with the mouse. To stop the dedicated server, type `/quit`.

Remark: In order to join network games with other players (who use release binaries) your `System.c4g` needs to match the one from the host. It can be obtained from [Releases](https://github.com/legacyclonk/LegacyClonk/releases/latest).

## App icon

<img src="docs/website/icon.png" alt="App icon" width="96">

The icon of the mobile app shows the classic Clonk with his shovel.
`tools/icon/render_app_icon.py` models and renders it in Blender; change that script instead of the pictures.
The icons are in `android/app/src/main/res` (Android), `ios/Assets.xcassets` (iPhone and iPad, with a dark and a tinted variant) and `packaging/icons/sailfishos` (Sailfish OS).
The themed icon of Android 13 and later is drawn by hand in `drawable/ic_launcher_monochrome.xml`.

The Clonk is modelled after the portraits by RedWolf Design in `planet/Graphics.c4g`, so the [license of the game content](planet/Graphics.c4g/COPYING) (CC BY-NC 4.0) applies to the icon as well.

## Pictures of the rounds

The list of rounds shows the pictures of the original version, but sharp: the small ones in the list and the large ones next to the description. All of them keep the grain and the pixels of the originals as a texture.
`tools/scenario_icons/create_pictures.py` creates them from the originals, like the [detailed graphics](#detailed-graphics), and writes them to `planet/Mobile.c4g/ScenarioIcons.png` and `planet/Mobile.c4g/RoundPictures.c4g`. The game content stays unchanged, so that network games keep working.
Rounds of other authors keep the pictures they bring along. The symbols of the folders and of all menus are drawn in `src/C4StartupRail.cpp`, also those that replace pictures of the game content that are only a symbol in a menu.

The pictures show graphics of the game content, so the [license of the game content](planet/Graphics.c4g/COPYING) (CC BY-NC 4.0) applies to them.

## Detailed graphics

The game content has small pictures, which look blurry on the displays of today. The app draws characters, buildings, objects, the earth and the sky with the pictures in `highres`, which have four times the resolution.
`tools/highres/create_pictures.py` creates them from the originals with [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN) (BSD license) and corrects them until shapes and colors match the originals again. While loading, the app adds the pixels and the grain of the originals, so that surfaces do not look too smooth. The game content itself stays unchanged, so that network games keep working. More about it is in [docs/apps.md](docs/apps.md#game-data).

The pictures are adaptations of the game content, so the [license of the game content](planet/Graphics.c4g/COPYING) (CC BY-NC 4.0) applies to them.

## Loading screens

Loading screens and the picture behind the menus keep their proportions on every screen. Wide screens show the most important part of the picture, tablets with 4:3 show all of it.
The game content has small pictures. `planet/Mobile.c4g` contains sharp versions of them, made from the originals with `tools/loading_screens/make_loading_screens.py`, which also brings back their texture, so the license of the game content (CC BY-NC 4.0) applies to them as well. `Loaders.txt` lists the visible part of each picture.

## Releases

The version of the app is in `AppVersion.txt`. How a new version gets to GitHub and TestFlight, and how it is signed, is described in [docs/releases.md](docs/releases.md).

## Music and sounds

The apps play music and sounds with SDL2_mixer. On iOS they follow the silent mode and leave the music of other apps alone, on Sailfish OS the volume keys control them, and in the background they pause.
MIDI music of the game content is replaced by recordings when an app is packed, see [tools/music](tools/music/README.md).

## Support page and privacy policy

The app stores link to a support page with the imprint and to a privacy policy, both in German and English.
They are in `docs/website` and are published by GitHub Pages (Settings > Pages > Deploy from a branch > `master`, `/docs`):

- German: https://mugglewue.github.io/LegacyClonk-Mobile/support/ and https://mugglewue.github.io/LegacyClonk-Mobile/datenschutz/
- English: https://mugglewue.github.io/LegacyClonk-Mobile/support/en/ and https://mugglewue.github.io/LegacyClonk-Mobile/privacy/

The contact details are in `docs/_config.yml`.
Whenever the app stores or transmits other data, update both languages of the privacy policy and their date.

## Contact

- IRC: [irc://irc.euirc.net/#legacyclonk](irc://irc.euirc.net/#legacyclonk)
- Discord: [Server](https://discord.gg/km58ETK)
- Forum: [https://forum.clonkspot.org](https://forum.clonkspot.org)
