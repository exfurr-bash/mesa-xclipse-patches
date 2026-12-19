# Mesa Xclipse Patchset

[Revisão de X11 e Wayland, testes por software e patches opcionais](audit/README.md)

[O que o Mesa pode evitar no pânico do SGPU](audit/mitigacao-sgpu.md)

**Test 2** includes [patch 0007](patches/0007-xclipse-prime-guard.patch) in the default series. It rejects external buffer imports on the affected Xclipse configuration before calling libdrm. Applications requiring DMA-BUF sharing may fail to start. This is an experimental userspace mitigation. The SGPU kernel panic remains unresolved. Avoid reproducing the PRIME failure on the affected device. [A bounded offscreen GPU test](audit/gpu-titan.md) passed with buffer sharing blocked. Direct accelerated window presentation remains unverified.

Patches 0008 and 0009 handle X11 pixmap import failures and validate DRI3 replies. The four patches in `audit/patches/` are optional, including local DRM device selection for EGL/X11. [Read the test results and limitations](audit/mitigacao-sgpu.md).

A structured patch series integrating native Samsung Xclipse GPU support into the complete upstream Mesa source tree for Termux on Android.

## Overview

This patchset combines Xclipse-specific RadeonSI and RADV modifications with desktop graphics infrastructure and Android Bionic compatibility fixes.

This project preserves X11, GLX, Wayland, EGL, GBM and GLVND support.

## Patch categories

Patch | Description
--- | ---
0001| AMD common infrastructure and ACO
0002| RadeonSI and AMDGPU winsys
0003| RADV Vulkan driver
0004| Shared Mesa infrastructure and Android compatibility
0005| GLX, EGL, DRI3 and X11 integration
0006| Build-system and miscellaneous compatibility changes
0007| Experimental PRIME import guard for Xclipse 530 and unidentified Xclipse devices
0008| EGL/X11 pixmap import errors and descriptor cleanup
0009| DRI3 descriptor counts and multi-plane response length

## Applying the patches

[Compilação, instalação e reversão no Termux](audit/instalacao-termux.md)

Clone the upstream Mesa repository and check out the exact revision specified in "BASE_COMMIT".

```sh
git clone https://gitlab.freedesktop.org/mesa/mesa.git
cd mesa
git checkout "$(cat ../mesa-xclipse-patches/BASE_COMMIT)"
bash ../mesa-xclipse-patches/apply.sh
```

The installer checks the complete series in a temporary index, then stages the combined change in the clean Mesa checkout. It does not build or install binaries.

## Historical results before the import guard

- Native RadeonSI OpenGL 4.6
- OpenGL ES 3.2
- RADV Vulkan 1.4.358 device enumeration
- Accelerated Zink context creation
- Native GLX rendering through Termux:X11
- Experimental DRI3 render-node fallback
- Frame presentation with vertical synchronization
- Android Bionic compatibility
- SELinux enforcing operation

## Tested hardware

Samsung Galaxy A55 with Samsung Xclipse 530 (TITAN), Android 17, AArch64 and Linux kernel 6.1.162.

Initial RadeonSI glxgears testing achieved approximately 112–118 FPS on a 120 Hz display.

## Experimental limitations

- The patch series targets a specific Mesa revision.
- The DRI3 fallback is experimental.
- XFixes region handling requires further refinement.
- EGL X11 and broader application compatibility require additional testing.
- Long-term driver stability has not been established.
- The patch series is not an official Mesa upstream submission.

## Credits

This project incorporates work from:

- "Mesa3D" (https://gitlab.freedesktop.org/mesa/mesa)
- "JimVulkan/mesa-unified-drivers" (https://github.com/JimVulkan/mesa-unified-drivers)
- "JimVulkan/radv-xclipse" (https://github.com/JimVulkan/radv-xclipse)
- "Termux Packages" (https://github.com/termux/termux-packages)
- "Termux:X11" (https://github.com/termux/termux-x11)
- "NoNameWasDefined/termux-packages" (https://github.com/NoNameWasDefined/termux-packages)

Original copyright notices and licensing terms remain applicable to all imported code.
