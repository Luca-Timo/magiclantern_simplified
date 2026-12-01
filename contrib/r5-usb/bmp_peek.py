#!/usr/bin/env python3
"""Read ML's indexed overlay buffer and the zebra 'mirror' over USB.

  python3 tools/bmp_peek.py [SYM]       (default dist/R5_210_dx_v19/magiclantern.sym)

Calls bmp_vram_real() and get_bvram_mirror() on the camera (CHDK CallFunction),
reads rows of the 720x480 ML screen from both (R5: pitch 2048) and prints which
palette indices they contain. Zebras only draw where the overlay pixel is 0 or
equal to the mirror; 0x03 = COLOR_TRANSPARENT_BLACK, 0x00 = COLOR_EMPTY.
Also saves the whole 720x480 area of both buffers to logs/bmp_peek/.
"""
import os, struct, sys, time
from collections import Counter
HERE = os.path.dirname(__file__)
sys.path.insert(0, HERE)
from mlptp import PTP, OC_CHDK, CHDK_GETMEM
from lv_ml import syms

CHDK_CALL = 3
PITCH, W, H = int(os.environ.get("PITCH", "960")), 720, 480   # BMPPITCH: 960 with the own layer (v18+), 2048 before


def main():
    s = syms(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'dist', 'R5_210_dx_v19', 'magiclantern.sym'))
    p = PTP()
    p.open()
    for code in (0x9114, 0x9115):
        p.op(code, (1,))
    wait = int(os.environ.get('WAIT', '5'))
    print(f"waiting {wait}s: clean INFO view, zebras on, ML menu closed")
    time.sleep(wait)

    def call(name):
        rc, par, _ = p.op_data(OC_CHDK, (CHDK_CALL,), struct.pack('<I', s[name]))
        return par[0] if rc == 0x2001 and par else None

    def mem(a, n):
        rc, _, d = p.op(OC_CHDK, (CHDK_GETMEM, a, n), timeout=30000)
        if rc != 0x2001 or len(d) != n:
            sys.exit(f"GetMemory {a:#x}+{n:#x} -> {rc:#x}")
        return d

    out = os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'logs', 'bmp_peek')
    os.makedirs(out, exist_ok=True)
    for name in ('bmp_vram_real', 'get_bvram_mirror'):
        base = call(name)
        print(f"{name}() -> {base:#010x}" if base else f"{name}() -> NULL")
        if not base or base < 0x1000:
            continue
        rows = bytearray()
        for y in range(H):
            rows += mem(base + y * PITCH, W)
        open(os.path.join(out, f'{name}.bin'), 'wb').write(rows)
        c = Counter(rows)
        print("  whole 720x480: " + ', '.join(f'{k:#04x}:{v}' for k, v in c.most_common(8)))
        for y in (60, 240, 420):
            r = Counter(rows[y * W:(y + 1) * W])
            print(f"  row {y}: " + ', '.join(f'{k:#04x}:{v}' for k, v in r.most_common(4)))


if __name__ == '__main__':
    main()
