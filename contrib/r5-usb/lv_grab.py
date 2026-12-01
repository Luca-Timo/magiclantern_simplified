#!/usr/bin/env python3
"""Grab the displayed LiveView image from a running R5 over USB (ML CHDK PTP).

  python3 tools/lv_grab.py [OUTDIR]     (default logs/lv_usb)

First switches the camera to Canon's remote mode (0x9114 SetRemoteMode 1,
0x9115 SetEventMode 1, as EOS Utility / gphoto2 do), so it leaves the
"connected to PC" screen and LiveView keeps running; waits WAIT seconds
(env, default 8) so you can check LiveView is on.

Reads XCM ctx (*0x1508f0), the MARV embedded at ctx+0x6d0 (display input
surface), prints its header twice (to see buffer flipping), dumps the bitmap
(width*height*3 bytes: 12-bit YUV422, see README) and writes the RAW.
"""
import os, struct, sys, time
sys.path.insert(0, os.path.dirname(__file__))
from mlptp import PTP, OC_CHDK, CHDK_GETMEM, hexdump

XCM_PTR = 0x1508f0
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'logs', 'lv_usb')


def main():
    os.makedirs(OUT, exist_ok=True)
    p = PTP()
    p.open()
    for code, name in ((0x9114, 'SetRemoteMode'), (0x9115, 'SetEventMode')):
        rc, _, _ = p.op(code, (1,))
        print(f"{name}(1) -> {rc:#x}")
    wait = int(os.environ.get('WAIT', '8'))
    print(f"waiting {wait}s: make sure LiveView is on the camera screen")
    time.sleep(wait)

    def mem(addr, n):
        rc, _, data = p.op(OC_CHDK, (CHDK_GETMEM, addr, n), timeout=30000)
        if rc != 0x2001:
            sys.exit(f"GetMemory {addr:#x}+{n:#x} -> {rc:#x}")
        return data

    w32 = lambda a: struct.unpack('<I', mem(a, 4))[0]
    xcm = w32(XCM_PTR)
    print(f"XCM ctx {xcm:08x}")
    if not xcm:
        sys.exit("XCM ctx is NULL")
    seen = {}
    for i in range(10):
        hdr = mem(xcm + 0x6d0, 0x40)
        sig, bmp = struct.unpack_from('<II', hdr)
        flags, w, h = struct.unpack_from('<III', hdr, 0x18)
        if i == 0:
            hexdump(xcm + 0x6d0, hdr)
        if sig == 0x5652414d and bmp and 0 < w <= 4096 and 0 < h <= 4096:
            seen.setdefault(bmp, (flags, w, h))
        time.sleep(0.05)
    for bmp, (flags, w, h) in seen.items():
        print(f"buffer {bmp:08x} flags {flags:08x} {w}x{h}")
    if not seen:
        sys.exit("no usable MARV at +0x6d0 (is LiveView running?)")

    for bmp, (flags, w, h) in seen.items():
        n = w * h * 3                     # 24 bpp: header +0x24 = bitmap + w*h*3 + 0x28
        raw = mem(bmp, n)
        rp = os.path.join(OUT, f'lv_{w}x{h}_{bmp:08x}.raw')
        open(rp, 'wb').write(raw)
        print(f"saved {rp}")


if __name__ == '__main__':
    main()
