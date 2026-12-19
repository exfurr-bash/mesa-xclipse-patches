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

# Later patches depend on earlier ones. A single --check invocation checks
# each input against the original index, so simulate the series in order.
echo "Checking patch compatibility..."
tmp="$(mktemp -d)"
cleanup() {
    local f
    for f in "$tmp/index" "$tmp/index.lock" "$tmp/series.diff"; do
        [[ ! -f "$f" ]] || unlink "$f"
    done
    rmdir -- "$tmp"
}
trap cleanup EXIT
(
    export GIT_INDEX_FILE="$tmp/index"
    git read-tree "$BASE"
    for patch in "${patches[@]}"; do
        git apply --cached "$patch"
    done
    git diff --cached --binary --no-ext-diff --no-textconv --no-renames "$BASE" > "$tmp/series.diff"
)
echo "Applying Xclipse patches..."
git apply --index "$tmp/series.diff"
echo "All patches applied successfully."
