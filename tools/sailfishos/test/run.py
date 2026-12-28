#!/usr/bin/env python3
"""Run the Sailfish OS app on a computer with a stand-in for the home screen and check that it works.

  tools/sailfishos/test/run.py APP --screenshots FOLDER

APP is clonk, built with -DLC_SAILFISH=ON for this computer. The app looks for its game data in
/usr/share/harbour-legacyclonk/game, so link the folder that tools/pack_game_data.py has filled to that place.
Checked are: the picture and the touchscreen in both landscape orientations, the keyboard, a link, the way to
the background and back, a round, and closing the app.
Needed: a C compiler, pkg-config, wayland-scanner, libwayland-dev, libpng-dev, python3-gi, python3-pil, dbus and
a software OpenGL ES 3 (Mesa).
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image, ImageChops, ImageStat

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]

# Width and height in pixels and in mm, always in portrait
SCREEN = (1080, 2520, 68, 158)
LANDSCAPE, LANDSCAPE_INVERTED = 2, 8  # Qt::ScreenOrientation
TURNED_90, TURNED_270 = 1, 3  # wl_output.transform
MINIMIZED, FULLSCREEN = 3, 5  # QWindow::Visibility
KEY_BACKSPACE = 0x01000003  # Qt::Key


class Helper:
    """A program that takes commands from a named pipe"""
    def __init__(self, work, name, *command, env=None):
        self.pipe, self.output = work / f"{name}.pipe", work / f"{name}.txt"
        os.mkfifo(self.pipe)
        with open(self.output, "w", encoding="utf-8") as output:
            self.process = subprocess.Popen([str(part).replace("PIPE", str(self.pipe)) for part in command], stdout=output, stderr=output, env=env)
        self.wait("ready")

    def tell(self, command):
        with open(self.pipe, "w", encoding="utf-8") as pipe:
            pipe.write(command + "\n")

    def lines(self):
        return self.output.read_text(encoding="utf-8").splitlines()

    def wait(self, start, after=0, seconds=20):
        """Waits for a line that begins with the text, after the given number of lines"""
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            for line in self.lines()[after:]:
                if line.startswith(start):
                    return line
            time.sleep(0.05)
        raise RuntimeError(f"No \"{start}\" from {self.output.name}:\n" + "\n".join(self.lines()[-20:]))


class Test:
    def __init__(self, args, work):
        self.args, self.work = args, work
        self.width, self.height, *size_mm = SCREEN
        self.orientation = LANDSCAPE
        self.app = None
        protocol = REPO / "src/wayland-surface-extension.xml"
        for kind, name in (("server-header", "wayland-surface-extension-server-protocol.h"), ("private-code", "protocol.c")):
            subprocess.run(["wayland-scanner", kind, protocol, work / name], check=True)
        libraries = subprocess.run(["pkg-config", "--cflags", "--libs", "wayland-server", "libpng"], capture_output=True, text=True, check=True).stdout.split()
        subprocess.run(["/usr/bin/cc", "-O1", f"-I{work}", HERE / "home_screen.c", work / "protocol.c", "-o", work / "home_screen", *libraries], check=True)

        self.home = work / "home"
        (self.home / "Pictures/Camera").mkdir(parents=True)
        (self.home / "Downloads").mkdir()
        self.env = {**os.environ, "HOME": str(self.home), "XDG_RUNTIME_DIR": str(work), "WAYLAND_DISPLAY": "test",
                    "LIBGL_ALWAYS_SOFTWARE": "1", "SDL_AUDIODRIVER": "dummy", "LANG": "en_US.UTF-8"}
        self.env.pop("DISPLAY", None)
        self.home_screen = Helper(work, "home_screen", work / "home_screen", "test", "PIPE", self.width, self.height, *size_mm, env=self.env)
        self.keyboard = Helper(work, "keyboard", args.system_python, HERE / "keyboard.py", "PIPE", work / "keyboard", env=self.env)

    def start(self, *args):
        """Starts the app; it has to be closed before"""
        with open(self.work / "app.txt", "w", encoding="utf-8") as output:
            self.app = subprocess.Popen([self.args.app.resolve(), *map(str, args)], stdout=output, stderr=output,
                                        env={**self.env, "LD_LIBRARY_PATH": self.args.libraries or ""}, cwd=self.work)

    def log(self):
        logs = list(self.home.rglob("Clonk.log"))
        return logs[0].read_text(encoding="utf-8", errors="replace") if logs else ""

    def wait_log(self, text, after=0, seconds=60):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            found = re.search(text, self.log()[after:])
            if found:
                return found
            if self.app.poll() is not None:
                raise RuntimeError(f"The app ended with {self.app.returncode} while waiting for \"{text}\"")
            time.sleep(0.2)
        raise RuntimeError(f"No \"{text}\" in the log")

    def tap(self, x, y):
        """Taps a position in the picture of the game"""
        x, y = (self.width - 1 - y, x) if self.orientation == LANDSCAPE else (y, self.height - 1 - x)
        self.home_screen.tell(f"down 0 {x} {y}")
        time.sleep(0.1)
        self.home_screen.tell("up 0")
        time.sleep(1)

    def drag(self, x1, y1, x2, y2, hold=0.0):
        for step in range(11):
            x, y = x1 + (x2 - x1) * step / 10, y1 + (y2 - y1) * step / 10
            x, y = (self.width - 1 - y, x) if self.orientation == LANDSCAPE else (y, self.height - 1 - x)
            self.home_screen.tell(f"{'move' if step else 'down'} 0 {x} {y}")
            time.sleep(0.03)
        time.sleep(hold)
        self.home_screen.tell("up 0")

    def turn(self, transform, orientation):
        before = len(self.home_screen.lines())
        self.home_screen.tell(f"transform {transform}")
        self.home_screen.wait(f"orientation {orientation}", before)
        self.orientation = orientation
        time.sleep(1)

    def screenshot(self, what):
        """The picture that the player sees"""
        path = self.work / "screen.png"
        before = len(self.home_screen.lines())
        self.home_screen.tell(f"shot {path}")
        self.home_screen.wait("shot", before)
        picture = Image.open(path).convert("RGB")
        picture = picture.transpose(Image.Transpose.ROTATE_90 if self.orientation == LANDSCAPE else Image.Transpose.ROTATE_270)
        if self.args.screenshots:
            picture.save(self.args.screenshots / f"{what}.png")
        return picture

    def wait_picture(self, condition, description, seconds=15):
        deadline = time.monotonic() + seconds
        while not condition(self.screenshot("latest")):
            if time.monotonic() > deadline:
                raise RuntimeError(f"Waited {seconds} s for {description}")
            time.sleep(0.3)

    def processor_time(self):
        """Seconds that the app has used"""
        fields = Path(f"/proc/{self.app.pid}/stat").read_text(encoding="utf-8").rpartition(")")[2].split()
        return (int(fields[11]) + int(fields[12])) / os.sysconf("SC_CLK_TCK")

    def close(self):
        """Closes the app like the player does on the home screen"""
        self.home_screen.tell("close")
        self.app.wait(20)

    def stop(self):
        for program in (self.app, self.keyboard.process, self.home_screen.process):
            if program and program.poll() is None:
                program.kill()
                program.wait()


def difference(first, second):
    return max(ImageStat.Stat(ImageChops.difference(first, second)).mean)


def test_app(test):
    # A photo for the player: the left half is red, the right one is blue
    photo = Image.new("RGB", (1200, 800), "red")
    photo.paste("blue", (600, 0, 1200, 800))
    photo.save(test.home / "Pictures/Camera/photo.jpg")

    test.start()
    test.home_screen.wait("window")
    test.home_screen.wait(f"orientation {LANDSCAPE}")
    time.sleep(8)

    # The first start asks for a player
    test.tap(1500, 405)
    test.keyboard.wait("call showInputMethod")
    test.keyboard.wait("call appOrientationChanged 90")
    test.keyboard.tell(f"area 0 0 {test.width // 2} {test.height}")
    test.keyboard.tell("text \u00c4rnie")
    test.keyboard.tell(f"key {KEY_BACKSPACE}")
    time.sleep(1)
    test.screenshot("keyboard")
    test.keyboard.tell("hide")
    print("Keyboard: ok", flush=True)

    # Its picture is cut out of the middle of the photo
    test.tap(695, 640)
    test.tap(1640, 290)
    test.wait_picture(lambda picture: picture.getpixel((600, 480)) == (254, 0, 0), "the photo in the list")
    test.tap(700, 480)
    test.tap(1080, 960)
    picture = test.screenshot("picture")
    if picture.getpixel((700, 600))[2] > 50 or picture.getpixel((1200, 600))[0] > 50:
        raise RuntimeError("The photo is not shown")
    test.tap(1480, 900)
    test.tap(870, 790)
    players = [path.name for path in test.home.rglob("*.c4p")]
    if len(players) != 1 or "rni" not in players[0] or "rnie" in players[0]:
        raise RuntimeError(f"Wrong player files: {players}")
    print("Player with a photo: ok", flush=True)

    # "What's new" of a new version
    test.tap(1260, 819)
    upright = test.screenshot("start")
    test.turn(TURNED_90, LANDSCAPE_INVERTED)
    if difference(upright, test.screenshot("start-turned")) > 10:
        raise RuntimeError("The picture looks different after turning the device")
    test.tap(115, 960)
    time.sleep(1)
    test.screenshot("info")
    test.turn(TURNED_270, LANDSCAPE)
    print("Turning the device: ok", flush=True)

    before = len(test.home_screen.lines())
    test.tap(1000, 1000)
    test.home_screen.wait("url https://mugglewue.github.io/LegacyClonk-Mobile/privacy/", before)
    print("Link in the browser: ok", flush=True)

    test.close()
    test.start("Tutorial.c4f/Tutorial01.c4s", next(test.home.rglob("*.c4p")))
    test.wait_log("Start|start")
    time.sleep(20)
    test.screenshot("game")
    test.home_screen.tell(f"visibility {MINIMIZED}")
    time.sleep(1)
    used = test.processor_time()
    time.sleep(3)
    used = test.processor_time() - used
    if used > 0.3:
        raise RuntimeError(f"The app needs {used} s of processor time in 3 s in the background")
    test.home_screen.tell(f"visibility {FULLSCREEN}")
    time.sleep(1)
    before = test.processor_time()
    time.sleep(2)
    if test.processor_time() - before < 0.2:
        raise RuntimeError("The game does not go on after a visit to the home screen")
    test.screenshot("game-later")
    test.close()
    print("Game and background: ok", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("app", type=Path, help="clonk, built with -DLC_SAILFISH=ON for this computer")
    parser.add_argument("--screenshots", type=Path, help="folder for screenshots")
    parser.add_argument("--libraries", help="folder with the libraries that the app was linked with")
    parser.add_argument("--system-python", default="/usr/bin/python3", help="Python with PyGObject")
    args = parser.parse_args()
    if not os.environ.get("LC_TEST_BUS"):
        # A bus of its own: the one of the desktop may have a real keyboard
        os.environ["LC_TEST_BUS"] = "1"
        os.execvp("dbus-run-session", ["dbus-run-session", "--", sys.executable, *sys.argv])
    if args.screenshots:
        args.screenshots.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as work:
        test = Test(args, Path(work))
        try:
            test_app(test)
        except Exception as error:
            print("--- Clonk.log\n" + "\n".join(test.log().splitlines()[-100:]))
            print("--- Output\n" + (test.work / "app.txt").read_text(errors="replace")[-3000:])
            sys.exit(f"FAILED: {error}")
        finally:
            test.stop()


if __name__ == "__main__":
    main()
