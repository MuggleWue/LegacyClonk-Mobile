#!/usr/bin/env bash
# Sign the Android app with the release key and check the result.
#
#   tools/release/sign_apk.sh app-release-unsigned.apk LegacyClonk-1.0.0.apk
#
# Environment:
#   ANDROID_KEYSTORE           path of the key store (PKCS #12)
#   ANDROID_KEYSTORE_PASSWORD  its password
#   ANDROID_KEY_ALIAS          name of the key in it (default: legacyclonk)
#   ANDROID_BUILD_TOOLS        folder with apksigner, aapt2 and zipalign
#                              (default: the newest one in ANDROID_HOME)
#
# Android only installs an update that is signed with the same key as the app on
# the device. The fingerprint of the key is therefore in release_key.sha256, and
# an app that is signed with another one is refused here.

set -euo pipefail

if [ $# -ne 2 ]; then
	echo "Usage: $0 <unsigned.apk> <signed.apk>" >&2
	exit 1
fi
UNSIGNED="$1"
SIGNED="$2"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
: "${ANDROID_KEYSTORE:?is missing}"
: "${ANDROID_KEYSTORE_PASSWORD:?is missing}"
export ANDROID_KEYSTORE_PASSWORD
if [ -z "${ANDROID_BUILD_TOOLS:-}" ]; then
	ANDROID_BUILD_TOOLS="$(find "${ANDROID_HOME:?is missing}/build-tools" -mindepth 1 -maxdepth 1 | sort -V | tail -1)"
fi

fail() {
	echo "$1" >&2
	rm -f "$SIGNED" "$SIGNED.idsig"
	exit 1
}

version="$("$HERE/version.sh")"
code="$("$HERE/version.sh" --code)"
badging="$("$ANDROID_BUILD_TOOLS/aapt2" dump badging "$UNSIGNED")"
package="$(sed -n '1p' <<< "$badging")"
if [[ "$package" != *" versionCode='$code' versionName='$version'"* ]]; then
	fail "The app does not have the version $version ($code) of AppVersion.txt: $package"
fi
if grep -q '^application-debuggable' <<< "$badging"; then
	fail "This is a debug build. Build it with ./gradlew assembleRelease."
fi
"$ANDROID_BUILD_TOOLS/zipalign" -c -P 16 4 "$UNSIGNED" || fail "The app is not aligned for devices with 16 KB pages."

"$ANDROID_BUILD_TOOLS/apksigner" sign --ks "$ANDROID_KEYSTORE" --ks-pass env:ANDROID_KEYSTORE_PASSWORD \
	--ks-key-alias "${ANDROID_KEY_ALIAS:-legacyclonk}" --v4-signing-enabled false --out "$SIGNED" "$UNSIGNED"

certificates="$("$ANDROID_BUILD_TOOLS/apksigner" verify --print-certs "$SIGNED")" || fail "The signature is not valid."
actual="$(sed -n 's/^.*certificate SHA-256 digest: //p' <<< "$certificates" | sort -u)"
if [ ! -s "$HERE/release_key.sha256" ]; then
	fail "tools/release/release_key.sha256 is missing. The fingerprint of this key is: $actual"
fi
expected="$(tr -d '\r\n' < "$HERE/release_key.sha256")"
if [ "$actual" != "$expected" ]; then
	fail "Signed with another key ($actual) than the earlier releases ($expected)."
fi
echo "=== $SIGNED: $version ($code), certificate $actual"
