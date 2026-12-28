#!/usr/bin/env bash
# Print the version of the app from AppVersion.txt, and the version code that
# Android needs: 1.2.3 becomes 10203.
#
#   tools/release/version.sh          1.2.3
#   tools/release/version.sh --code   10203

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
version="$(tr -d '\r\n' < "$ROOT/AppVersion.txt")"
if ! [[ "$version" =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]?)\.(0|[1-9][0-9]?)$ ]]; then
	echo "AppVersion.txt must contain a version like 1.2.3 (the last two numbers up to 99), not \"$version\"" >&2
	exit 1
fi
if [ "${1:-}" = --code ]; then
	echo $((BASH_REMATCH[1] * 10000 + BASH_REMATCH[2] * 100 + BASH_REMATCH[3]))
else
	echo "$version"
fi
