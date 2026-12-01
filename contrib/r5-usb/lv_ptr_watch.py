#!/usr/bin/env python3
"""Watch Canon's LiveView frame pointers (CurrentImgAddr struct *(0x10644)) over USB.

  python3 tools/lv_ptr_watch.py [SECONDS]      (default 40; Ctrl+C stops early)
  STATS=1 python3 tools/lv_ptr_watch.py 30      once a second: copies/s, copy time,
                                                sync wait, torn / unsynced (v29+)

Prints a line whenever one of the five image slots (+0x120..+0x160, 64-bit IBus
address each) or ML's copy counters change, with a timestamp. Use it while ML's
false colour goes through a slow phase: shows which slot Canon uses then.
"""
import os, struct, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from mlptp import PTP, OC_CHDK, CHDK_GETMEM
from lv_ml import syms

WORK = os.environ.get('R5_WORK', os.path.join(HERE, '..'))
SLOTS = [(0x130, 't0'), (0x140, 't1'), (0x120, 't2'), (0x150, 't3'), (0x160, 't4')]


def main():
    secs = float(sys.argv[1]) if len(sys.argv) > 1 else 40
    s = syms(os.environ.get('SYM', os.path.join(WORK, 'dist', 'R5_210_dx_v39', 'magiclantern.sym')))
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
    d = w32(0x10644)
    print(f"CurrentImgAddr struct at {d:#x}; slots t0 +0x130, t1 +0x140, t2 +0x120, t3 +0x150, t4 +0x160")
    t0, last = time.time(), None
    if os.environ.get('STATS'):
        prev = None
        try:
            while time.time() - t0 < secs:
                v = dict(copies=w32(s['r5_lv_copies']), err=w32(s['r5_lv_errors']), copy_us=w32(s['r5_lv_last_us']),
                         sync_us=w32(s['r5_lv_sync_us']), torn=w32(s['r5_lv_torn']), unsynced=w32(s['r5_lv_unsynced']))
                if prev:
                    print(f"{time.time() - t0:5.1f}s  {v['copies'] - prev['copies']:2d} copies/s  copy {v['copy_us'] / 1000:5.1f} ms  "
                          f"sync wait {v['sync_us'] / 1000:4.1f} ms  torn +{v['torn'] - prev['torn']} (total {v['torn']})  "
                          f"unsynced +{v['unsynced'] - prev['unsynced']}  err +{v['err'] - prev['err']}"
                          + (f"  | EDMAC {w32(s['r5_lv_dma_copies'])} copies, transfer {w32(s['r5_lv_dma_us']) / 1000:.1f} ms" if 'r5_lv_dma_us' in s else '')
                          + (f", cached read ok {w32(s['r5_lv_cache_ok'])} bad {w32(s['r5_lv_cache_bad'])}" if 'r5_lv_cache_ok' in s else ''), flush=True)
                if 'lv_prof_max' in s:            # v30+: overlay loop step times, max over the last second
                    mx = struct.unpack('<10I', mem(s['lv_prof_max'], 40))
                    passes = w32(s['lv_prof_last'] + 6 * 4)
                    if prev and 'passes' in prev:
                        print(f"        loop {passes - prev['passes']:3d} passes/s, max ms: pass {mx[0] / 1000:6.1f}  vsync {mx[1] / 1000:5.1f}  "
                              f"falsecol {mx[2] / 1000:5.1f}  zebra {mx[3] / 1000:5.1f}  lens top {mx[4] / 1000:6.1f}  "
                              f"lens bot {mx[5] / 1000:6.1f}  spot {mx[7] / 1000:5.1f}  | bmp refresh {mx[8] / 1000:5.1f}  hide {mx[9] / 1000:5.1f}", flush=True)
                    if 'r5_ovl_latency_max' in s:      # v36+: frame grab -> overlay handed to the display
                        lat, latmax = w32(s['r5_ovl_latency_us']), w32(s['r5_ovl_latency_max'])
                        print(f"        overlay latency: last {lat / 1000:5.1f} ms, max {latmax / 1000:5.1f} ms (grab of the LV frame -> refresh done)", flush=True)
                        p.op_data(OC_CHDK, (3,), struct.pack('<III', 0xe0004b7c | 1, s['r5_ovl_latency_max'], 0))
                    v['passes'] = passes
                    for i in range(10):                 # reset the maxima (ROM store gadget)
                        if i != 6 and mx[i]:
                            p.op_data(OC_CHDK, (3,), struct.pack('<III', 0xe0004b7c | 1, s['lv_prof_max'] + 4 * i, 0))
                prev = v
                time.sleep(1)
        except KeyboardInterrupt:
            pass
        return
    try:
        while time.time() - t0 < secs:
            blk = mem(d + 0x120, 0x50)
            slots = [struct.unpack_from('<II', blk, off - 0x120) for off, _ in SLOTS]
            cnt = (w32(s['r5_lv_copies']), w32(s['r5_lv_errors']))
            state = (slots, cnt)
            if state != last:
                txt = '  '.join(f"{n}={hi}:{lo:08x}" for (lo, hi), (_, n) in zip(slots, SLOTS))
                print(f"{time.time() - t0:6.2f}s  {txt}  copies {cnt[0]} err {cnt[1]}", flush=True)
                last = state
            time.sleep(0.03)
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
