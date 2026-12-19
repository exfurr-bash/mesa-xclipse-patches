#!/data/data/com.termux/files/usr/bin/bash
set -eu
cd "$(dirname "$0")"
mkdir -p build
clang -Wall -Werror no-drm.c -o build/no-drm
xml="$(pkg-config --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml"
wayland-scanner client-header "$xml" build/xdg-shell-client-protocol.h
wayland-scanner private-code "$xml" build/xdg-shell.c
clang -Wall -Werror -Ibuild window.c build/xdg-shell.c -o build/window $(pkg-config --cflags --libs egl glesv2 wayland-client wayland-egl x11)
clang -shared -fPIC -Wall -Werror $(pkg-config --cflags libdrm) hide-devices.c -o build/hide-devices.so
clang -Wall -Werror copy-render.c -o build/copy-render $(pkg-config --cflags --libs egl glesv2)
clang -Wall -Werror copy-present.c -o build/copy-present $(pkg-config --cflags --libs x11)
xml="$(pkg-config --variable=pkgdatadir wayland-protocols)/stable/presentation-time/presentation-time.xml"
wayland-scanner client-header "$xml" build/presentation-time.h
wayland-scanner private-code "$xml" build/presentation-time.c
clang -Wall -Werror -Ibuild copy-wayland.c build/xdg-shell.c build/presentation-time.c -o build/copy-wayland $(pkg-config --cflags --libs wayland-client)
