#!/usr/bin/env python3
"""Grab the real LiveView image (DRAM channel 3) from a running R5 over USB.

  python3 tools/lv_ch3.py [N] [OUTDIR]      N frames (default 1), default logs/lv_ch3
  python3 tools/lv_ch3.py --decode FILE.raw [W H]   decode a saved frame to PNG only

Works with the v10 build already on the card (ML CHDK PTP), no new build:

  * the LV image address is Canon's CurrentImgAddr struct *(0x10644):
    +0x130 = 64-bit IBus address (DRAM ch in the high word), +0x1d0.. = lo, ch, ?, w, h
  * DRAM ch3 has no fixed CPU window, so MEMIF dynamic window 14 (parked by
    Canon at target e0000001, CPU 0xC6000000..0xC7F0FFFF; WIN=15 for window 15) is pointed at it,
    read with GetMemory (ML copies with aligned 32-bit loads), then restored.
    Same method as the v9 on-camera probe (r5_probe.c), which worked.
  * the window register is written through CHDK CallFunction on a 2-instruction
    ROM sequence "str r1,[r0]; bx lr" (0xe0004b7c): v10 has no register write.

Image format (from the v9 copy): 10-bit 4:2:2, packed little-endian, 5 bytes
per 2 pixels as U Y0 V Y1 (10 bits each, LSB first); chroma 512 = neutral.
"""
import os, struct, sys, time, zlib

# dynamic window used here: 14 (ML v11 itself uses 15 for its overlays, so both
# can run at once). Override with WIN=12..15.
WIN = int(os.environ.get('WIN', '14'))
MEMIF_WIN15_TARGET = 0xd21440b0 + 8 * (WIN - 12)       # R5 MEMIF 0xd2144000 + 0xb0
MEMIF_WIN15_RANGE = MEMIF_WIN15_TARGET + 4
WIN15_PARKED = ((0xc + WIN - 12) << 28) | 1             # Canon parks 12..15 at c/d/e/f0000001
STORE_GADGET = 0xe0004b7c | 1        # thumb: str r1,[r0]; bx lr
DISP_IMG_PTR = 0x10644
OC_CHDK, CHDK_GETMEM, CHDK_CALL = 0x9999, 1, 3


def decode(raw, w, h):
    """10-bit packed UYVY -> RGB bytes (BT.601, full range)."""
    import numpy as np
    n = w * h // 2 * 5
    b = np.frombuffer(raw[:n], np.uint8).reshape(-1, 5).astype(np.uint64)
    v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16) | (b[:, 3] << 24) | (b[:, 4] << 32)
    f = [((v >> (10 * k)) & 0x3ff).astype(np.float32) for k in range(4)]
    u, y0, vv, y1 = f
    y = np.stack([y0, y1], 1).reshape(h, w)
    u = np.repeat(u, 2).reshape(h, w) - 512
    vv = np.repeat(vv, 2).reshape(h, w) - 512
    r = y + 1.402 * vv
    g = y - 0.344 * u - 0.714 * vv
    bl = y + 1.772 * u
    rgb = np.clip(np.stack([r, g, bl], 2) / 4, 0, 255).astype(np.uint8)
    stats = dict(ymin=int(y.min()), ymax=int(y.max()), ymean=round(float(y.mean()), 1))
    return rgb.tobytes(), stats


def write_png(path, w, h, rgb):
    rows = b''.join(b'\0' + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                           + chunk(b'IDAT', zlib.compress(rows, 6)) + chunk(b'IEND', b''))


def save(raw, w, h, base):
    open(base + '.raw', 'wb').write(raw)
    rgb, st = decode(raw, w, h)
    write_png(base + '.png', w, h, rgb)
    print(f"saved {base}.raw/.png  luma min {st['ymin']} max {st['ymax']} mean {st['ymean']} (10-bit)")


def main():
    a = sys.argv[1:]
    if a and a[0] == '--decode':
        w, h = (int(a[2]), int(a[3])) if len(a) > 3 else (1024, 682)
        save(open(a[1], 'rb').read(), w, h, os.path.splitext(a[1])[0])
        return
    frames = int(a[0]) if a else 1
    out = a[1] if len(a) > 1 else os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'logs', 'lv_ch3')
    os.makedirs(out, exist_ok=True)

    sys.path.insert(0, os.path.dirname(__file__))
    from mlptp import PTP
    p = PTP()
    p.open()
    for code in (0x9114, 0x9115):            # Canon remote mode: keeps LiveView running
        p.op(code, (1,))
    wait = int(os.environ.get('WAIT', '5'))
    print(f"waiting {wait}s: LiveView should be on the camera screen")
    time.sleep(wait)

    def mem(addr, n):
        rc, _, data = p.op(OC_CHDK, (CHDK_GETMEM, addr, n), timeout=30000)
        if rc != 0x2001 or len(data) != n:
            raise RuntimeError(f"GetMemory {addr:#x}+{n:#x} -> {rc:#x}")
        return data

    def w32(addr):
        return struct.unpack('<I', mem(addr, 4))[0]

    def poke(addr, val):
        # CallFunction takes its arguments as a data phase: [func, arg0, arg1]
        rc, par, _ = p.op_data(OC_CHDK, (CHDK_CALL,), struct.pack('<III', STORE_GADGET, addr, val))
        if rc != 0x2001:
            raise RuntimeError(f"CallFunction -> {rc:#x}")

    target, rng = w32(MEMIF_WIN15_TARGET), w32(MEMIF_WIN15_RANGE)
    base = rng & 0xFFFF0000
    size = ((rng & 0xFFFF) << 16) + 0x10000 - base
    print(f"window {WIN}: target {target:08x} range {rng:08x} -> cpu {base:08x} size {size:#x}")
    if target != WIN15_PARKED or base != 0xC2000000 + 0x2000000 * (WIN - 12):
        sys.exit(f"window {WIN} is not parked as expected: not touching it")

    try:
        for i in range(frames):
            d = w32(DISP_IMG_PTR)
            lo, hi = struct.unpack('<II', mem(d + 0x130, 8))
            info = struct.unpack('<5I', mem(d + 0x1d0, 20))
            ch, w, h = hi, info[3], info[4]
            if ch != 3 or not (0 < w <= 4096 and 0 < h <= 4096):
                print(f"frame {i}: unexpected image {hi:x}:{lo:08x} {w}x{h}, info {[hex(x) for x in info]}")
                break
            n = (w * h // 2 * 5 + 3) & ~3
            off = lo & 0xFFFFF
            if off + n > size:
                sys.exit(f"image does not fit the window ({off:#x}+{n:#x} > {size:#x})")
            poke(MEMIF_WIN15_TARGET, (lo & ~0xFFFFF) | ch)
            try:
                raw = mem(base + off, n)
            finally:
                poke(MEMIF_WIN15_TARGET, target)
            print(f"frame {i}: {ch}:{lo:08x} {w}x{h}, {n} bytes")
            save(raw, w, h, os.path.join(out, f'lv_{i:02d}_{lo:08x}'))
    finally:
        if w32(MEMIF_WIN15_TARGET) != target:
            poke(MEMIF_WIN15_TARGET, target)
        print(f"window {WIN} restored: {w32(MEMIF_WIN15_TARGET):08x}")


if __name__ == '__main__':
    main()
