#!/usr/bin/env bash
# Cross-build the libraries of the Android app with the Android NDK. Everything
# is static and becomes part of libmain.so, except SDL2, whose Java classes load it.
# Gradle runs this script by itself if the libraries are missing.
#
# Optional environment:
#   ANDROID_NDK_ROOT    the NDK (default: the version in android/app/build.gradle.kts below ANDROID_HOME)
#   LC_ANDROID_PREFIX   where to put the libraries (default: build/android/prefix)
#   LC_ANDROID_ABIS     default: "arm64-v8a x86_64"
#   LC_DEPS_WORK        download/build folder (default: build/android/deps)
#   JOBS                parallel jobs
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
NDK_VERSION="$(sed -n 's/^val NDK_VERSION = "\(.*\)".*/\1/p' "$ROOT/android/app/build.gradle.kts")"
API="$(sed -n 's/^ *minSdk = \([0-9]*\).*/\1/p' "$ROOT/android/app/build.gradle.kts")"
NDK="${ANDROID_NDK_ROOT:-${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}/ndk/$NDK_VERSION}"
if [ ! -f "$NDK/build/cmake/android.toolchain.cmake" ]; then
	echo "The Android NDK $NDK_VERSION is missing. Install it with: sdkmanager \"ndk;$NDK_VERSION\"" >&2
	exit 1
fi
PREFIX="${LC_ANDROID_PREFIX:-$ROOT/build/android/prefix}"
WORK="${LC_DEPS_WORK:-$ROOT/build/android/deps}"
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN)}"
# shellcheck source=../dependencies.sh
source "$ROOT/tools/dependencies.sh"

build() # name version src [cmake arguments]
{
	local name="$1" version="$2" src="$3" stamp="$INSTALL/stamps/$1-$2"
	shift 3
	[ -f "$stamp" ] && return 0
	echo "=== $name $version ($ABI)"
	cmake "$@" -S "$src" -B "$WORK/build/$ABI/$name" -G Ninja \
		-DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
		-DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
		-DANDROID_ABI="$ABI" -DANDROID_PLATFORM="android-$API" -DANDROID_STL=c++_shared \
		-DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
		-DCMAKE_INSTALL_PREFIX="$INSTALL" -DCMAKE_INSTALL_LIBDIR=lib \
		-DCMAKE_PREFIX_PATH="$INSTALL" -DCMAKE_FIND_ROOT_PATH="$INSTALL" \
		-DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF
	cmake --build "$WORK/build/$ABI/$name" --parallel "$JOBS"
	cmake --install "$WORK/build/$ABI/$name"
	mkdir -p "$INSTALL/stamps"
	touch "$stamp"
}

build_openssl() # src
{
	local stamp="$INSTALL/stamps/openssl-$OPENSSL_VERSION" build="$WORK/build/$ABI/openssl" target
	[ -f "$stamp" ] && return 0
	case "$ABI" in
		arm64-v8a) target=android-arm64 ;;
		x86_64) target=android-x86_64 ;;
		*) echo "No OpenSSL target for $ABI" >&2; return 1 ;;
	esac
	echo "=== openssl $OPENSSL_VERSION ($ABI)"
	rm -rf "$build"
	mkdir -p "$build"
	(
		cd "$build"
		export ANDROID_NDK_ROOT="$NDK"
		PATH="$(echo "$NDK"/toolchains/llvm/prebuilt/*/bin):$PATH"
		"$1/Configure" "$target" "-D__ANDROID_API__=$API" --prefix="$INSTALL" --libdir=lib \
			--openssldir=/system/etc/security no-shared no-tests no-apps no-docs no-module no-legacy
		make -j"$JOBS"
		make install_dev
	) > "$build.log" 2>&1 || { tail -50 "$build.log" >&2; return 1; }
	mkdir -p "$INSTALL/stamps"
	touch "$stamp"
}

for ABI in ${LC_ANDROID_ABIS:-arm64-v8a x86_64}; do
	INSTALL="$PREFIX/$ABI"
	SDL2_OPTIONS=(-DSDL_SHARED=ON -DSDL_STATIC=OFF)
	CURL_OPTIONS=(-DCURL_USE_OPENSSL=ON -DOPENSSL_ROOT_DIR="$INSTALL" -DOPENSSL_USE_STATIC_LIBS=ON
		-DCURL_CA_BUNDLE=none -DCURL_CA_PATH=/system/etc/security/cacerts)
	build_all
done
# The Java classes of SDL have to match the library
rm -rf "$PREFIX/sdl-java"
cp -R "$WORK/src/SDL2-$SDL2_VERSION/android-project/app/src/main/java" "$PREFIX/sdl-java"
# SDL does not tell the keyboard what the text field of the game contains. From Android 11 on, it ignores the
# backspace key for characters that the keyboard does not know, so a text that is already there could not be deleted.
patch -d "$PREFIX/sdl-java" -p1 --no-backup-if-mismatch << 'EOF'
--- a/org/libsdl/app/SDLActivity.java
+++ b/org/libsdl/app/SDLActivity.java
@@ -2020,6 +2020,12 @@
            }
         }
 
+        final Editable content = getEditable();
+        final int known = content == null ? 0 : Math.max(Selection.getSelectionStart(content), 0);
+        for (int i = known; i < beforeLength; ++i) {
+            nativeGenerateScancodeForUnichar('\b');
+        }
+
         if (!super.deleteSurroundingText(beforeLength, afterLength)) {
             return false;
         }
EOF
# Tells Gradle that the libraries are those of these scripts
cat "$ROOT/tools/dependencies.sh" "${BASH_SOURCE[0]}" > "$PREFIX/dependencies.txt"
echo "The libraries for Android are in $PREFIX"
