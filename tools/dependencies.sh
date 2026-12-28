# The libraries of the apps, with pinned versions and checksums. Included by build_dependencies.sh of each
# platform, which first defines:
#   WORK                      folder for downloads
#   INSTALL                   folder that gets the libraries, set before build_all is called
#   build name version src [cmake arguments]    builds and installs a library with CMake, once per version
#   patch_sdl2 src            changes the source of SDL2, if the platform needs that
#   build_openssl src         only if the platform needs it (not iOS, see docs/apps.md)
# After changing a version, change its checksum as well.

ZLIB_VERSION=1.3.2
ZLIB_SHA256=bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16
LIBPNG_VERSION=1.6.59
LIBPNG_SHA256=d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389
LIBJPEG_TURBO_VERSION=3.2.2
LIBJPEG_TURBO_SHA256=6d47c2b56790451c118a7a5d6a905c7a0f0ca51ba7adeaf5321f576d95ed385a
FREETYPE_VERSION=2.14.3
FREETYPE_SHA256=36bc4f1cc413335368ee656c42afca65c5a3987e8768cc28cf11ba775e785a5f
# (3.5 is the version with long-term support, until 2030)
OPENSSL_VERSION=3.5.10
OPENSSL_SHA256=809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03
CURL_VERSION=8.24.0
CURL_SHA256=fc2186817a3966cc99567da5d7284bcd5ed0538d654a634f666ebeeeebe4b174
FMT_VERSION=12.2.1
FMT_SHA256=449374d74f31b67796dece454d59b93e6f1538efcce0e9ac78000c98142c139e
SDL2_VERSION=2.32.10
SDL2_SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
SDL2_MIXER_VERSION=2.8.2
SDL2_MIXER_SHA256=938dff531d00ace2296557a6599abe6f34599e2f34f0a4a08a397e2ccac8b8f7
# The version that SDL2_mixer contains as a submodule
LIBXMP_VERSION=1e4b00d677c217ba303ffaa4f5d4a0e6a0cbf22c
LIBXMP_SHA256=c9600a2f8f6bbf1d17488eb689ca99d9e49b40fa3ca4115f1ac9c57ba9219b36

SDL_MIXER_OPTIONS="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/music/sdl_mixer.cmake"

sha256_of() # file
{
	if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

fetch() # name sha256 url... -> SRC
{
	local name="$1" checksum="$2" url archive
	shift 2
	SRC="$WORK/src/$name"
	if [ -f "$SRC/.complete" ]; then return 0; fi
	mkdir -p "$WORK/src"
	for url in "$@"; do
		archive="$WORK/src/$name.archive"
		echo "== Downloading $url"
		curl -fsSL --retry 3 --connect-timeout 20 -o "$archive" "$url" || continue
		if [ "$(sha256_of "$archive")" != "$checksum" ]; then
			echo "== The checksum of $url is wrong" >&2
			continue
		fi
		rm -rf "$SRC"
		mkdir -p "$SRC"
		tar -xf "$archive" -C "$SRC" --strip-components=1
		rm "$archive"
		touch "$SRC/.complete"
		return 0
	done
	echo "ERROR: could not download $name" >&2
	return 1
}

# Options that differ between the platforms: SDL2_OPTIONS, CURL_OPTIONS
build_all()
{
	local github=https://github.com sourceforge=https://downloads.sourceforge.net/project

	fetch "zlib-$ZLIB_VERSION" "$ZLIB_SHA256" "$github/madler/zlib/releases/download/v$ZLIB_VERSION/zlib-$ZLIB_VERSION.tar.gz"
	build zlib "$ZLIB_VERSION" "$SRC" -DZLIB_BUILD_SHARED=OFF -DZLIB_BUILD_TESTING=OFF
	# This file demands the shared library, too. CMake finds zlib without it.
	rm -rf "$INSTALL/lib/cmake/zlib"

	fetch "libpng-$LIBPNG_VERSION" "$LIBPNG_SHA256" "$sourceforge/libpng/libpng16/$LIBPNG_VERSION/libpng-$LIBPNG_VERSION.tar.xz" \
		"https://download.sourceforge.net/libpng/libpng-$LIBPNG_VERSION.tar.xz"
	build libpng "$LIBPNG_VERSION" "$SRC" -DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_FRAMEWORK=OFF -DPNG_TESTS=OFF -DPNG_TOOLS=OFF

	fetch "libjpeg-turbo-$LIBJPEG_TURBO_VERSION" "$LIBJPEG_TURBO_SHA256" \
		"$github/libjpeg-turbo/libjpeg-turbo/releases/download/$LIBJPEG_TURBO_VERSION/libjpeg-turbo-$LIBJPEG_TURBO_VERSION.tar.gz"
	build libjpeg-turbo "$LIBJPEG_TURBO_VERSION" "$SRC" -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_SIMD=OFF \
		-DWITH_TURBOJPEG=OFF -DWITH_TOOLS=OFF -DWITH_TESTS=OFF

	fetch "freetype-$FREETYPE_VERSION" "$FREETYPE_SHA256" "$sourceforge/freetype/freetype2/$FREETYPE_VERSION/freetype-$FREETYPE_VERSION.tar.xz" \
		"https://download-mirror.savannah.gnu.org/releases/freetype/freetype-$FREETYPE_VERSION.tar.xz"
	build freetype "$FREETYPE_VERSION" "$SRC" -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_BROTLI=ON -DFT_DISABLE_PNG=ON

	if declare -F build_openssl >/dev/null; then
		fetch "openssl-$OPENSSL_VERSION" "$OPENSSL_SHA256" "$github/openssl/openssl/releases/download/openssl-$OPENSSL_VERSION/openssl-$OPENSSL_VERSION.tar.gz"
		build_openssl "$SRC"
	fi

	fetch "curl-$CURL_VERSION" "$CURL_SHA256" "$github/curl/curl/releases/download/curl-${CURL_VERSION//./_}/curl-$CURL_VERSION.tar.xz"
	build curl "$CURL_VERSION" "$SRC" -DBUILD_STATIC_LIBS=ON -DBUILD_CURL_EXE=OFF -DBUILD_LIBCURL_DOCS=OFF -DBUILD_MISC_DOCS=OFF \
		-DENABLE_CURL_MANUAL=OFF -DHTTP_ONLY=ON -DCURL_ZLIB=ON -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF -DCURL_USE_LIBPSL=OFF \
		-DCURL_USE_LIBSSH2=OFF -DUSE_NGHTTP2=OFF -DUSE_LIBIDN2=OFF "${CURL_OPTIONS[@]}"

	fetch "fmt-$FMT_VERSION" "$FMT_SHA256" "$github/fmtlib/fmt/archive/refs/tags/$FMT_VERSION.tar.gz"
	build fmt "$FMT_VERSION" "$SRC" -DFMT_TEST=OFF -DFMT_DOC=OFF

	fetch "SDL2-$SDL2_VERSION" "$SDL2_SHA256" "$github/libsdl-org/SDL/releases/download/release-$SDL2_VERSION/SDL2-$SDL2_VERSION.tar.gz"
	if declare -F patch_sdl2 >/dev/null; then patch_sdl2 "$SRC"; fi
	build SDL2 "$SDL2_VERSION" "$SRC" -DSDL_TEST=OFF -DSDL_TESTS=OFF "${SDL2_OPTIONS[@]}"

	fetch "libxmp-$LIBXMP_VERSION" "$LIBXMP_SHA256" "$github/libsdl-org/libxmp/archive/$LIBXMP_VERSION.tar.gz"
	local libxmp="$SRC"
	fetch "SDL2_mixer-$SDL2_MIXER_VERSION" "$SDL2_MIXER_SHA256" \
		"$github/libsdl-org/SDL_mixer/releases/download/release-$SDL2_MIXER_VERSION/SDL2_mixer-$SDL2_MIXER_VERSION.tar.gz"
	if [ ! -f "$SRC/external/libxmp/CMakeLists.txt" ]; then
		mkdir -p "$SRC/external/libxmp"
		cp -R "$libxmp/." "$SRC/external/libxmp/"
	fi
	build SDL2_mixer "$SDL2_MIXER_VERSION" "$SRC" -C "$SDL_MIXER_OPTIONS" -DSDL2MIXER_SAMPLES=OFF
}
