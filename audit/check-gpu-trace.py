"""Check verbose strace records from the bounded Termux TITAN test."""
from pathlib import Path
import re
import sys

trace = Path(sys.argv[1]).read_text()
lib = Path(__file__).resolve().parent / "build/series/lib"
for path in (lib / 'libEGL_mesa.so.0', lib / 'libgallium-26.3.0-devel.so', '/dev/dri/renderD128'):
    if not re.search(r'openat\([^\n]*"' + re.escape(str(path)) + r'"[^\n]* = [0-9]+$', trace, re.M):
        sys.exit(f'Missing successful open for {path}')

# The low 16 bits identify the DRM command on this AArch64 target.
calls = re.findall(r'ioctl\(-?\d+, (0x[0-9a-f]+)[^\n]*', trace)
if not calls or len(calls) != trace.count('ioctl('):
    sys.exit("Could not decode all ioctl commands")
if any(int(code, 16) & 0xffff in (0x642d, 0x642e, 0x640a, 0x640b) for code in calls):
    sys.exit("Unexpected DRM PRIME or GEM sharing attempt")
if re.search(r'killed by SIG|/dev/dri/card', trace):
    sys.exit("Unexpected process failure or display device access")
submits = sum((int(code, 16) & 0xffff) == 0x6444 for code in calls)
ok = len(re.findall(r'ioctl\(\d+, 0x[0-9a-f]*6444\b[^\n]* = 0$', trace, re.M))
if not ok or ok != submits:
    sys.exit(f'AMDGPU submission status incomplete or failed ({ok}/{submits})')
failed = [line for line in trace.splitlines() if 'ioctl(' in line and ' = -1 ' in line]
info = sum('0x40206445 ' in line and ' = -1 EINVAL ' in line for line in failed)
if info != len(failed):
    sys.exit("Unexpected ioctl error, check local trace")
print(f"AMDGPU_INFO EINVAL: {info}")
print(f"PASS: series EGL and Gallium, renderD128, {ok}/{submits} AMDGPU submissions, no DRM sharing")
