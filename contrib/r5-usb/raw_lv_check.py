#!/usr/bin/env python3
"""RAW LiveView check for the R5 2.1.0 port (helpers in platform/R5.210/r5_rawlv.c).

  python3 tools/raw_lv_check.py [SYM]     (default $R5_WORK/dist/R5_210_dx_v39/magiclantern.sym)

With LiveView running (lens on, something with detail in the frame):
 1. reads Canon's Mem1Path state (0x18358) and the raw EDMAC channel 3 registers
 2. switches RAW LV on: r5_raw_save(1) (ML's call()); if the save flag does not
    change, tries r5_raw_save_ptr(1) (pointer argument)
 3. waits for raw frames, prints geometry, bit depth, the buffer's IBus address
 4. reads 100 lines from the middle of the frame through memory window 14 and
    decodes them as 14-bit LSB-first (R8 style) and MSB-first; the smoother
    decode is the right one. Saves .bin + PNGs to $R5_WORK/logs/raw_lv/
 5. switches RAW LV off again
Nothing is changed permanently; a reboot clears everything.
"""
import os, struct, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from mlptp import PTP, OC_CHDK, CHDK_GETMEM
from lv_ml import syms
from lv_ch3 import write_png

WORK = os.environ.get('R5_WORK', os.path.join(HERE, '..'))
CHDK_CALL = 3
STATE, EDMAC3 = 0x18358, 0xD2422200
INFO = ['width', 'height', 'bpp', 'pitch', 'addr hi (DRAM ch)', 'addr lo', 'bytes copied', 'error', 'save_raw', 'raw type']


def unpack(raw, w, bpp, lsb_first):
    """bit-stream decode of one or more lines (pitch = w*bpp/8)"""
    import numpy as np
    b = np.frombuffer(raw, np.uint8)
    bits = np.unpackbits(b, bitorder='little' if lsb_first else 'big')
    n = len(bits) // bpp
    bits = bits[:n * bpp].reshape(n, bpp)
    weights = (1 << np.arange(bpp)) if lsb_first else (1 << np.arange(bpp)[::-1])
    return (bits * weights).sum(1)


def main():
    import numpy as np
    s = syms(sys.argv[1] if len(sys.argv) > 1 else os.path.join(WORK, 'dist', 'R5_210_dx_v39', 'magiclantern.sym'))
    out = os.path.join(WORK, 'logs', 'raw_lv')
    os.makedirs(out, exist_ok=True)
    p = PTP()
    p.open()
    for code in (0x9114, 0x9115):
        p.op(code, (1,))
    time.sleep(int(os.environ.get('WAIT', '5')))

    def mem(a, n):
        rc, _, d = p.op(OC_CHDK, (CHDK_GETMEM, a, n), timeout=30000)
        if rc != 0x2001 or len(d) != n:
            sys.exit(f"GetMemory {a:#x}+{n:#x} -> {rc:#x}")
        return d

    def call(name, *args):
        rc, par, _ = p.op_data(OC_CHDK, (CHDK_CALL,), struct.pack(f'<{1 + len(args)}I', s[name], *args), timeout=15000)
        r = par[0] if rc == 0x2001 and par else None
        print(f"{name}{args} -> {r if r is None else hex(r)}")
        return r

    def show_state(when):
        st = struct.unpack('<28I', mem(STATE, 0x70))
        print(f"Mem1Path state {when}: type {st[0]}, bpp {st[4]}, cur {st[5]}x{st[6]}, cfg {st[7]}x{st[8]} / {st[9]}x{st[10]}, "
              f"save_raw {st[11]}, +0x34 {st[13]}, set up {st[15]}, addr {st[21]}:{st[20]:08x}")
        regs = struct.unpack('<48I', mem(EDMAC3, 0xc0))
        print("  EDMAC ch3 " + ' '.join(f"{r:08x}" for r in regs[:16]))
        print("            " + ' '.join(f"{r:08x}" for r in regs[16:32]))
        return st

    def info():
        v = struct.unpack('<10I', mem(s['r5_raw_info'], 40))
        return dict(zip(INFO, v))

    show_state("before")
    call('r5_raw_save', 1)
    time.sleep(1.5)
    st = show_state("after r5_raw_save(1)")
    if st[11] == 0:
        print("save flag still 0: trying the pointer convention")
        call('r5_raw_save_ptr', 1)
        time.sleep(1.5)
        st = show_state("after r5_raw_save_ptr(1)")
    try:
        for _ in range(10):
            if st[5] and st[20]:
                break
            time.sleep(0.5)
            st = struct.unpack('<28I', mem(STATE, 0x70))
        if not (st[5] and st[20]):
            print("no raw frame (width / address still 0): RAW LV did not start")
            return
        w, h, bpp = st[5], st[6], st[4]
        print(f"raw frame: {w}x{h} @ {bpp} bpp, pitch {w * bpp // 8}, buffer {st[21]}:{st[20]:08x}")
        # 100 lines from the middle, read through MEMIF dynamic window 14 (not EDMAC:
        # the EDMAC LV copy crashed Canon's LiveView on the camera, v22)
        pitch_b = w * bpp // 8
        ch, lo = st[21], st[20]
        WIN_T, WIN_R = 0xd21440c0, 0xd21440c4          # window 14
        target, rng = struct.unpack('<II', mem(WIN_T, 8))
        base = rng & 0xFFFF0000
        size = ((rng & 0xFFFF) << 16) + 0x10000 - base
        if target != 0xe0000001 or ch < 1 or ch > 5:
            print(f"window 14 not parked ({target:#x}) or bad DRAM ch {ch}: no grab")
            return
        start = lo + (h // 2 - 50) * pitch_b
        n = (100 * pitch_b) & ~3
        seg = start & ~0xFFFFF
        if (start - seg) + n > size:
            n = (size - (start - seg)) & ~3
        rc, _, _ = p.op_data(OC_CHDK, (CHDK_CALL,), struct.pack('<III', 0xe0004b7c | 1, WIN_T, seg | ch))
        try:
            raw = b''.join(mem(base + (start - seg) + k, min(0x100000, n - k)) for k in range(0, n, 0x100000))
        finally:
            p.op_data(OC_CHDK, (CHDK_CALL,), struct.pack('<III', 0xe0004b7c | 1, WIN_T, target))
        print(f"  read {len(raw)} bytes from {ch}:{start:08x} through window 14 (restored)")
        open(os.path.join(out, f'raw_{w}x{h}_{bpp}bpp_mid100.bin'), 'wb').write(raw)
        pitch = w * bpp // 8
        lines = len(raw) // pitch
        best = None
        for lsb in (True, False):
            px = unpack(raw[:lines * pitch], w, bpp, lsb).reshape(lines, w).astype(np.int64)
            rough = np.abs(px[:, 2:] - px[:, :-2]).mean()        # same Bayer colour 2 px apart
            name = 'lsb' if lsb else 'msb'
            print(f"  {name}-first: min {px.min()} max {px.max()} mean {px.mean():.0f}, roughness {rough:.1f}")
            lo, hi = np.percentile(px, 1), np.percentile(px, 99.5)
            img = np.clip((px - lo) / max(1, hi - lo) * 255, 0, 255).astype(np.uint8)
            write_png(os.path.join(out, f'raw_mid100_{name}.png'), w, lines, np.repeat(img[..., None], 3, 2).tobytes())
            if best is None or rough < best[0]:
                best = (rough, name, px)
        px = best[2]
        print(f"likely packing: {best[1]}-first; darkest columns (black level hint): "
              f"{np.sort(px.mean(0))[:8].round(0)}")
        print(f"saved to {out}")
    finally:
        call('r5_raw_save', 0)
        show_state("after off")


if __name__ == '__main__':
    main()
