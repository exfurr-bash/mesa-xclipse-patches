#!/data/data/com.termux/files/usr/bin/bash
set -eu
[[ -n "${XDG_RUNTIME_DIR:-}" && "$XDG_RUNTIME_DIR" == "$PWD"/result.* ]] || exit 2
out="$XDG_RUNTIME_DIR"
series="$PWD/build/series"
candidate="$PWD/build/guarded"
export LD_PRELOAD="$PWD/build/hide-devices.so"
weston --no-config --backend=headless --fake-seat --renderer=pixman --shell=kiosk --width=320 --height=240 --socket=audit --idle-time=0 >"$out/weston.log" 2>&1 &
wpid=$!
xpid=
cleanup() {
    if [[ -n "$xpid" ]]; then kill "$xpid" 2>/dev/null || true; wait "$xpid" || true; fi
    if [[ -n "${XAUTHORITY:-}" && -f "$XAUTHORITY" ]]; then unlink "$XAUTHORITY"; fi
    kill "$wpid" 2>/dev/null || true
    wait "$wpid" || true
}
trap cleanup EXIT
for i in {1..100}; do [[ -S "$out/audit" ]] && break; sleep .05; done
[[ -S "$out/audit" ]] || { cat "$out/weston.log"; exit 1; }
status=0
test_window() {
    local base="$1" platform="$2"
    echo "$base $platform"
    export LD_LIBRARY_PATH="$base/lib:$PREFIX/lib"
    export LIBGL_DRIVERS_PATH="$base/lib/dri"
    export __EGL_VENDOR_LIBRARY_FILENAMES="$base/share/glvnd/egl_vendor.d/50_mesa.json"
    timeout -k 1 10 build/window "$platform" || status=1
}
full="$AUDIT_WORKSPACE/opt/mesa-xclipse-full"
test_window "$full" wayland
test_window "$AUDIT_WORKSPACE/opt/mesa-xclipse" wayland
test_window "$series" wayland
test_window "$candidate" wayland
AUDIT_CHECK_ERROR=1 test_window "$candidate" wayland
unset LD_LIBRARY_PATH LIBGL_DRIVERS_PATH __EGL_VENDOR_LIBRARY_FILENAMES
xvfb="build/xvfb$PREFIX/bin/Xvfb"
[[ -x "$xvfb" ]] || xvfb="$(command -v Xvfb)"
export XAUTHORITY="$out/.Xauthority"
python - <<'PY'
import os, struct
with open(os.environ['XAUTHORITY'], 'wb') as f:
    f.write(struct.pack('>H',65535))
    for field in [b'', b'', b'MIT-MAGIC-COOKIE-1', os.urandom(16)]:
        f.write(struct.pack('>H',len(field))+field)
PY
"$xvfb" -displayfd 3 -screen 0 320x240x24 -nolisten tcp -auth "$XAUTHORITY" -noreset 3>"$out/display" >"$out/xvfb.log" 2>&1 &
xpid=$!
for i in {1..100}; do [[ -s "$out/display" ]] && break; sleep .05; done
[[ -s "$out/display" ]] || { cat "$out/xvfb.log"; exit 1; }
export DISPLAY=":$(cat "$out/display")"
for prefix in "$full" "$series" "$candidate"; do
    test_window "$prefix" x11
    timeout -k 1 10 glxinfo -B >"$out/glx-${prefix##*/}.log" 2>&1 || status=1
    grep -E 'OpenGL renderer string: .*softpipe' "$out/glx-${prefix##*/}.log" || { cat "$out/glx-${prefix##*/}.log"; status=1; }
    if [[ "$prefix" == "$series" ]]; then
        EGL_PLATFORM=surfaceless timeout -k 1 10 build/copy-render "$out/frame.rgba"
        frame="$out/frame.rgba"
        if [[ -f "$out/replay.rgba" ]]; then
            cmp "$frame" "$out/replay.rgba"
            frame="$out/replay.rgba"
            echo "PASS: replay matches fresh Softpipe frame"
        fi
        timeout -k 1 10 build/copy-present "$frame"
        (cd "$out" && timeout -k 1 10 "$OLDPWD/build/copy-wayland" "$frame")
        # Optional local reference from an earlier run, never generated on hardware here.
        if [[ -f tests/test4-copy/frame-gpu.rgba ]]; then
            cmp "$out/frame.rgba" tests/test4-copy/frame-gpu.rgba
            echo "PASS: saved RGBA frame matches software readback"
        fi
    fi
done
exit "$status"
