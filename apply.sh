#!/usr/bin/env bash

set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
BASE="$(cat "$ROOT/BASE_COMMIT")"
CURRENT="$(git rev-parse HEAD)"

if [[ "$CURRENT" != "$BASE" ]]; then
    echo "Unsupported Mesa revision."
    echo "Expected: $BASE"
    echo "Current:  $CURRENT"
    exit 1
fi

if [[ -n "$(git status --porcelain)" ]]; then
    echo "Mesa working tree is not clean."
    exit 1
fi

patches=()

while IFS= read -r patch; do
    [[ -z "$patch" ]] && continue
    patches+=("$ROOT/patches/$patch")
done < "$ROOT/patches/series"

echo "Checking patch compatibility..."
git apply --index --check "${patches[@]}"

echo "Applying Xclipse patches..."
git apply --index "${patches[@]}"

echo "All patches applied successfully."
