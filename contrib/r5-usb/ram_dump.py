#!/usr/bin/env python3
"""Dump camera RAM over USB (ML CHDK PTP) in chunks, with speed + resume.

  python3 tools/ram_dump.py TAG [START END]   (hex; default 0x10000 0x01000000)

Writes roms/R5/ram_<TAG>/<start>.bin per 1 MB chunk (skips chunks already there).
"""
import os, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from mlptp import PTP, OC_CHDK, CHDK_GETMEM

CH = 0x100000
tag = sys.argv[1] if len(sys.argv) > 1 else time.strftime('%H%M%S')
start = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x10000
end = int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x01000000
if start < 0x10000:
    sys.exit('start must be >= 0x10000: reading page 0 reboots the camera')
out = os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'roms', 'R5', f'ram_{tag}')
os.makedirs(out, exist_ok=True)
for attempt in range(5):
    try:
        p = PTP()
        rc, _, _ = p.op(0x1002, (1,), timeout=3000)
        print(f"OpenSession -> {rc:#x}")
        break
    except Exception as e:
        print(f"OpenSession attempt {attempt + 1}: {e}")
        time.sleep(1)
else:
    sys.exit("camera does not answer")
t0 = time.time(); done = 0
for a in range(start, end, CH):
    fn = os.path.join(out, f'{a:08x}.bin')
    if os.path.exists(fn) and os.path.getsize(fn) == CH:
        continue
    rc, _, data = p.op(OC_CHDK, (CHDK_GETMEM, a, CH), timeout=30000)
    if rc != 0x2001 or len(data) != CH:
        sys.exit(f"stop at {a:#x}: rc {rc:#x}, {len(data)} bytes")
    open(fn, 'wb').write(data)
    done += CH
    dt = time.time() - t0
    print(f"{a:08x}  {done/dt/1e6:5.1f} MB/s  {(end-a-CH)/(done/dt)/60:4.1f} min left", flush=True)
print(f"done: {out}")
