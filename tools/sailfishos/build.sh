#!/usr/bin/env bash
# Build the app for Sailfish OS (64-bit ARM, 5.1 or newer) as an RPM package, on Linux
# with an x86-64 processor. See docs/apps.md.
#
# Usage:
#   tools/sailfishos/build.sh
#
# Optional environment:
#   LC_SAILFISH_BUILD   build folder (default: build/sailfishos)
#   LC_CONTENT          the game content, if it is already on this computer (see tools/pack_game_data.py)
#
# Needed on Ubuntu 24.04: cmake ninja-build pkg-config libwayland-bin rpm python3 perl make
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="${LC_SAILFISH_BUILD:-$ROOT/build/sailfishos}"
export LC_SAILFISH_TOOLS="${LC_SAILFISH_TOOLS:-$OUT/tools}"
export LC_SAILFISH_PREFIX="${LC_SAILFISH_PREFIX:-$OUT/prefix}"
export LC_DEPS_WORK="${LC_DEPS_WORK:-$OUT/deps}"
APP=harbour-legacyclonk
CROSS="$LC_SAILFISH_TOOLS/root/envs/sfcross/bin/aarch64-conda-linux-gnu"
mkdir -p "$OUT"

"$ROOT/tools/sailfishos/build_dependencies.sh"

echo "=== Game data"
python3 -I "$ROOT/tools/pack_game_data.py" --directory "$OUT/game-data" ${LC_CONTENT:+--content "$LC_CONTENT"}

echo "=== App"
# Otherwise, libraries of this computer would be found
export PKG_CONFIG_LIBDIR="$LC_SAILFISH_PREFIX/lib/pkgconfig"
cmake -G Ninja -S "$ROOT" -B "$OUT/app" \
	-DCMAKE_TOOLCHAIN_FILE="$ROOT/tools/sailfishos/toolchain.cmake" \
	-DLC_SAILFISH=ON \
	-DCMAKE_BUILD_TYPE=RelWithDebInfo \
	-DCMAKE_PREFIX_PATH="$LC_SAILFISH_PREFIX" \
	-DCMAKE_FIND_ROOT_PATH="$LC_SAILFISH_PREFIX" \
	-DOPENSSL_USE_STATIC_LIBS=ON
cmake --build "$OUT/app" --target clonk

echo "=== Package"
PAYLOAD="$OUT/payload"
SHARE="$PAYLOAD/usr/share/$APP"
rm -rf "$PAYLOAD" "$OUT/rpm"
mkdir -p "$PAYLOAD/usr/bin" "$PAYLOAD/usr/share/applications" "$SHARE"
"$CROSS-strip" -o "$PAYLOAD/usr/bin/$APP" "$OUT/app/clonk"
cp -R "$OUT/game-data" "$SHARE/game"
cp "$ROOT/COPYING" "$ROOT/TRADEMARK" "$SHARE/"
cp "$ROOT/packaging/sailfishos/$APP.desktop" "$PAYLOAD/usr/share/applications/"
for size in 86x86 108x108 128x128 172x172; do
	install -Dm 644 "$ROOT/packaging/icons/sailfishos/$size/legacyclonk.png" \
		"$PAYLOAD/usr/share/icons/hicolor/$size/apps/$APP.png"
done
chmod -R u=rwX,go=rX "$PAYLOAD"

# A newer C library than the one of Sailfish OS 5.1 must not be needed, and no library that a phone does not have
newest_glibc=$("$CROSS-objdump" -T "$PAYLOAD/usr/bin/$APP" | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1)
if [ "$(printf '%s\nGLIBC_2.41\n' "$newest_glibc" | sort -V | tail -1)" != GLIBC_2.41 ]; then
	echo "The app needs $newest_glibc, but Sailfish OS 5.1 has only GLIBC_2.41" >&2
	exit 1
fi
needed=$("$CROSS-objdump" -p "$PAYLOAD/usr/bin/$APP" | sed -n 's/^ *NEEDED *//p')
if unknown=$(grep -vxE 'lib(c|m|dl|pthread|rt)\.so\.[0-9]+|ld-linux-aarch64\.so\.1|libwayland-client\.so\.0|libGLESv2\.so\.2' <<< "$needed"); then
	echo "The app needs libraries that it may not use: $unknown" >&2
	exit 1
fi

VERSION=$(head -1 "$ROOT/AppVersion.txt")
rpmbuild -bb --quiet --target aarch64-linux \
	--define "_topdir $OUT/rpm" --define "_rpmdir $OUT" --define "_rpmfilename %{name}-%{version}-%{release}.%{arch}.rpm" \
	--define "app_version $VERSION" --define "payload $PAYLOAD" \
	"$ROOT/packaging/sailfishos/$APP.spec"
echo "=== $OUT/$APP-$VERSION-1.aarch64.rpm"
