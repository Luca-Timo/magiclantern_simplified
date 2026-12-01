#!/usr/bin/env python3
"""Do ML's zebras / false color line up with the LV image ML computed them from?

  python3 tools/zebra_check.py [SYM]     (default dist/R5_210_dx_v39/magiclantern.sym)

Reads, within a fraction of a second:
  * ML's LV copy (r5_lv_yuv422(), 1024x682 8-bit UYVY)
  * ML's indexed overlay buffer (bmp_vram_real(), 720x480 at pitch 2048)
and writes logs/zebra_check/overlay.png: the LV image scaled to 720x480 with
every non-transparent ML pixel painted on top, plus lv.png and ml.png.
If the stripes sit on the bright areas in overlay.png, ML's own mapping is
right and any offset on the camera comes from how the layers are composited.
"""
import os, struct, sys, time
HERE = os.path.dirname(__file__)
sys.path.insert(0, HERE)
from mlptp import PTP, OC_CHDK, CHDK_GETMEM
from lv_ml import syms, uyvy_to_rgb, W as LW, H as LH
from lv_ch3 import write_png

CHDK_CALL = 3
PITCH, BW, BH = int(os.environ.get("PITCH", "960")), 720, 480   # BMPPITCH: 960 with the own layer (v18+), 2048 before
# a few ML palette colours (indexed2rgbLUT in src/bmp.c, ARGB) for the picture
PAL = {1: (0xeb, 0xeb, 0xeb), 2: (0, 0, 0), 4: (0xa3, 0x38, 0), 5: (0x20, 0xbb, 0xd9), 6: (0, 0x99, 0),
       7: (1, 0xad, 1), 8: (0xea, 0, 1), 9: (0, 0x42, 0xd4), 12: (0xc8, 0, 0), 13: (0, 0, 0xa8)}


def main():
    import numpy as np
    s = syms(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'dist', 'R5_210_dx_v39', 'magiclantern.sym'))
    p = PTP()
    p.open()
    for code in (0x9114, 0x9115):
        p.op(code, (1,))
    wait = int(os.environ.get('WAIT', '5'))
    print(f"waiting {wait}s: clean INFO view, zebras / false color on, ML menu closed")
    time.sleep(wait)

    def call(name):
        rc, par, _ = p.op_data(OC_CHDK, (CHDK_CALL,), struct.pack('<I', s[name]))
        return par[0] if rc == 0x2001 and par else 0

    def mem(a, n):
        rc, _, d = p.op(OC_CHDK, (CHDK_GETMEM, a, n), timeout=30000)
        if rc != 0x2001 or len(d) != n:
            sys.exit(f"GetMemory {a:#x}+{n:#x} -> {rc:#x}")
        return d

    bmp = call('bmp_vram_real')
    rows = b''.join(mem(bmp + y * PITCH, BW) for y in range(BH))
    # v39+: read ML's last frame (calling r5_lv_yuv422() over USB with EDMAC on crashed the camera)
    lvp = struct.unpack('<I', mem(s['r5_lv_buf_ptr'], 4))[0] if 'r5_lv_buf_ptr' in s else call('r5_lv_yuv422')
    lv = mem(lvp, LW * LH * 2)
    print(f"bmp_vram_real {bmp:#x}, LV copy {lvp:#x}")

    out = os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'logs', 'zebra_check')
    os.makedirs(out, exist_ok=True)
    rgb, *_ = uyvy_to_rgb(lv)
    lvimg = np.frombuffer(rgb, np.uint8).reshape(LH, LW, 3)
    write_png(os.path.join(out, 'lv.png'), LW, LH, rgb)
    # nearest-neighbour scale 1024x682 -> 720x480 (what ML's BM2LV maps)
    ys = (np.arange(BH) * LH // BH)
    xs = (np.arange(BW) * LW // BW)
    small = lvimg[ys][:, xs].copy()
    idx = np.frombuffer(rows, np.uint8).reshape(BH, BW)
    ml = np.zeros((BH, BW, 3), np.uint8)
    drawn = (idx != 0) & (idx != 3)
    for k, c in PAL.items():
        ml[idx == k] = c
    other = drawn & ~np.isin(idx, list(PAL))
    ml[other] = (255, 0, 255)
    write_png(os.path.join(out, 'ml.png'), BW, BH, ml.tobytes())
    ov = small.copy()
    ov[drawn] = ml[drawn]
    write_png(os.path.join(out, 'overlay.png'), BW, BH, ov.tobytes())
    vals, cnt = np.unique(idx[drawn], return_counts=True)
    print("ML pixels drawn: " + ', '.join(f'{v:#04x}:{c}' for v, c in zip(vals, cnt)))
    print(f"saved {out}/overlay.png, lv.png, ml.png")


if __name__ == '__main__':
    main()
