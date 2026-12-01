#!/usr/bin/env python3
"""Why doesn't ML draw in LiveView? Reads ML's global-draw state over USB.

  python3 tools/gd_diag.py [SYM]      SYM: magiclantern.sym of the build on the card
                                      (default dist/R5_210_dx_v28/magiclantern.sym)

Reads ML variables and calls ML's own check functions (CHDK CallFunction, no
arguments, read-only). Run it with the camera in the clean INFO view (index 3).
"""
import os, struct, sys, time
HERE = os.path.dirname(__file__)
sys.path.insert(0, HERE)
from mlptp import PTP, OC_CHDK, CHDK_GETMEM
from lv_ml import syms

CHDK_CALL = 3
VARS = ['ml_started', 'lv', 'lv_disp_mode', 'lv_paused', 'lv_dispsize',
        'idle_globaldraw_disable', 'hist_draw', 'r5_lv_copies', 'r5_lv_errors']
RAW = [(0x2290c, 'LV_OVERLAYS_MODE (3 = clean)'), (0x10b88, 'DISPLAY_IS_ON'), (0x8f28, 'CURRENT_GUI_MODE')]
CALLS = ['get_global_draw', 'zebra_should_run', 'bmp_is_on', 'liveview_display_idle',
         'gui_menu_shown', 'job_state_ready_to_take_pic', 'is_movie_mode',
         'lv_luma_is_accurate', 'get_expsim', 'get_digic_iso_gain_photo', 'can_use_raw_overlays']


def main():
    s = syms(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.environ.get('R5_WORK', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')), 'dist', 'R5_210_dx_v28', 'magiclantern.sym'))
    p = PTP()
    p.open()
    for code in (0x9114, 0x9115):
        p.op(code, (1,))
    wait = int(os.environ.get('WAIT', '5'))
    print(f"waiting {wait}s: put the camera in the clean INFO view, ML menu closed")
    time.sleep(wait)

    def w32(a):
        rc, _, d = p.op(OC_CHDK, (CHDK_GETMEM, a, 4))
        return struct.unpack('<I', d)[0] if rc == 0x2001 and len(d) == 4 else None

    for rnd in range(2):
        print(f"--- read {rnd + 1}")
        for v in VARS:
            if v in s:
                print(f"  {v:26s} = {w32(s[v])}")
        for a, name in RAW:
            print(f"  {name:26s} = {w32(a)}")
        for f in CALLS:
            if f in s:
                rc, par, _ = p.op_data(OC_CHDK, (CHDK_CALL,), struct.pack('<I', s[f]))
                print(f"  {f + '()':26s} -> {par[0] if rc == 0x2001 and par else 'call failed %#x' % rc}")
        time.sleep(2)


if __name__ == '__main__':
    main()
