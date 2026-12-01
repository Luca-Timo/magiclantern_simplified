#!/usr/bin/env python3
"""Which EDMAC channels of block 0xd242 does Canon use in LiveView? (R5 2.1.0, read-only)

  python3 tools/edmac_survey.py [SAMPLES]      (default 20, 100 ms apart)

Block 0xd242 holds write channels 1..18 and read channels 58..70 (ROM channel
table 0xe1ac0d6c); ML's EDMAC LV copy uses read 58 and a write channel from this
block (v22: wr 1 -> Canon's LiveView crashed). The block is powered in LiveView
(Canon's RAW LV channel 3 lives here), so its registers can be read.

For each channel prints: how many register words changed between samples, the
IBus address it points at (+0xa0 region 0x11/0x22/0x33.. = DRAM channel, +0xa4
address) and the first words. A channel whose registers change, or that points
at Canon's LV frames (3:00ed5400 / 3:009e3800 / 3:004f1c00), is in use.
Run in LiveView, ML's "LV copy via EDMAC" OFF, false colour on or off.
"""
import os, struct, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from mlptp import PTP, OC_CHDK, CHDK_GETMEM

TABLE, COUNT = 0xe1ac0d6c, 0x76
CHANNELS = list(range(1, 19)) + list(range(58, 71))
NREG = 0xb0


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 20
    p = PTP()
    p.open()
    for code in (0x9114, 0x9115):
        p.op(code, (1,))

    def mem(a, size):
        rc, _, d = p.op(OC_CHDK, (CHDK_GETMEM, a, size))
        if rc != 0x2001 or len(d) != size:
            raise RuntimeError(f"GetMemory {a:#x} -> {rc:#x}")
        return d

    tab = mem(TABLE, COUNT * 0x14)
    info = {}
    for ch in CHANNELS:
        base, _, slot, pid, flags = struct.unpack_from('<5I', tab, ch * 0x14)
        modes = ''.join(str(m) for m in range(4) if m == 0 or (flags >> (11 - m)) & 1)
        info[ch] = (base, pid, modes)
    samples = {ch: [] for ch in CHANNELS}
    for i in range(n):
        for ch in CHANNELS:
            samples[ch].append(struct.unpack(f'<{NREG // 4}I', mem(info[ch][0], NREG)))
        time.sleep(0.1)

    print(f"{n} samples, 100 ms apart. ch: rd/wr, base, pid, modes | changed words | IBus +0xa0/+0xa4 | first words")
    for ch in CHANNELS:
        base, pid, modes = info[ch]
        s = samples[ch]
        changed = [k * 4 for k in range(NREG // 4) if len({x[k] for x in s}) > 1]
        last = s[-1]
        region, addr = last[0xa0 // 4] & 0xff, last[0xa4 // 4]
        ibus = f"{region & 0xf}:{addr:08x}" if region and (region >> 4) == (region & 0xf) else f"region {region:#x} addr {addr:08x}"
        addrs = sorted({f"{x[0xa0 // 4] & 0xf}:{x[0xa4 // 4]:08x}" for x in s})
        kind = 'wr' if ch < 58 else 'rd'
        busy = 'IN USE' if changed else ('set' if any(last) else 'idle')
        print(f"{kind} {ch:2d} {base:08x} pid {pid:3x} modes {modes:4s} | {busy:6s} changed {[hex(c) for c in changed][:8]} "
              f"| {ibus} {addrs if len(addrs) > 1 else ''} | {' '.join(f'{w:08x}' for w in last[:6])}")


if __name__ == '__main__':
    main()
