#!/usr/bin/env python3
"""Watch Canon's MPU messages live over USB (R5 2.1.0, any ML build with USB debugging).

  python3 tools/mpu_watch.py [SECONDS]     (default: until Ctrl+C)

Polls InterCom::Siodriver's rings (see platform/R5.210/r5_mpulog.c): send ring
pointer array 0x12c590 (50, tail 0x10590), receive 0x12c450 (80, tail 0x10588).
Prints the ring history first, then every new message:
  <time> S|R<slot> <bytes>     bytes: padded size, length, class, id, data
Class 3 = switches: 06 05 03 <sw id> <value> 00 (e.g. sw 0x0e = MENU, 0x10 = INFO,
0x38 = multi-controller, 0x19 = main dial). Also written to $R5_WORK/logs/mpu_watch.log.
USB polling is ~ every 10..20 ms: bursts larger than the rings can be missed
(use the in-camera Debug > MPU message log for boot traffic).
"""
import os, struct, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from mlptp import PTP, OC_CHDK, CHDK_GETMEM

WORK = os.environ.get('R5_WORK', os.path.join(HERE, '..'))
RINGS = {'S': (0x12c590, 50, 0x10590), 'R': (0x12c450, 80, 0x10588)}


def main():
    secs = float(sys.argv[1]) if len(sys.argv) > 1 else 1e9
    os.makedirs(os.path.join(WORK, 'logs'), exist_ok=True)
    log = open(os.path.join(WORK, 'logs', 'mpu_watch.log'), 'a')
    p = PTP()
    p.open()
    for code in (0x9114, 0x9115):
        p.op(code, (1,))

    def mem(a, n):
        rc, _, d = p.op(OC_CHDK, (CHDK_GETMEM, a, n))
        if rc != 0x2001 or len(d) != n:
            raise RuntimeError(f"GetMemory {a:#x} -> {rc:#x}")
        return d

    w32 = lambda a: struct.unpack('<I', mem(a, 4))[0]
    ptrs = {k: struct.unpack(f'<{n}I', mem(arr, 4 * n)) for k, (arr, n, _) in RINGS.items()}

    def msg(k, slot):
        b = mem(ptrs[k][slot], 0x104)
        m = b[4:]
        n = m[0] if 2 <= m[0] <= 0xfc else m[1] + 2
        return ' '.join(f'{x:02x}' for x in m[:min(n, 0xfc)])

    t0 = time.time()

    def out(line):
        print(line, flush=True)
        log.write(line + '\n')

    tails = {k: w32(t) for k, (_, _, t) in RINGS.items()}
    out(f"# {time.strftime('%Y-%m-%d %H:%M:%S')} history (oldest first)")
    for k, (_, n, _) in RINGS.items():
        for i in range(1, n + 1):
            slot = (tails[k] + i) % n
            out(f"   hist {k}{slot:02d} {msg(k, slot)}")
    out("# live")
    try:
        while time.time() - t0 < secs:
            for k, (_, n, t) in RINGS.items():
                new = w32(t)
                while tails[k] != new:
                    out(f"{time.time() - t0:8.3f} {k}{tails[k]:02d} {msg(k, tails[k])}")
                    tails[k] = (tails[k] + 1) % n
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
