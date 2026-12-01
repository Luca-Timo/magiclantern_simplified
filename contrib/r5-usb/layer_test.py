#!/usr/bin/env python3
"""Step-by-step test of ML's own display layer (v15, platform/R5.210/r5_layer.c).

  python3 tools/layer_test.py probe          read only: XCM slots, MemiArbiter channels
  python3 tools/layer_test.py lower          read only: is the lower half (rows 540..1079) of
                                             Canon's slot 0 buffer unused (all zero)?
  python3 tools/layer_test.py alloc2         v16: layer in the lower half of Canon's slot 0
                                             buffer (DRAM Ch2) + test pattern, in one step
  python3 tools/layer_test.py alloc          allocate layer + test pattern (not shown yet)
  python3 tools/layer_test.py ch2            point the allocated layer at that lower half
                                             (DRAM Ch2, where Canon's own layers are)
  python3 tools/layer_test.py attach [2|3]   put it into XCM slot 2 (default): red box +
                                             white frame should appear on the screen
  python3 tools/layer_test.py use            ML draws into its own layer
  python3 tools/layer_test.py unuse          ML draws into Canon's layer again
  python3 tools/layer_test.py detach [2|3]   switch the slot off again
  python3 tools/layer_test.py state
  python3 tools/layer_test.py xoc            read only: Canon's XOC output handles and which
                                             layers each one shows (bitmask, bit n = slot n)
  python3 tools/layer_test.py enable [2|3]   switch slot 2 on in every existing XOC handle
  python3 tools/layer_test.py pixels         read only: is our red test bar still in the layer
                                             memory? (Canon may overwrite the Ch2 lower half)
  python3 tools/layer_test.py canon off|on   hide / show Canon's GUI layers (XCM slots 0, 1)
                                             with Canon's XOC layer switch (live test)
  python3 tools/layer_test.py ctx            read only: is our layer (by bus address) in the
                                             Ximr render context right now? Run once in the
                                             ML menu and once in LiveView, compare

Nothing is kept across a reboot: if the camera shows Err 70 or hangs, pull the
battery and it boots normally. Run one step at a time and look at the screen.
SYM: env SYM=... (default dist/R5_210_dx_v39/magiclantern.sym)
"""
import os, struct, sys, time
HERE = os.path.dirname(__file__)
sys.path.insert(0, HERE)
from mlptp import PTP, OC_CHDK, CHDK_GETMEM
from lv_ml import syms

CHDK_CALL = 3
STORE_GADGET = 0xe0004b7c | 1          # ROM: str r1,[r0]; bx lr
XCM_PTR, SLOT_BASE = 0x1508f0, 0x1700
MEMIARB_TABLE_P, MEMIARB_STRIDE = 0xe08e085c, 0x16f
STATE = ['state', 'MARV', 'bitmap', 'ibus ch', 'ibus lo', 'slot', 'SetSourceSurface ret',
         'XimrExe ret', 'canon area x|y', 'canon area w|h', 'canon +12', 'canon MARV']


def main():
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    s = syms(os.environ.get('SYM', os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'dist', 'R5_210_dx_v39', 'magiclantern.sym')))
    p = PTP()
    p.open()
    for code in (0x9114, 0x9115):
        p.op(code, (1,))
    time.sleep(int(os.environ.get('WAIT', '2')))

    def mem(addr, n):
        rc, _, d = p.op(OC_CHDK, (CHDK_GETMEM, addr, n))
        if rc != 0x2001 or len(d) != n:
            sys.exit(f"GetMemory {addr:#x} -> {rc:#x}")
        return d

    w32 = lambda addr: struct.unpack('<I', mem(addr, 4))[0]

    def call(name, *args):
        rc, par, _ = p.op_data(OC_CHDK, (CHDK_CALL,), struct.pack(f'<{1 + len(args)}I', s[name], *args), timeout=10000)
        r = par[0] if rc == 0x2001 and par else None
        print(f"{name}({', '.join(map(str, args))}) -> {r if r is None else hex(r)}")
        return r

    def slots():
        xcm = w32(XCM_PTR)
        for n in range(4):
            rec = mem(xcm + SLOT_BASE + 0x24 * n, 0x24)
            marv, x, y, w, h = struct.unpack_from('<IHHHH', rec)
            line = f"  slot {n}: MARV {marv:08x} area {x},{y} {w}x{h}  rest {rec[12:].hex()}"
            if marv:
                m = mem(marv, 0x30)
                sig, bmp, _, _, ib_lo, ib_hi, flags, mw, mh = struct.unpack_from('<IIIIIIIII', m)
                line += f"\n          bitmap {bmp:08x} ibus {ib_hi}:{ib_lo:08x} flags {flags:08x} {mw}x{mh}"
            print(line)

    def state():
        v = struct.unpack('<12I', mem(s['r5_layer_state'], 48))
        for k, x in zip(STATE, v):
            print(f"  {k:22s} {x:#x}")

    def poke(addr, val):
        rc, _, _ = p.op_data(OC_CHDK, (CHDK_CALL,), struct.pack('<III', STORE_GADGET, addr, val))
        if rc != 0x2001:
            sys.exit(f"store {addr:#x} failed: {rc:#x}")

    def canon_lower():
        xcm = w32(XCM_PTR)
        marv = w32(xcm + SLOT_BASE)
        m = mem(marv, 0x30)
        bmp, w, h = struct.unpack_from('<I', m, 4)[0], *struct.unpack_from('<II', m, 0x1c)
        ib_hi = struct.unpack_from('<I', m, 0x14)[0]
        if w != 2048 or h != 1080 or ib_hi != 2:
            sys.exit(f"Canon slot 0 is not 2048x1080 on Ch2 ({w}x{h}, ch {ib_hi}): stop")
        return bmp + 2048 * 540 * 4, struct.unpack_from('<I', m, 0x10)[0] + 2048 * 540 * 4

    XOC_HANDLES = 0x1508fc               # [disp 0..2][xoc 0..3] handle pointers (VMIX)

    def xoc():
        h = struct.unpack('<12I', mem(XOC_HANDLES, 48))
        for d in range(3):
            for x in range(4):
                v = h[d * 4 + x]
                if v:
                    mask = w32(v + 4)
                    flag = mem(v + 0x18, 1)[0]
                    print(f"  disp {d} xoc {x}: handle {v:08x} layer mask {mask:#06x} "
                          f"(slots {[n for n in range(8) if mask >> n & 1]}) flags18 {flag:#04x}")
        return h

    cmd = a[0]
    slot = int(a[1]) if len(a) > 1 and a[1].isdigit() else 2
    if cmd == 'probe':
        print("XCM source slots:")
        slots()
        tab = w32(MEMIARB_TABLE_P)
        t = mem(tab, 3 * MEMIARB_STRIDE)
        ch = [t[i * MEMIARB_STRIDE:(i + 1) * MEMIARB_STRIDE] for i in range(3)]
        on = lambda c: {pid for pid in range(MEMIARB_STRIDE) if ch[c][pid] == 1}
        print(f"MemiArbiter table {tab:#x}: pids allowed on Ch1 {len(on(0))}, Ch2 {len(on(1))}, Ch3 {len(on(2))}")
        print("  Ch2 but not Ch1: " + ' '.join(f'{x:#x}' for x in sorted(on(1) - on(0))))
        print("  Ch1 but not Ch2: " + ' '.join(f'{x:#x}' for x in sorted(on(0) - on(1))))
    elif cmd == 'lower':
        cpu, bus = canon_lower()
        print(f"lower half of Canon slot 0: cpu {cpu:#x}, ibus 2:{bus:08x}")
        nz = 0
        for row in range(0, 540, 6):
            d = mem(cpu + row * 2048 * 4, 2048 * 4)
            k = sum(1 for i in range(0, len(d), 4) if d[i:i + 4] != b'\0\0\0\0')
            nz += k
            if k:
                print(f"  row {540 + row}: {k} non-zero pixels")
        print(f"non-zero pixels in sampled rows: {nz}" + ("  -> unused, OK for our layer" if nz == 0 else ""))
    elif cmd == 'ch2':
        st = struct.unpack('<12I', mem(s['r5_layer_state'], 48))
        if st[0] != 1:
            sys.exit("run 'alloc' first (and not attached yet)")
        marv = st[1]
        cpu, bus = canon_lower()
        poke(marv + 4, cpu)            # bitmap_data
        poke(marv + 0x10, bus)         # ibus lo
        poke(marv + 0x14, 2)           # ibus hi: DRAM Ch2
        poke(s['r5_layer_state'] + 8, cpu)
        poke(s['r5_layer_state'] + 12, 2)
        poke(s['r5_layer_state'] + 16, bus)
        # visible test mark: a 160x12 half-transparent red bar at ML screen
        # 40,40 (layer 192,70), written through the uncached alias (0x6.......)
        unc = cpu + 0x40000000
        print("drawing test bar (about 2000 writes)...")
        for y in range(70, 82):
            for x in range(192, 352):
                poke(unc + (y * 2048 + x) * 4, 0x80ff0000)
        m = mem(marv, 0x30)
        print(f"our MARV {marv:#x}: bitmap {struct.unpack_from('<I', m, 4)[0]:#x} ibus "
              f"{struct.unpack_from('<I', m, 0x14)[0]}:{struct.unpack_from('<I', m, 0x10)[0]:08x}")
    elif cmd == 'alloc2':
        call('r5_layer_alloc_ch2')
        state()
    elif cmd == 'alloc':
        call('r5_layer_alloc')
        state()
    elif cmd == 'attach':
        call('r5_layer_attach', slot)
        state()
        slots()
        print("-> look at the screen: red box top left + white frame round ML's 720x480 area?")
    elif cmd == 'use':
        call('r5_layer_use', 1)
        state()
    elif cmd == 'unuse':
        call('r5_layer_use', 0)
        state()
    elif cmd == 'detach':
        call('r5_layer_detach', slot)
        state()
        slots()
    elif cmd == 'xoc':
        xoc()
    elif cmd == 'enable':
        h = xoc()
        for d in range(3):
            for x in range(4):
                if h[d * 4 + x]:
                    call('XOC_SetLayerEnable', d, x, slot, 1)
        print("after:")
        xoc()
        print("-> red bar visible in LiveView now? (Canon redraws on the next GUI change)")
    elif cmd == 'pixels':
        st = struct.unpack('<12I', mem(s['r5_layer_state'], 48))
        bm = st[2]
        red = 0
        for y in range(70, 82):
            row = mem(bm + (y * 2048 + 192) * 4, 160 * 4)
            red += sum(1 for i in range(0, len(row), 4) if struct.unpack_from('<I', row, i)[0] == 0x80ff0000)
        print(f"layer bitmap {bm:#x}: {red} of {12 * 160} test-bar pixels still red"
              + ("  -> overwritten by someone else!" if red < 12 * 160 else "  -> intact"))
    elif cmd == 'canon':
        on = 1 if (len(a) > 1 and a[1] == 'on') else 0
        xoc()
        for slot in (0, 1):
            call('XOC_SetLayerEnable', 0, 0, slot, on)
        print("after:")
        xoc()
        print("-> Canon's GUI " + ("visible again" if on else "hidden?") + " (Canon may switch it back: watch it)")
    elif cmd == 'ctx':
        xcm = w32(XCM_PTR)
        n_ctx = w32(xcm + 0xc)
        if 'r5_layer_state' in s:
            st = struct.unpack('<12I', mem(s['r5_layer_state'], 48))
        else:                            # v18+: automatic layer (compositor.c pNewLayer)
            ours = w32(s['pNewLayer'])
            st = [0, ours, 0, 0, w32(ours + 0x10) if ours else 0] + [0] * 7
            print(f"pNewLayer {ours:#x}, in use: {w32(s['rgb_vram_info']) == ours if 'rgb_vram_info' in s else '?'}")
        canon = mem(w32(xcm + SLOT_BASE), 0x30)
        canon_lo = struct.unpack_from('<I', canon, 0x10)[0]
        print(f"XCM {xcm:#x}, {n_ctx} context(s); ours ibus lo {st[4]:#x}, Canon slot0 {canon_lo:#x}")
        for c in range(max(1, min(n_ctx, 3))):
            d = mem(xcm + 0x10 + c * 0x7a0, 0x7a0)
            words = struct.unpack('<488I', d)
            ours = [hex(i * 4) for i, v in enumerate(words) if v == st[4]]
            cans = [hex(i * 4) for i, v in enumerate(words) if v == canon_lo]
            print(f"  context {c}: ours at {ours or 'NOT PRESENT'}, Canon slot0 at {cans or 'not present'}")
        xoc()
    elif cmd == 'state':
        state()
        slots()
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
