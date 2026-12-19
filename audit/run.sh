#!/data/data/com.termux/files/usr/bin/bash
set -eu
umask 077
cd "$(dirname "$0")"
workspace="$HOME"
bash build.sh
[[ -x "build/xvfb$PREFIX/bin/Xvfb" || -x "$(command -v Xvfb)" ]] &&
[[ -f build/series/lib/libEGL_mesa.so && -f build/series/lib/libGLX_mesa.so &&
   -f build/guarded/lib/libEGL_mesa.so &&
   -f build/guarded/lib/libGLX_mesa.so ]] || { echo "Consulte README.md para preparar a pasta build"; exit 2; }
out="$(mktemp -d "$PWD/result.XXXXXX")"
echo "$out"
if [[ "$#" != 0 ]]; then
    [[ "$#" == 2 && "$1" == --replay && -f "$2" && "$(stat -c %s "$2")" == 16384 ]] || exit 2
    cp -- "$2" "$out/replay.rgba"
fi
env -i HOME="$out" AUDIT_WORKSPACE="$workspace" PATH="$PREFIX/bin:/system/bin" PREFIX="$PREFIX" TMPDIR="$TMPDIR" \
    ANDROID_ROOT=/system ANDROID_DATA=/data XDG_RUNTIME_DIR="$out" \
    WAYLAND_DISPLAY=audit LIBGL_ALWAYS_SOFTWARE=1 LIBGL_DRI3_DISABLE=1 \
    MESA_LOADER_DRIVER_OVERRIDE=swrast GALLIUM_DRIVER=softpipe LIBGL_KOPPER_DISABLE=1 \
    VK_DRIVER_FILES=/dev/null MESA_SHADER_CACHE_DISABLE=true \
    strace -f -qq -e trace=openat,ioctl -o "$out/trace" build/no-drm bash session.sh >"$out/session.log" 2>&1 || {
        cat "$out/session.log"
        exit 1
    }
cat "$out/session.log"
test -s "$out/trace"
for library in "$PWD/build/"{series,guarded}/lib/libgallium-26.3.0-devel.so \
               "$PWD/build/"{series,guarded}/lib/lib{EGL,GLX}_mesa.so.0 \
               "$HOME"/opt/mesa-xclipse{,-full}/lib/libEGL_mesa.so.0 \
               "$HOME/opt/mesa-xclipse-full/lib/libGLX_mesa.so.0"; do
    grep -F "$library" "$out/trace" | grep -qE ' = [0-9]+$' || { echo "Missing loader evidence: $library"; exit 1; }
done
if grep -E '/dev/(dri/|mali|kgsl|sgpu)|DRM_IOCTL|killed by SIG(SEGV|ABRT)' "$out/trace"; then
    echo "Unexpected GPU access or process crash" >&2
    exit 1
fi
echo "No GPU device opens or named DRM ioctls in trace"
