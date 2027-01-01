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

# Tools of the simulator sometimes do not come back
limit() # seconds command...
{
	perl -e 'alarm shift; exec @ARGV or die "$ARGV[0]: $!\n"' "$@"
}

start() # iPad or iPhone
{
	local family="$1" device data log sizes
	# The newest device of this kind
	device="$(xcrun simctl list devices available --json | python3 -c '
import json, re, sys
devices = json.load(sys.stdin)["devices"]
runtimes = sorted((r for r in devices if "iOS" in r), key=lambda r: [int(n) for n in re.findall(r"\d+", r)])
found = [d for r in runtimes for d in devices[r] if d["name"].startswith(sys.argv[1] + " ")]
print(found[-1]["udid"])' "$family")"
	echo "=== $family: $(xcrun simctl list devices | grep "$device" | head -1)"
	# The first start of a device moves its data, which takes more than four minutes on the computers of the CI
	limit 720 xcrun simctl bootstatus "$device" -b | grep -vE '^\s|^$' | tail -3
	echo "$(date +%T) installing"
	limit 120 xcrun simctl install "$device" "$APP"
	echo "$(date +%T) starting"
	limit 60 xcrun simctl launch "$device" "$ID"
	data="$(xcrun simctl get_app_container "$device" "$ID" data)"
	log="$data/Library/Application Support/LegacyClonk/Clonk.log"
	# The main menu starts the music. After that, the size has to stay the same for some seconds.
	for ((i = 0; i < 120; ++i)); do
		if grep -qE 'Musi[ck]: ' "$log" 2> /dev/null; then break; fi
		sleep 1
	done
	sleep 8
	echo "$(date +%T) log:"
	cat "$log" || true
	limit 20 xcrun simctl io "$device" screenshot "$PICTURES/$family.png" || true
	limit 60 xcrun simctl shutdown "$device" || true
	if ! grep -qE 'Musi[ck]: ' "$log"; then
		echo "$family: the app did not get to the main menu" >&2
		return 1
	fi
	# Not the number of lines: on iOS, the log may come back as a single one
	sizes="$( (grep -ao 'Display: [0-9]' "$log" || true) | wc -l | tr -d ' ')"
	echo "$family: sizes of the display: $sizes"
	if [ "$sizes" != 1 ]; then
		echo "$family: the app used $sizes sizes after the start instead of 1" >&2
		return 1
	fi
}

# One after the other, because the computers of the CI are too slow for both
start iPad
start iPhone
