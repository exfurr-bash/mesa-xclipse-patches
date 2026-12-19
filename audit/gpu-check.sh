#!/data/data/com.termux/files/usr/bin/bash
# Explicitly invoked hardware test. Never called from the software-only run.sh.
set -euo pipefail
umask 077
cd "$(dirname "$0")"
[[ "$(id -u)" != 0 ]] || exit 2
base="$PWD/build/series"
test -f "$base/lib/libgallium-26.3.0-devel.so"
test -f "$base/lib/libEGL_mesa.so.0"
clang -Wall -Werror $(pkg-config --cflags libdrm) no-sharing.c -o build/no-sharing
clang -Wall -Werror -DAUDIT_TITAN copy-render.c -o build/titan-render $(pkg-config --cflags --libs egl glesv2)
out="$(mktemp -d "$PWD/result.XXXXXX")"
echo "$out"
env -i HOME="$out" PATH="$PREFIX/bin:/system/bin" PREFIX="$PREFIX" TMPDIR="$TMPDIR" \
    ANDROID_ROOT=/system ANDROID_DATA=/data XDG_RUNTIME_DIR="$out" \
    LD_LIBRARY_PATH="$base/lib:$PREFIX/lib" LIBGL_DRIVERS_PATH="$base/lib/dri" \
    __EGL_VENDOR_LIBRARY_FILENAMES="$base/share/glvnd/egl_vendor.d/50_mesa.json" \
    EGL_PLATFORM=surfaceless MESA_LOADER_DRIVER_OVERRIDE=radeonsi GALLIUM_DRIVER=radeonsi \
    LIBGL_KOPPER_DISABLE=1 MESA_SHADER_CACHE_DISABLE=true VK_DRIVER_FILES=/dev/null \
    timeout -k 2 20 build/no-sharing strace -f -qq -e trace=openat,ioctl -X verbose -o "$out/gpu.trace" \
    build/titan-render "$out/titan.rgba" 2>&1 | tee "$out/gpu.log"
python -B check-gpu-trace.py "$out/gpu.trace" | tee "$out/summary.log"
echo "Replaying saved pixels in a separate session with DRM blocked"
timeout -k 3 120 bash run.sh --replay "$out/titan.rgba" | tee "$out/replay.log"
