#!/usr/bin/env python3
"""Print 32-bit words on the camera whenever they change (ML CHDK PTP).

  python3 tools/watch_mem.py ADDR [ADDR ...]      (hex; Ctrl+C to stop)

Switches Canon's remote mode on first, so LiveView stays on while USB is
connected. Default: 0x2290c (LV_OVERLAYS_MODE, Canon's INFO toggle index).
"""
import os, struct, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from mlptp import PTP, OC_CHDK, CHDK_GETMEM


def main():
    addrs = [int(a, 16) for a in sys.argv[1:]] or [0x2290c]
    if any(a < 0x1000 for a in addrs):   # page 0 unmapped; ML itself reads 0x7300, 0x8f28
        sys.exit("addresses below 0x1000 crash the camera")
    p = PTP()
    p.open()
    for code in (0x9114, 0x9115):
        p.op(code, (1,))
    print("watching " + ' '.join(f'{a:#x}' for a in addrs) + "  (press INFO on the camera; Ctrl+C to stop)")
    last = None
    t0 = time.time()
    try:
        while True:
            vals = []
            for a in addrs:
                rc, _, d = p.op(OC_CHDK, (CHDK_GETMEM, a, 4))
                vals.append(struct.unpack('<I', d)[0] if rc == 0x2001 and len(d) == 4 else None)
            if vals != last:
                print(f"{time.time() - t0:6.1f}s  " + '  '.join(f'{a:#x}={v:#x}' if v is not None else f'{a:#x}=?' for a, v in zip(addrs, vals)), flush=True)
                last = vals
            time.sleep(0.1)
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
