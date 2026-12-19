#!/data/data/com.termux/files/usr/bin/bash
set -eu
cd "$HOME/mesa-unified-drivers/build-wayland"
ninja -j2 src/amd/vulkan/radv_{drirc,entrypoints,tracepoints}.h src/vulkan/runtime/vk_{common_entrypoints,cmd_queue,physical_device_features,physical_device_properties,cmd_enqueue_entrypoints}.h src/vulkan/wsi/wsi_common_entrypoints.h
