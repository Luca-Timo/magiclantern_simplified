#!/usr/bin/env python3
"""One-shot R5 memory dump over USB, for building a fuller emulator.

  python3 tools/full_dump.py [--states idle,lv,...] [--ch3-mb N] [--upper] [--dry-run]

For each camera state (you put the camera in it, then press Enter) it saves to
roms/R5/fulldump_<date>/<state>/ (private, git-ignored, never push):

  ch1_00010000.bin   DRAM Ch1, CPU 0x00010000..0x1fffffff (cached window 0/1)
  ch2_20000000.bin   DRAM Ch2, CPU 0x20000000..0x3fffffff (cached window 2/3)
  ch3_00000000.bin   DRAM Ch3, bus 0.. (--ch3-mb, default 256) through MEMIF
                     dynamic window 14 (parked by Canon), restored after each step
  upper_*.bin        with --upper: CPU 0x80000000..0xbfffffff (Ch1/Ch2 bus
                     0x20000000..0x3fffffff, uncached-only windows). Off by
                     default: unknown whether the R5 has RAM there.
  mmio.txt           read-only snapshots of register ranges known to be safe
  meta.json          time, ML build, window registers, key RAM pointers

Notes
  * Zico (Canon's GUI renderer) runs from DRAM, so its code and state are inside
    the Ch1/Ch2 dumps; its location is found offline later.
  * Properties live in Canon's RAM too (property manager); the MPU message traffic
    needs a logging build and is not part of this script.
  * Never reads below 0x10000 (page 0 is unmapped: reading it reboots the camera)
    and no MMIO outside the list below.
  * Resumable: run it again and it continues where it stopped (per file size).
  * Before starting it checks free disk space for everything requested.

Needs the ML build with USB debugging (v10 or later) on the card, and in your own
terminal first:  while true; do killall -9 ptpcamerad 2>/dev/null; sleep 0.2; done &
"""
import argparse, datetime, json, os, shutil, struct, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

OC_CHDK, CHDK_GETMEM, CHDK_CALL = 0x9999, 1, 3
STORE_GADGET = 0xe0004b7c | 1          # ROM: str r1,[r0]; bx lr
CHUNK = 0x100000                       # 1 MB per GetMemory (proven size)
MB = 1 << 20

STATES = [
    ('idle',       'camera on, Canon shooting screen WITHOUT LiveView if possible (else just after boot)'),
    ('lv',         'LiveView on, lens attached, ML menu closed, clean INFO view'),
    ('canon_menu', "Canon's MENU open (any page)"),
    ('playback',   'playback: an image on screen'),
    ('q_menu',     'LiveView with the Q menu open'),
    ('ml_menu',    "ML's menu open (trash / ML button)"),
]

# DRAM regions through the fixed CPU windows (see src/ibus.h)
RAM_REGIONS = [
    ('ch1_00010000', 0x00010000, 0x20000000),     # windows 0, 1 -> Ch1 bus 0x0..0x1fffffff
    ('ch2_20000000', 0x20000000, 0x40000000),     # windows 2, 3 -> Ch2 bus 0x0..0x1fffffff
]
UPPER_REGIONS = [
    ('upper_ch1_80000000', 0x80000000, 0xa0000000),   # windows 8, 9 -> Ch1 bus 0x2..0x3fffffff
    ('upper_ch2_a0000000', 0xa0000000, 0xc0000000),   # windows 10, 11 -> Ch2 bus 0x2..0x3fffffff
]

# dynamic window used for Ch3 (14: ML v11+ itself uses 15 for LiveView)
WIN = 14
WIN_TARGET = 0xd21440b0 + 8 * (WIN - 12)
WIN_RANGE = WIN_TARGET + 4
WIN_PARKED = ((0xc + WIN - 12) << 28) | 1

# MMIO ranges read before (safe on this camera): MEMIF windows, DWC3 globals
MMIO = [
    ('MEMIF fixed windows', 0xd2144080, 12 * 4),
    ('MEMIF dynamic windows', 0xd21440b0, 4 * 8),
    ('DWC3 global regs', 0xdec0c100, 0x60),
]

# RAM words worth recording per state (2.1.0)
POINTERS = [
    ('XCM ctx (_pXCM)', 0x1508f0), ('XOC handle [0][0]', 0x1508fc),
    ('CurrentImgAddr struct', 0x10644), ('LV_OVERLAYS_MODE (INFO view)', 0x2290c),
    ('CURRENT_GUI_MODE', 0x8f28), ('DISPLAY_IS_ON', 0x10b88),
    ('LiveViewApp_dialog', 0x21e74), ('MemiArbiter enabled', 0x72f4),
]


def plan(args):
    regions = list(RAM_REGIONS) + (list(UPPER_REGIONS) if args.upper else [])
    per_state = sum(e - s for _, s, e in regions) + args.ch3_mb * MB
    return regions, per_state


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--states', default=','.join(k for k, _ in STATES),
                    help='comma list from: ' + ', '.join(k for k, _ in STATES))
    ap.add_argument('--ch3-mb', type=int, default=256, help='DRAM Ch3 MB to dump per state (0 = none)')
    ap.add_argument('--upper', action='store_true', help='also CPU 0x80000000..0xbfffffff')
    ap.add_argument('--out', default=None, help='output dir (default roms/R5/fulldump_<date>)')
    ap.add_argument('--dry-run', action='store_true', help='only show the plan and the disk check')
    args = ap.parse_args()

    states = [s.strip() for s in args.states.split(',') if s.strip()]
    known = dict(STATES)
    bad = [s for s in states if s not in known]
    if bad:
        sys.exit(f"unknown state(s): {bad}")
    out = args.out or os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'roms', 'R5', 'fulldump_' + datetime.date.today().strftime('%Y%m%d'))
    os.makedirs(out, exist_ok=True)

    regions, per_state = plan(args)
    total = per_state * len(states)
    done = sum(os.path.getsize(os.path.join(dp, f)) for dp, _, fs in os.walk(out) for f in fs if f.endswith('.bin'))
    free = shutil.disk_usage(out).free
    need = total - done
    print(f"plan: {len(states)} state(s) x {per_state / MB:.0f} MB = {total / MB / 1024:.1f} GB "
          f"({done / MB:.0f} MB already there), free {free / MB / 1024:.1f} GB")
    for name, s, e in regions:
        print(f"  {name}: {s:#010x}..{e:#010x} ({(e - s) // MB} MB)")
    print(f"  ch3: {args.ch3_mb} MB through dynamic window {WIN}")
    print(f"  estimated time at ~50 MB/s: {need / (50 * MB) / 60:.0f} min")
    if need > free * 0.9:
        sys.exit("not enough free disk space (keeping 10% spare): use --states / --ch3-mb to dump less")
    if args.dry_run:
        return

    from mlptp import PTP
    p = PTP()
    p.open()
    for code in (0x9114, 0x9115):            # Canon remote mode: LiveView keeps running with USB
        p.op(code, (1,))

    def mem(addr, n):
        # page 0 is unmapped (reading it rebooted the camera); single words from
        # 0x1000 up are fine (ML itself reads 0x7300, 0x8f28), bulk only from 0x10000
        if addr < 0x1000 or (n > 0x100 and addr < 0x10000):
            sys.exit(f"refusing to read {addr:#x}+{n:#x}")
        rc, _, d = p.op(OC_CHDK, (CHDK_GETMEM, addr, n), timeout=30000)
        if rc != 0x2001 or len(d) != n:
            raise RuntimeError(f"GetMemory {addr:#x}+{n:#x} -> {rc:#x} ({len(d)} bytes)")
        return d

    w32 = lambda a: struct.unpack('<I', mem(a, 4))[0]

    def poke(addr, val):
        rc, _, _ = p.op_data(OC_CHDK, (CHDK_CALL,), struct.pack('<III', STORE_GADGET, addr, val))
        if rc != 0x2001:
            raise RuntimeError(f"store {addr:#x} -> {rc:#x}")

    def dump_range(path, start, end, read):
        """append-resume: the file size says how far we got"""
        have = os.path.getsize(path) if os.path.exists(path) else 0
        have -= have % CHUNK
        t0, got = time.time(), 0
        with open(path, 'r+b' if os.path.exists(path) else 'wb') as f:
            f.seek(have)
            f.truncate()
            for a in range(start + have, end, CHUNK):
                f.write(read(a, CHUNK))
                got += CHUNK
                if got % (64 * MB) == 0:
                    rate = got / (time.time() - t0) / MB
                    print(f"    {os.path.basename(path)} {a + CHUNK - start >> 20}/{(end - start) >> 20} MB, {rate:.0f} MB/s", flush=True)

    for st in states:
        sd = os.path.join(out, st)
        os.makedirs(sd, exist_ok=True)
        print(f"\n=== state '{st}': {known[st]}")
        input("    put the camera in this state, then press Enter ")
        meta = {'state': st, 'time': datetime.datetime.now().isoformat(timespec='seconds'), 'pointers': {}}
        for name, a in POINTERS:
            meta['pointers'][name] = f"{w32(a):#010x}"
        meta['win14'] = [f"{w32(WIN_TARGET):#010x}", f"{w32(WIN_RANGE):#010x}"]
        print("    " + ', '.join(f"{k} {v}" for k, v in meta['pointers'].items()))

        with open(os.path.join(sd, 'mmio.txt'), 'w') as f:
            for name, a, n in MMIO:
                d = mem(a, n)
                f.write(f"# {name} @ {a:#010x}\n")
                for i in range(0, n, 16):
                    f.write(f"{a + i:08x}  " + ' '.join(f"{struct.unpack_from('<I', d, i + k)[0]:08x}"
                                                         for k in range(0, min(16, n - i), 4)) + "\n")

        for name, s, e in regions:
            print(f"  {name}")
            dump_range(os.path.join(sd, name + '.bin'), s, e, mem)

        if args.ch3_mb:
            target, rng = w32(WIN_TARGET), w32(WIN_RANGE)
            base = rng & 0xFFFF0000
            size = ((rng & 0xFFFF) << 16) + 0x10000 - base
            if target != WIN_PARKED or size < 16 * MB:
                print(f"  ch3 skipped: window {WIN} not parked ({target:#x}, {rng:#x})")
            else:
                step = (size // MB) * MB & ~(MB - 1)          # whole MB that fit the window
                print(f"  ch3 ({args.ch3_mb} MB, window {WIN} at {base:#x}, {step >> 20} MB per mapping)")

                def read_ch3(bus, n):
                    seg = bus - (bus % step)          # whole-MB aligned window start
                    poke(WIN_TARGET, (seg & ~0xFFFFF) | 3)
                    try:
                        return mem(base + (bus - seg), n)
                    finally:
                        poke(WIN_TARGET, target)
                try:
                    dump_range(os.path.join(sd, 'ch3_00000000.bin'), 0, args.ch3_mb * MB, read_ch3)
                finally:
                    if w32(WIN_TARGET) != target:
                        poke(WIN_TARGET, target)
                meta['win14_restored'] = f"{w32(WIN_TARGET):#010x}"

        with open(os.path.join(sd, 'meta.json'), 'w') as f:
            json.dump(meta, f, indent=1)
        print(f"  state '{st}' done")

    print(f"\nall done: {out}\nafterwards: kill %1; killall -CONT ptpcamerad")


if __name__ == '__main__':
    main()
