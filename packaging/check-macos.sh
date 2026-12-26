#!/usr/bin/env bash
# Check each requested architecture, including both halves of a release.
set -euo pipefail
app=$1
shift
plist="$app/Contents/Info.plist"
binary="$app/Contents/MacOS/CINES"
test "$(plutil -extract LSMinimumSystemVersion raw "$plist")" = 12.0
plutil -extract NSHumanReadableCopyright raw "$plist" | grep -F 'Apache-2.0'
for arch in "$@"; do
  minimum=$(xcrun vtool -arch "$arch" -show-build "$binary" | awk '$1 == "minos" {print $2}')
  echo "$arch requires macOS $minimum"
  test "$minimum" = 12.0
done
