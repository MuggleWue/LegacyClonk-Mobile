#!/bin/bash
# Packs the game data with the c4group that was just built. With --server, the
# dedicated server also has to start with this data and to stop on "/quit".
# Usage: tools/ci_smoke_test.sh <build directory> [--server]
set -euo pipefail

TOOLS="$(cd "$(dirname "$0")" && pwd)"
BUILD="$(cd "$1" && pwd)"
export C4GROUP="$BUILD/c4group"

DIR="$(mktemp -d)"
trap 'rm -rf "$DIR"' EXIT
cd "$DIR"

for group in System Graphics; do
	"$TOOLS/make_$group.c4g.sh"
	# c4group does not report every error in its exit code
	test -f "$group.c4g"
	"$C4GROUP" "$group.c4g" -l > list.txt
	grep "Entries" list.txt
done

if [ "${2:-}" = "--server" ]; then
	cp "$BUILD/clonk" .
	export HOME="$DIR"
	(sleep 10; echo "/quit") | ./clonk > server.txt 2>&1 || { cat server.txt; exit 1; }
	cat server.txt
	grep -q "Loading graphics" server.txt
	grep -q "Engine shut down" server.txt
fi
