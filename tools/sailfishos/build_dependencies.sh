#!/usr/bin/env bash
# Install a compiler for Sailfish OS and cross-build the libraries of the app, on
# Linux with an x86-64 processor. build.sh runs this script by itself.
#
# Everything is linked statically. Libraries of the system (Wayland, EGL, OpenGL ES,
# PulseAudio, D-Bus) are only used at run time. No Sailfish OS SDK is needed: the
# compiler and the headers of these libraries come from conda-forge.
#
# Optional environment:
#   LC_SAILFISH_TOOLS   where to put the compiler (default: build/sailfishos/tools)
#   LC_SAILFISH_PREFIX  where to put the libraries (default: build/sailfishos/prefix)
#   LC_DEPS_WORK        download/build folder (default: build/sailfishos/deps)
#   JOBS                parallel jobs
#
# Needed: cmake, ninja, curl, perl, make and pkg-config
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
export LC_SAILFISH_TOOLS="${LC_SAILFISH_TOOLS:-$ROOT/build/sailfishos/tools}"
INSTALL="${LC_SAILFISH_PREFIX:-$ROOT/build/sailfishos/prefix}"
WORK="${LC_DEPS_WORK:-$ROOT/build/sailfishos/deps}"
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN)}"
# shellcheck source=../dependencies.sh
source "$ROOT/tools/dependencies.sh"

MICROMAMBA_VERSION=2.10.0-0
MICROMAMBA_SHA256=443d1d661dae658b6759b11202ab3f914678e4a0fff571d27c0d574182d1b520
CROSS="$LC_SAILFISH_TOOLS/root/envs/sfcross/bin/aarch64-conda-linux-gnu"
SYSTEM="$LC_SAILFISH_TOOLS/root/envs/sfos"

install_tools()
{
	local mamba="$LC_SAILFISH_TOOLS/micromamba"
	mkdir -p "$LC_SAILFISH_TOOLS" "$WORK"
	if [ ! -x "$mamba" ]; then
		curl -fsSL --retry 3 -o "$mamba.part" \
			"https://github.com/mamba-org/micromamba-releases/releases/download/$MICROMAMBA_VERSION/micromamba-linux-64"
		if [ "$(sha256_of "$mamba.part")" != "$MICROMAMBA_SHA256" ]; then
			echo "The checksum of micromamba is wrong" >&2
			return 1
		fi
		chmod +x "$mamba.part"
		mv "$mamba.part" "$mamba"
	fi
	export MAMBA_ROOT_PREFIX="$LC_SAILFISH_TOOLS/root"
	# Works with C libraries from 2.28 on; Sailfish OS 5.1 has 2.41.
	[ -x "$CROSS-g++" ] || "$mamba" create -y -q -n sfcross --override-channels -c conda-forge --platform linux-64 \
		"gxx_linux-aarch64=16.2" "sysroot_linux-aarch64=2.28"
	# Only for headers and for linking. Not newer than the libraries of the system.
	[ -f "$SYSTEM/include/wayland-client.h" ] || "$mamba" create -y -q -n sfos --override-channels -c conda-forge --platform linux-aarch64 \
		"wayland=1.22" libxkbcommon libegl-devel libgles-devel pulseaudio-client dbus
	command -v wayland-scanner >/dev/null || { echo "wayland-scanner is missing (libwayland-bin on Ubuntu)" >&2; return 1; }
}

copy_system() # The few files of the system that are needed, so that nothing else is found by accident
{
	local stamp="$INSTALL/stamps/system-1" name
	[ -f "$stamp" ] && return 0
	mkdir -p "$INSTALL/include" "$INSTALL/lib/pkgconfig" "$INSTALL/stamps"
	cp -R "$SYSTEM"/include/wayland-*.h "$SYSTEM"/include/{xkbcommon,EGL,GLES2,GLES3,KHR,pulse} "$SYSTEM/include/dbus-1.0/dbus" "$INSTALL/include/"
	cp "$SYSTEM/lib/dbus-1.0/include/dbus/dbus-arch-deps.h" "$INSTALL/include/dbus/"
	for name in wayland-client wayland-cursor wayland-egl xkbcommon EGL GLESv2 pulse; do
		cp -P "$SYSTEM/lib/lib$name".so* "$INSTALL/lib/"
	done
	for name in wayland-client wayland-cursor wayland-egl xkbcommon egl libpulse; do
		sed -e "s|^prefix=.*|prefix=$INSTALL|" -e "s|$SYSTEM|$INSTALL|g" -e '/^Requires.private/d' -e '/^Libs.private/d' \
			"$SYSTEM/lib/pkgconfig/$name.pc" > "$INSTALL/lib/pkgconfig/$name.pc"
	done
	touch "$stamp"
}

build() # name version src [cmake arguments]
{
	local name="$1" version="$2" src="$3" stamp="$INSTALL/stamps/$1-$2"
	shift 3
	[ -f "$stamp" ] && return 0
	echo "=== $name $version"
	cmake "$@" -S "$src" -B "$WORK/build/$name" -G Ninja \
		-DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
		-DCMAKE_TOOLCHAIN_FILE="$ROOT/tools/sailfishos/toolchain.cmake" \
		-DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
		-DCMAKE_INSTALL_PREFIX="$INSTALL" -DCMAKE_INSTALL_LIBDIR=lib \
		-DCMAKE_PREFIX_PATH="$INSTALL" -DCMAKE_FIND_ROOT_PATH="$INSTALL" \
		-DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF
	cmake --build "$WORK/build/$name" --parallel "$JOBS"
	cmake --install "$WORK/build/$name"
	touch "$stamp"
}

build_openssl() # src
{
	local stamp="$INSTALL/stamps/openssl-$OPENSSL_VERSION" build="$WORK/build/openssl"
	[ -f "$stamp" ] && return 0
	echo "=== openssl $OPENSSL_VERSION"
	rm -rf "$build"
	mkdir -p "$build"
	(
		cd "$build"
		"$1/Configure" linux-aarch64 --cross-compile-prefix="$CROSS-" --prefix="$INSTALL" --libdir=lib \
			--openssldir=/etc/pki/tls no-shared no-tests no-apps no-docs no-module no-legacy
		make -j"$JOBS"
		make install_dev
	) > "$build.log" 2>&1 || { tail -50 "$build.log" >&2; return 1; }
	touch "$stamp"
}

patch_sdl2() # src
{
	# SDL only knows windows of xdg-shell. The home screen gives those less room and does not let them turn,
	# so src/C4Sailfish.cpp takes care of the window. Without xdg-shell, SDL leaves it alone.
	sed -i 's/} else if (SDL_strcmp(interface, "xdg_wm_base") == 0) {/} else if (SDL_FALSE) {/' "$1/src/video/wayland/SDL_waylandvideo.c"
	grep -q 'else if (SDL_FALSE)' "$1/src/video/wayland/SDL_waylandvideo.c"
}

SDL2_OPTIONS=(-DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_WAYLAND=ON -DSDL_WAYLAND_SHARED=ON -DSDL_WAYLAND_LIBDECOR=OFF
	-DSDL_WAYLAND_QT_TOUCH=OFF -DSDL_X11=OFF -DSDL_KMSDRM=OFF -DSDL_OPENGL=OFF -DSDL_OPENGLES=ON -DSDL_VULKAN=OFF
	-DSDL_RENDER=OFF -DSDL_PULSEAUDIO=ON -DSDL_PULSEAUDIO_SHARED=ON -DSDL_ALSA=OFF -DSDL_JACK=OFF -DSDL_PIPEWIRE=OFF
	-DSDL_ESD=OFF -DSDL_ARTS=OFF -DSDL_NAS=OFF -DSDL_SNDIO=OFF -DSDL_LIBSAMPLERATE=OFF -DSDL_OSS=OFF
	-DSDL_DBUS=OFF -DSDL_IBUS=OFF -DSDL_FCITX=OFF -DSDL_LIBUDEV=OFF -DSDL_HIDAPI=OFF)
CURL_OPTIONS=(-DCURL_USE_OPENSSL=ON -DOPENSSL_ROOT_DIR="$INSTALL" -DOPENSSL_USE_STATIC_LIBS=ON
	-DCURL_CA_BUNDLE=/etc/pki/tls/certs/ca-bundle.crt -DCURL_CA_PATH=none)
# Otherwise, libraries of this computer would be found
export PKG_CONFIG_LIBDIR="$INSTALL/lib/pkgconfig"
unset PKG_CONFIG_PATH PKG_CONFIG_SYSROOT_DIR

install_tools
copy_system
build_all
echo "The libraries for Sailfish OS are in $INSTALL"
