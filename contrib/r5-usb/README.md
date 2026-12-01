# R5 2.1.0 USB debugging tools

Host-side Python tools for the Canon EOS R5 (firmware 2.1.0) Magic Lantern port.
They talk to ML's CHDK PTP handler over USB (ML build with CONFIG_PTP /
CONFIG_PTP_CHDK, platform/R5.210, "dx v10" or later): read memory, call
functions, and read the LiveView image and ML's overlay state without swapping
cards.

Needs Python 3 with pyusb + libusb (Homebrew), numpy for the image tools.

On macOS, ptpcamerad grabs the camera; keep it away while testing, in your own
terminal, before plugging the camera in:

    while true; do killall -9 ptpcamerad 2>/dev/null; sleep 0.2; done &
    # ... run the tools ...
    kill %1; killall -CONT ptpcamerad

Paths: the tools write to `$R5_WORK/logs`, `$R5_WORK/roms/R5` and read ML symbols
from `$R5_WORK/dist/<build>/magiclantern.sym` (default R5_WORK: the parent of
this directory). Dumps of Canon ROM / RAM are for your own use only: don't publish them.

| tool | what |
|---|---|
| mlptp.py | PTP client; `info`, `version`, `peek ADDR [LEN]`, `dump`, `test`, `dwc3` (USB controller ID) |
| lv_ch3.py | LiveView image from DRAM Ch3 through a MEMIF dynamic window (10-bit packed UYVY -> PNG) |
| lv_ml.py | ML's own 8-bit LV copy (r5_lv_yuv422(), as used by zebras etc.) + copy / EDMAC counters |
| lv_grab.py | Canon's GUI buffer (XCM+0x6d0, 12-bit YUV) - historical, it is not the LV image |
| ram_dump.py | RAM range dump in 1 MB chunks, resumable |
| full_dump.py | one-shot dump for emulator work: Ch1/Ch2/Ch3 RAM, safe MMIO, pointers, per camera state |
| watch_mem.py | print words when they change (e.g. INFO view index) |
| gd_diag.py | why does ML (not) draw: global draw / zebra / LV idle conditions |
| bmp_peek.py | ML's indexed overlay buffer and zebra mirror |
| zebra_check.py | overlays drawn vs. the LV image they were computed from |
| layer_test.py | step-by-step test of ML's own XCM display layer (builds without the dedicated layer) |

Never read below 0x10000 in bulk (page 0 is unmapped: the camera reboots); the
tools refuse to.
