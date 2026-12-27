#!/usr/bin/env bash
# Build the LegacyClonk app for iPhone and iPad. Needs a Mac with Xcode, CMake,
# Ninja and python3. See docs/apps.md.
#
# Usage:
#   tools/ios/build.sh [simulator|device] [--project-only|--archive]
#
#   simulator       app for the simulator (default)
#   device          app for real devices, as an unsigned LegacyClonk.ipa, or
#                   signed if LC_IOS_TEAM is set
#   --project-only  prepare everything, but build the app in Xcode
#   --archive       also build/ios/LegacyClonk.xcarchive, which tools/ios/upload.sh
#                   signs and sends to TestFlight
#
# Optional environment:
#   LC_IOS_TEAM         Team ID of your Apple developer account, for signing
#   LC_IOS_BUNDLE_ID    identifier of the app (default: io.github.mugglewue.legacyclonk)
#   LC_IOS_BUILD_NUMBER TestFlight needs a new one for each upload of a version
#                       (default: the version)
#   LC_IOS_ARCH, LC_IOS_DEPLOYMENT_TARGET: see build_dependencies.sh
#   LC_CONTENT          the game content, if it is already on this computer (see tools/pack_game_data.py)

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
PLATFORM=simulator
PROJECT_ONLY=
ARCHIVE=
for arg in "$@"; do
	case "$arg" in
		simulator|device) PLATFORM="$arg" ;;
		--project-only) PROJECT_ONLY=1 ;;
		--archive) ARCHIVE=1 ;;
		*) echo "Unknown argument: $arg" >&2; exit 1 ;;
	esac
done
if [ -n "$ARCHIVE" ] && [ "$PLATFORM" != device ]; then
	echo "Only apps for devices can be archived" >&2
	exit 1
fi
ARCH="${LC_IOS_ARCH:-arm64}"
export LC_IOS_DEPLOYMENT_TARGET="${LC_IOS_DEPLOYMENT_TARGET:-16.3}"
OUT="$ROOT/build/ios"
PREFIX="${LC_IOS_PREFIX:-$OUT/prefix-$PLATFORM-$ARCH}"
if [ "$PLATFORM" = device ]; then SDK=iphoneos; else SDK=iphonesimulator; fi

LC_IOS_PREFIX="$PREFIX" "$ROOT/tools/ios/build_dependencies.sh" "$PLATFORM"

echo "=== Game data"
python3 -I "$ROOT/tools/pack_game_data.py" --directory "$OUT/data/game" ${LC_CONTENT:+--content "$LC_CONTENT"}

echo "=== Xcode project"
SIGNING=(-DCMAKE_XCODE_ATTRIBUTE_CODE_SIGN_STYLE=Automatic)
if [ -n "${LC_IOS_TEAM:-}" ]; then
	SIGNING+=(-DCMAKE_XCODE_ATTRIBUTE_DEVELOPMENT_TEAM="$LC_IOS_TEAM")
fi
cmake -G Xcode -S "$ROOT" -B "$OUT/$PLATFORM" \
	-DCMAKE_SYSTEM_NAME=iOS \
	-DCMAKE_OSX_SYSROOT="$SDK" \
	-DCMAKE_OSX_ARCHITECTURES="$ARCH" \
	-DCMAKE_OSX_DEPLOYMENT_TARGET="$LC_IOS_DEPLOYMENT_TARGET" \
	-DCMAKE_PREFIX_PATH="$PREFIX" \
	-DCMAKE_FIND_ROOT_PATH="$PREFIX;$(xcrun --sdk "$SDK" --show-sdk-path)" \
	-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
	-DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
	-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY \
	-DCMAKE_XCODE_ATTRIBUTE_GCC_WARN_64_TO_32_BIT_CONVERSION=NO \
	-DUSE_PCH=OFF \
	-DLC_IOS_GAME_DATA="$OUT/data/game" \
	-DLC_IOS_BUNDLE_ID="${LC_IOS_BUNDLE_ID:-io.github.mugglewue.legacyclonk}" \
	-DLC_IOS_BUILD_NUMBER="${LC_IOS_BUILD_NUMBER:-}" \
	"${SIGNING[@]}"
if [ -n "$PROJECT_ONLY" ]; then
	echo "=== Open $OUT/$PLATFORM/LegacyClonk.xcodeproj in Xcode"
	exit 0
fi

echo "=== App"
XCODE_ARGS=(-project "$OUT/$PLATFORM/LegacyClonk.xcodeproj" -scheme clonk -configuration RelWithDebInfo
	-sdk "$SDK" -destination "generic/platform=$([ "$PLATFORM" = device ] && echo iOS || echo 'iOS Simulator')"
	-derivedDataPath "$OUT/$PLATFORM/DerivedData" ONLY_ACTIVE_ARCH=NO)
if [ "$PLATFORM" = simulator ]; then
	XCODE_ARGS+=(CODE_SIGN_IDENTITY=-)
elif [ -n "${LC_IOS_TEAM:-}" ]; then
	XCODE_ARGS+=(-allowProvisioningUpdates)
else
	XCODE_ARGS+=(CODE_SIGNING_ALLOWED=NO)
fi
xcodebuild "${XCODE_ARGS[@]}" -quiet build

APP="$OUT/$PLATFORM/RelWithDebInfo-$SDK/LegacyClonk.app"
for file in game/System.c4g game/Mobile.c4g de.lproj/InfoPlist.strings PrivacyInfo.xcprivacy Assets.car; do
	if [ ! -e "$APP/$file" ]; then
		echo "$file is missing in $APP:" >&2
		ls -R "$APP" | head -60 >&2
		exit 1
	fi
done
# App Store Connect refuses apps with these classes if Info.plist does not say what they are for
BINARY="$APP/LegacyClonk"
if nm -u "$BINARY" | grep -E '_OBJC_CLASS_\$_(AVCapture|CBCentralManager|CBPeripheralManager|CLLocationManager|CMMotionManager|PHPhotoLibrary)'; then
	echo "The app uses protected functions of the system" >&2
	exit 1
fi
# Info.plist tells Apple that the app contains no encryption of its own (docs/apps.md)
if nm "$BINARY" | grep -E ' [TtSs] _(SSL_CTX_new|EVP_[A-Z][A-Za-z]+Init(_ex)?|AES_(set_)?encrypt(_key)?|mbedtls_ssl_init|wolfSSL_new|gnutls_init)$' ||
	grep -aoE 'OpenSSL [0-9]+\.[0-9]+\.[0-9]+' "$BINARY"; then
	echo "The app contains an encryption library" >&2
	exit 1
fi
if [ "$PLATFORM" = device ]; then
	rm -rf "$OUT/ipa" "$OUT/LegacyClonk.ipa"
	mkdir -p "$OUT/ipa/Payload"
	cp -R "$APP" "$OUT/ipa/Payload/"
	(cd "$OUT/ipa" && zip -qry "$OUT/LegacyClonk.ipa" Payload)
	rm -rf "$OUT/ipa"
	echo "=== $OUT/LegacyClonk.ipa"
	if [ -n "$ARCHIVE" ]; then
		# Put together from the app built above, instead of building it again with "xcodebuild archive"
		XCARCHIVE="$OUT/LegacyClonk.xcarchive"
		rm -rf "$XCARCHIVE"
		mkdir -p "$XCARCHIVE/Products/Applications" "$XCARCHIVE/dSYMs"
		cp -R "$APP" "$XCARCHIVE/Products/Applications/"
		if [ -d "$APP.dSYM" ]; then cp -R "$APP.dSYM" "$XCARCHIVE/dSYMs/"; fi
		python3 "$ROOT/tools/ios/archive_info.py" "$XCARCHIVE" LegacyClonk.app
		echo "=== $XCARCHIVE"
	fi
else
	echo "=== $APP"
fi
