#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail
repo="$(cd "$(dirname "$0")/.." && pwd)"
base="$(cat "$repo/BASE_COMMIT")"
mkdir -p "$repo/audit/build"
work="$(mktemp -d "$repo/audit/build/series.XXXXXX")"
trap 'python -B -c "import shutil,sys; shutil.rmtree(sys.argv[1])" "$work"' EXIT
git clone -q --shared --no-checkout "$HOME/mesa-xclipse-full" "$work/mesa"
cd "$work/mesa"
git checkout -q --detach "$base"
bash "$repo/apply.sh"
git diff --exit-code
git diff --cached --name-only | wc -l
for n in 0007 0008 0009; do
    git apply --reverse --check "$repo"/patches/"$n"-*.patch
done
git apply --check "$repo"/audit/patches/*.patch
before="$(git write-tree)"
if bash "$repo/apply.sh"; then exit 1; fi
[[ "$(git write-tree)" == "$before" ]]
echo "PASS: sequential series, guard present, optional fixes compatible, repeat refused"
