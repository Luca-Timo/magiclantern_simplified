#!/usr/bin/env python3
"""Screenshot of the R5's screen over USB (approximation of what the LCD shows).

  python3 tools/screen_grab.py [NAME]     -> $R5_WORK/logs/screens/<time>_<NAME>.png (+ layers)

Reads what the display composites and stacks it like the hardware does:
  1. LiveView picture: ML's 8-bit copy (r5_lv_buf_ptr, v39+) (1024x682 -> 720x480)
  2. Canon's GUI layers, XCM slots 0 and 1 (2048x1080 ARGB, area 152,30 720x480),
     only those enabled in the XOC layer mask at that moment
  3. ML's own layer (pNewLayer, v18+): its 720x480 area (BMP origin -BMP_W_MINUS, 30)
Also saves each layer as its own PNG. Not captured: anything the display engine
adds itself (e.g. the AF point frame, if it is drawn outside these layers).
"""
import os, struct, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from mlptp import PTP, OC_CHDK, CHDK_GETMEM
from lv_ml import syms, uyvy_to_rgb
from lv_ch3 import write_png

WORK = os.environ.get('R5_WORK', os.path.join(HERE, '..'))
CHDK_CALL = 3
XCM_PTR, SLOT_BASE, XOC_HANDLE_00 = 0x1508f0, 0x1700, 0x1508fc
W, H = 720, 480


def main():
    import numpy as np
    name = sys.argv[1] if len(sys.argv) > 1 else 'screen'
    s = syms(os.environ.get('SYM', os.path.join(WORK, 'dist', 'R5_210_dx_v39', 'magiclantern.sym')))
    out = os.path.join(WORK, 'logs', 'screens')
    os.makedirs(out, exist_ok=True)
    base = os.path.join(out, time.strftime('%H%M%S_') + name)
    p = PTP()
    p.open()
    for code in (0x9114, 0x9115):
        p.op(code, (1,))
    time.sleep(float(os.environ.get('WAIT', '1')))

    def mem(a, n):
        rc, _, d = p.op(OC_CHDK, (CHDK_GETMEM, a, n), timeout=30000)
        if rc != 0x2001 or len(d) != n:
            sys.exit(f"GetMemory {a:#x}+{n:#x} -> {rc:#x}")
        return d

    w32 = lambda a: struct.unpack('<I', mem(a, 4))[0]

    def argb_area(bitmap, pitch, x0, y0):
        rows = b''.join(mem(bitmap + ((y0 + y) * pitch + x0) * 4, W * 4) for y in range(H))
        a = np.frombuffer(rows, np.uint8).reshape(H, W, 4)   # little endian ARGB = B G R A bytes
        return a[..., [2, 1, 0]].astype(np.float32), a[..., 3].astype(np.float32) / 255

    # 1. LiveView
    comp = np.zeros((H, W, 3), np.float32)
    if 'r5_lv_buf_ptr' in s:
        # v39+: read ML's last frame; calling r5_lv_yuv422() over USB with the
        # EDMAC copy on crashed the camera (EDMAC wait inside Canon's PTP task)
        lv = w32(s['r5_lv_buf_ptr'])
    else:
        rc, par, _ = p.op_data(OC_CHDK, (CHDK_CALL,), struct.pack('<I', s['r5_lv_yuv422']))
        lv = par[0] if rc == 0x2001 and par else 0
    if lv:
        rgb, *_ = uyvy_to_rgb(mem(lv, 1024 * 682 * 2))
        img = np.frombuffer(rgb, np.uint8).reshape(682, 1024, 3)
        ys, xs = np.arange(H) * 682 // H, np.arange(W) * 1024 // W
        comp = img[ys][:, xs].astype(np.float32)
        write_png(base + '_1_lv.png', W, H, comp.astype(np.uint8).tobytes())
    else:
        print("no LiveView copy (not in LiveView?)")

    # 2. Canon's GUI slots 0, 1 (if enabled)
    xcm = w32(XCM_PTR)
    xoc = w32(XOC_HANDLE_00)
    mask = w32(xoc + 4) if xoc else 0xffffffff
    for slot in (0, 1):
        rec = mem(xcm + SLOT_BASE + 0x24 * slot, 12)
        marv, x, y, w, h = struct.unpack_from('<IHHHH', rec)
        if not marv:
            continue
        bm, mw = w32(marv + 4), w32(marv + 0x1c)
        col, alpha = argb_area(bm, mw, x, y)
        write_png(base + f'_2_canon{slot}.png', W, H, (col * alpha[..., None]).astype(np.uint8).tobytes())
        on = mask >> slot & 1
        print(f"Canon slot {slot}: MARV {marv:#x} area {x},{y} {w}x{h} {'ENABLED' if on else 'hidden (mask)'}")
        if on:
            comp = comp * (1 - alpha[..., None]) + col * alpha[..., None]

    # 3. ML's own layer
    ours = w32(s['pNewLayer']) if 'pNewLayer' in s else 0
    in_use = ours and w32(s['rgb_vram_info']) == ours
    if ours:
        bm, pitch = w32(ours + 4), w32(ours + 0x1c)
        col, alpha = argb_area(bm, pitch, 120, 30)
        write_png(base + '_3_ml.png', W, H, (col * alpha[..., None]).astype(np.uint8).tobytes())
        on = mask >> 2 & 1
        print(f"ML layer: MARV {ours:#x} pitch {pitch}, {'in use' if in_use else 'NOT in use'}, slot 2 {'enabled' if on else 'disabled'}")
        if on:
            comp = comp * (1 - alpha[..., None]) + col * alpha[..., None]
    write_png(base + '.png', W, H, np.clip(comp, 0, 255).astype(np.uint8).tobytes())
    print(f"saved {base}.png (+ _1_lv / _2_canon0/1 / _3_ml)")


if __name__ == '__main__':
    main()
