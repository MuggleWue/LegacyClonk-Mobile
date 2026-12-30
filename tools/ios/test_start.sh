#!/usr/bin/env bash
# Start the app in the simulator and check that it draws with the right size from the beginning.
# The log has a line for every size that the app has used. Needs a Mac with Xcode.
#
#   tools/ios/build.sh simulator
#   tools/ios/test_start.sh [folder for screenshots]

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
APP="$ROOT/build/ios/simulator/RelWithDebInfo-iphonesimulator/LegacyClonk.app"
PICTURES="${1:-$ROOT/build/ios/start}"
ID="$(/usr/libexec/PlistBuddy -c 'Print CFBundleIdentifier' "$APP/Info.plist")"
mkdir -p "$PICTURES"

FAILED=
for family in iPad iPhone; do
	# The newest device of this kind
	DEVICE="$(xcrun simctl list devices available --json | python3 -c '
import json, sys
devices = json.load(sys.stdin)["devices"]
found = [d for runtime in sorted(devices) if "iOS" in runtime for d in devices[runtime] if d["name"].startswith(sys.argv[1] + " ")]
print(found[-1]["udid"])' "$family")"
	echo "=== $family: $(xcrun simctl list devices | grep "$DEVICE" | head -1)"
	xcrun simctl bootstatus "$DEVICE" -b > /dev/null
	xcrun simctl install "$DEVICE" "$APP"
	xcrun simctl launch "$DEVICE" "$ID"
	DATA="$(xcrun simctl get_app_container "$DEVICE" "$ID" data)"
	LOG="$DATA/Library/Application Support/LegacyClonk/Clonk.log"
	# Long enough for the loading screen, the main menu and some seconds more
	for ((i = 0; i < 20; ++i)); do
		sleep 3
		xcrun simctl io "$DEVICE" screenshot "$PICTURES/$family-$i.png" > /dev/null 2>&1 || true
	done
	cat "$LOG"
	SIZES="$(grep -c 'Display: ' "$LOG" || true)"
	if [ "$SIZES" != 1 ]; then
		echo "$family: the app used $SIZES sizes after the start instead of 1" >&2
		FAILED=1
	fi
	xcrun simctl shutdown "$DEVICE"
done
[ -z "$FAILED" ]
