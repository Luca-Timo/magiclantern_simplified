#!/usr/bin/env python3
"""Check ML's own LiveView copy (v11, platform/R5.210/r5_lvbuf.c) over USB.

  python3 tools/lv_ml.py [N] [SYM]     N grabs (default 3), SYM = magiclantern.sym of
                                       the build on the card (default dist/R5_210_dx_v39)

Calls r5_lv_yuv422() on the camera through CHDK CallFunction (the same function
zebras / peaking / histogram get their image from), reads the 8-bit UYVY buffer
it returns, saves .raw + .png to logs/lv_ml/, and prints ML's copy counters
(copies, errors, last copy time in us).
"""
import os, struct, sys, time

HERE = os.path.dirname(__file__)
sys.path.insert(0, HERE)
from lv_ch3 import write_png

W, H = 1024, 682
OC_CHDK, CHDK_GETMEM, CHDK_CALL = 0x9999, 1, 3


def syms(path):
    out = {}
    for line in open(path):
        p = line.split()
        if len(p) == 2:
            out[p[1]] = int(p[0], 16)
    return out


def uyvy_to_rgb(raw):
    import numpy as np
    a = np.frombuffer(raw, np.uint8).reshape(H, W // 2, 4).astype(np.float32)
    u, y0, v, y1 = a[..., 0] - 128, a[..., 1], a[..., 2] - 128, a[..., 3]   # DIGIC 6+: chroma + 0x80
    y = np.stack([y0, y1], 2).reshape(H, W)
    u = np.repeat(u, 2, 1); v = np.repeat(v, 2, 1)
    rgb = np.stack([y + 1.402 * v, y - 0.344 * u - 0.714 * v, y + 1.772 * u], 2)
    return np.clip(rgb, 0, 255).astype(np.uint8).tobytes(), int(y.min()), int(y.max()), round(float(y.mean()), 1)


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 3
    sym = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'dist', 'R5_210_dx_v39', 'magiclantern.sym')
    s = syms(sym)
    fn = s['r5_lv_yuv422']
    out = os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'logs', 'lv_ml')
    os.makedirs(out, exist_ok=True)

    from mlptp import PTP
    p = PTP()
    p.open()
    for code in (0x9114, 0x9115):            # Canon remote mode: keeps LiveView running
        p.op(code, (1,))
    wait = int(os.environ.get('WAIT', '5'))
    print(f"waiting {wait}s: LiveView should be on the camera screen")
    time.sleep(wait)

    def mem(addr, k):
        rc, _, data = p.op(OC_CHDK, (CHDK_GETMEM, addr, k), timeout=30000)
        if rc != 0x2001 or len(data) != k:
            sys.exit(f"GetMemory {addr:#x}+{k:#x} -> {rc:#x}")
        return data

    def counters():
        names = ('r5_lv_copies', 'r5_lv_errors', 'r5_lv_last_us', 'r5_lv_last_ibus',
                 'r5_lv_dma_copies', 'r5_lv_dma_errors', 'r5_lv_dma_off', 'r5_lv_dma_us')
        return {k: struct.unpack('<I', mem(s[k], 4))[0] for k in names if k in s}

    print("before:", counters())
    for i in range(n):
        if 'r5_lv_buf_ptr' in s:            # v39+: no copy from Canon's PTP task (crashed with EDMAC on)
            time.sleep(0.2)
            rc, buf = 0x2001, struct.unpack('<I', mem(s['r5_lv_buf_ptr'], 4))[0]
        else:
            rc, par, _ = p.op_data(OC_CHDK, (CHDK_CALL,), struct.pack('<I', fn))
            buf = par[0] if par else 0
        c = counters()
        print(f"grab {i}: r5_lv_yuv422() -> {buf:08x}  copies {c['r5_lv_copies']} errors {c['r5_lv_errors']} "
              f"last copy {c['r5_lv_last_us'] / 1000:.1f} ms from 3:{c['r5_lv_last_ibus']:08x}")
        if 'r5_lv_dma_copies' in c:
            print(f"         EDMAC: {c['r5_lv_dma_copies']} copies, {c['r5_lv_dma_errors']} errors, "
                  f"{'OFF (window path)' if c['r5_lv_dma_off'] else 'on'}, last EDMAC part {c['r5_lv_dma_us'] / 1000:.1f} ms")
        if rc != 0x2001 or not buf:
            print("  no buffer (LiveView off, or copy refused: see errors)")
            continue
        raw = mem(buf, W * H * 2)
        base = os.path.join(out, f'ml_{i:02d}')
        open(base + '.raw', 'wb').write(raw)
        rgb, ymin, ymax, ymean = uyvy_to_rgb(raw)
        write_png(base + '.png', W, H, rgb)
        print(f"  saved {base}.png  luma min {ymin} max {ymax} mean {ymean} (8-bit)")
        time.sleep(0.2)


if __name__ == '__main__':
    main()
