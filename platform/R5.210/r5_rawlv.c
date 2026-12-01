/**
 * R5 2.1.0: RAW LiveView test helpers, called over USB (contrib/r5-usb/raw_lv_check.py,
 * CHDK CallFunction). Nothing runs on its own; CONFIG_RAW_LIVEVIEW stays off until
 * these confirm the stream on the camera. Values: consts.h (RAW_LV_*).
 *
 *   r5_raw_save(on)       call(RAW_LV_SAVE_EVENTPROC, on)   - ML's call() convention
 *   r5_raw_save_ptr(on)   same, passing a pointer to the value (in case the R5
 *                         eventproc reads *(int *)arg, as the ROM handler suggests)
 *   r5_raw_grab(y0, n)    EDMAC-copy n raw lines from line y0 of the current frame
 *                         (Canon's buffer is on DRAM Ch4/5, no CPU window) into
 *                         an ML buffer; returns its CPU address, or < 0
 *
 * r5_raw_info[]: 0 width, 1 height, 2 bpp, 3 pitch, 4 addr hi (DRAM ch),
 * 5 addr lo, 6 bytes copied, 7 last error code, 8 save_raw flag, 9 raw type.
 */

#include "dryos.h"
#include "ibus.h"
#include "exmem.h"
#include "edmac-memcpy.h"

#if defined(CONFIG_R5) && defined(RAW_LV_IMGC_STATE)

#define ST(off)          MEM(RAW_LV_IMGC_STATE + (off))
#define GRAB_MAX         (2 * 1024 * 1024)

extern int call(const char *name, ...);

uint32_t r5_raw_info[10];
static struct ibus_buf grab_buf;

static void snapshot()
{
    r5_raw_info[0] = ST(0x14);
    r5_raw_info[1] = ST(0x18);
    r5_raw_info[2] = ST(0x10);
    r5_raw_info[3] = ST(0x14) * ST(0x10) / 8;
    r5_raw_info[4] = ST(0x54);
    r5_raw_info[5] = ST(0x50);
    r5_raw_info[8] = ST(0x2c);
    r5_raw_info[9] = ST(0x00);
}

int r5_raw_save(int on)
{
    int r = call(RAW_LV_SAVE_EVENTPROC, on);
    snapshot();
    return r;
}

int r5_raw_save_ptr(int on)
{
    static int value;
    value = on;
    int r = call(RAW_LV_SAVE_EVENTPROC, &value);
    snapshot();
    return r;
}

int r5_raw_grab(int y0, int lines)
{
    snapshot();
    uint32_t w = r5_raw_info[0], h = r5_raw_info[1], pitch = r5_raw_info[3];
    uint64_t base = ((uint64_t)r5_raw_info[4] << 32) | r5_raw_info[5];
    r5_raw_info[6] = 0;
    if (!w || !h || !pitch || !r5_raw_info[5])  { r5_raw_info[7] = 1; return -1; }   /* no raw frame yet */
    if (y0 < 0 || (uint32_t)y0 >= h)             { r5_raw_info[7] = 2; return -2; }
    if ((uint32_t)(y0 + lines) > h) lines = h - y0;
    uint32_t len = lines * pitch;
    if (len > GRAB_MAX) len = GRAB_MAX - GRAB_MAX % pitch;
    len &= ~15u;                                  /* EDMAC transfer unit */

    if (!grab_buf.cpu && exmem_ibus_alloc(&grab_buf, GRAB_MAX, 0x100, -1, IBUS_BUF_LONG_LIVED))
    {
        r5_raw_info[7] = 3;
        return -3;
    }
    uint64_t src = base + (uint64_t)y0 * pitch;
    if (edmac_memcpy_res_trylock(100))           { r5_raw_info[7] = 4; return -4; }
    int r = edmac_copy_ibus(grab_buf.ibus, src, len);
    edmac_memcpy_res_unlock();
    if (r)                                       { r5_raw_info[7] = 5; return -5; }
    r5_raw_info[6] = len;
    r5_raw_info[7] = 0;
    return (int)grab_buf.cpu;
}

#endif
