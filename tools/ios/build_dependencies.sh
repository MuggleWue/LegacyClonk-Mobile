#!/usr/bin/env bash
# Cross-build the libraries of the app for iPhone and iPad on a Mac. Everything is static.
# build.sh runs this script by itself.
#
# Usage:
#   LC_IOS_PREFIX=/path/to/prefix tools/ios/build_dependencies.sh [simulator|device]
#
# Optional environment:
#   LC_IOS_ARCH                 arm64 (default), or x86_64 for the simulator on Intel Macs
#   LC_IOS_DEPLOYMENT_TARGET    oldest supported system (default: 16.3)
#   LC_DEPS_WORK                download/build folder (default: build/ios/deps)
#   JOBS                        parallel jobs
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PLATFORM="${1:-simulator}"
ARCH="${LC_IOS_ARCH:-arm64}"
TARGET="${LC_IOS_DEPLOYMENT_TARGET:-16.3}"
INSTALL="${LC_IOS_PREFIX:?Set LC_IOS_PREFIX to the folder for the libraries}"
WORK="${LC_DEPS_WORK:-$ROOT/build/ios/deps}"
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN)}"
case "$PLATFORM-$ARCH" in
	simulator-arm64|simulator-x86_64) SDK=iphonesimulator ;;
	device-arm64) SDK=iphoneos ;;
	*) echo "Unknown platform: $PLATFORM $ARCH" >&2; exit 1 ;;
esac
SDK_PATH="$(xcrun --sdk "$SDK" --show-sdk-path)"
# shellcheck source=../dependencies.sh
source "$ROOT/tools/dependencies.sh"
mkdir -p "$INSTALL/stamps"

build() # name version src [cmake arguments]
{
	local name="$1" version="$2" src="$3" stamp="$INSTALL/stamps/$1-$2"
	shift 3
	[ -f "$stamp" ] && return 0
	echo "=== $name $version ($PLATFORM $ARCH)"
	# find_* only sees our libraries and those of iOS, not those of the Mac
	cmake "$@" -S "$src" -B "$WORK/build/$PLATFORM-$ARCH/$name" -G Ninja \
		-DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
		-DCMAKE_SYSTEM_NAME=iOS -DCMAKE_SYSTEM_PROCESSOR="$ARCH" \
		-DCMAKE_OSX_SYSROOT="$SDK_PATH" -DCMAKE_OSX_ARCHITECTURES="$ARCH" -DCMAKE_OSX_DEPLOYMENT_TARGET="$TARGET" \
		-DCMAKE_MACOSX_BUNDLE=OFF -DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_INSTALL_PREFIX="$INSTALL" -DCMAKE_INSTALL_LIBDIR=lib \
		-DCMAKE_PREFIX_PATH="$INSTALL" -DCMAKE_FIND_ROOT_PATH="$INSTALL;$SDK_PATH" \
		-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
		-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY \
		-DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF
	cmake --build "$WORK/build/$PLATFORM-$ARCH/$name" --parallel "$JOBS"
	cmake --install "$WORK/build/$PLATFORM-$ARCH/$name"
	touch "$stamp"
}

# Apple wants an explanation for each access to Bluetooth (part of HIDAPI) and motion sensors that
# an app contains, even if it is not used. Game controllers work without.
SDL2_OPTIONS=(-DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_HIDAPI=OFF -DSDL_SENSOR=OFF)
patch_sdl2() # src
{
	# The same goes for using the motion sensors as a joystick
	sed -i.orig '/^#define SDL_JOYSTICK_iOS_ACCELEROMETER$/d; /^#import <CoreMotion/d' "$1/src/joystick/iphoneos/SDL_mfijoystick.m"
}
# No OpenSSL: the app may only contain encryption of the system, or Apple wants papers for it.
# It only plays over the local network, which needs none.
CURL_OPTIONS=(-DCURL_ENABLE_SSL=OFF -DCURL_DISABLE_HTTP_AUTH=ON)
build_all
echo "The libraries for iPhone and iPad ($PLATFORM) are in $INSTALL"
