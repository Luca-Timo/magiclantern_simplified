/**
 * R5 2.1.0: LiveView image for ML overlays (zebras, peaking, histogram...).
 *
 * Canon's LV image is on DRAM Ch3, which has no fixed CPU window, and it is
 * 10-bit 4:2:2 packed (5 bytes per 2 pixels: U Y0 V Y1, 10 bits each, LSB
 * first), while ML's YUV code expects 8-bit UYVY in CPU memory.
 *
 * r5_lv_yuv422() points MEMIF dynamic window 15 (parked by Canon) at the
 * current frame, converts it to 8-bit UYVY into an ML buffer and restores the
 * window. Rate-limited: callers within R5_LV_MIN_MS of the last copy get the
 * same buffer. Verified over USB (tools/lv_ch3.py) with the same window and
 * addresses: CurrentImgAddr struct *(0x10644), +0x130 = IBus addr of the
 * frame being displayed, +0x1d0..: lo, ch, ?, width, height. Canon
 * triple-buffers it (3:00ed5400, 3:009e3800, 3:004f1c00 seen).
 */

#include "dryos.h"
#include "ibus.h"
#include "propvalues.h"
#include "exmem.h"
#include "edmac-memcpy.h"
#include "menu.h"
#include "config.h"

#ifdef CONFIG_LV_YUV_FROM_IBUS

#define R5_DISP_IMG_PTR   0x10644
#define R5_LV_WIN         15
#define R5_LV_WIN_PARKED  0xf0000001
#define R5_LV_W           1024
#define R5_LV_H           682
#define R5_LV_MIN_MS      200     /* a copy takes ~110 ms (device memory reads): keep the CPU free */

/* refresh interval: 3x the last copy time (bus busy at most ~1/3 of the
 * time, like v25-v28), at least 60 ms, at most R5_LV_MIN_MS */
#define R5_LV_DUTY_MS() MAX(60, MIN(R5_LV_MIN_MS, (int)(r5_lv_last_us * 3 / 1000)))

static uint32_t *lv_buf;            /* 8-bit UYVY, R5_LV_W * R5_LV_H * 2 bytes */
static int lv_buf_valid;
static int lv_last_ms;
static struct semaphore *lv_sem;

/* read every second line of Canon's frame (half the Ch3 bus load, ~2x faster) */
static CONFIG_INT("lv.copy.half", lv_copy_half, 1);

int r5_lv_copies, r5_lv_errors;     /* counters, for the Debug menu / USB */
uint32_t r5_lv_last_ibus, r5_lv_last_us;
/* why copies failed: 0 no struct, 1 address 0 (fallback used if any), 2 not
 * DRAM Ch3, 3 size, 4 window too small, 5 window busy */
uint32_t r5_lv_err_why[6];

#ifdef CONFIG_EDMAC_MEMCPY_DX
/*
 * Fast path: EDMAC copies the 10-bit frame from DRAM Ch3 into an ML buffer
 * (heap, DRAM Ch1) in a few ms; the CPU then converts from normal RAM instead
 * of reading device memory through the window (~110 ms per frame).
 * Any EDMAC error -> counted; after R5_LV_DMA_MAX_ERR the window path is used
 * for the rest of the session.
 */
#define R5_LV_DMA_MAX_ERR 3
static struct ibus_buf raw_buf;
int r5_lv_dma_copies, r5_lv_dma_errors, r5_lv_dma_off;
uint32_t r5_lv_dma_us;

/* off by default since v21: v20 froze the camera after a few EDMAC copies */
static CONFIG_INT("lv.copy.edmac", lv_copy_edmac, 0);

static MENU_UPDATE_FUNC(lv_edmac_update)
{
    MENU_SET_WARNING(MENU_WARN_INFO, "EDMAC copies %d, errors %d%s, last %d us. Off = CPU copy (slow, safe).",
                     r5_lv_dma_copies, r5_lv_dma_errors, r5_lv_dma_off ? " (disabled)" : "", r5_lv_dma_us);
}

static struct menu_entry lv_edmac_menu[] = {
    {
        .name   = "LV copy: half lines",
        .priv   = &lv_copy_half,
        .max    = 1,
        .help   = "Overlays read every second line of the LiveView image (faster,",
        .help2  = "less memory bus load). Off = all lines (sharper focus peaking).",
    },
    {
        .name   = "LV copy via EDMAC",
        .priv   = &lv_copy_edmac,
        .max    = 1,
        .update = lv_edmac_update,
        .help   = "Experimental: copy the LiveView frame with EDMAC (fast overlays).",
        .help2  = "v20 froze the camera with this on. Test only, off after reboot if it hangs.",
    },
};

static void lv_edmac_menu_init()
{
    menu_add("Debug", lv_edmac_menu, COUNT(lv_edmac_menu));
}
INIT_FUNC("lv_edmac_menu", lv_edmac_menu_init);
#endif

static void r5_lvbuf_init()
{
    lv_sem = create_named_semaphore("r5_lvbuf", 1);
}
INIT_FUNC("r5_lvbuf", r5_lvbuf_init);

/* 4 groups of 5 bytes (20 bytes = 5 aligned words of device memory) -> 8 px */
static inline void convert_row(volatile uint32_t *src, uint32_t *dst, int words)
{
    for (int i = 0; i < words; i += 5)
    {
        uint32_t w[5] = { src[i], src[i+1], src[i+2], src[i+3], src[i+4] };
        const uint8_t *b = (const uint8_t *)w;
        for (int g = 0; g < 4; g++, b += 5)
        {
            uint32_t lo = b[0] | (b[1] << 8) | (b[2] << 16) | ((uint32_t)b[3] << 24);
            uint32_t u  = (lo >> 2)  & 0xff;            /* bits  0..9,  top 8 */
            uint32_t y0 = (lo >> 12) & 0xff;            /* bits 10..19 */
            uint32_t v  = (lo >> 22) & 0xff;            /* bits 20..29 */
            uint32_t y1 = b[4];                         /* bits 32..39 of 30..39 */
            *dst++ = u | (y0 << 8) | (v << 16) | (y1 << 24);
        }
    }
}

/* wait without touching memory (no bus traffic), unlike msleep's 10 ms tick */
static void spin_us(int us)
{
    int t0 = (int)get_us_clock();
    while ((int)get_us_clock() - t0 < us)
        asm volatile ("nop; nop; nop; nop");
}

/* burst-read words (multiple of 4) of device memory into cached RAM: one
 * ldm = one 16-byte bus transaction instead of 4 single-word reads */
static void read_burst(volatile uint32_t *src, uint32_t *dst, int words)
{
    asm volatile(
        "1: ldmia %0!, {r2, r3, r4, r5}\n"
        "   stmia %1!, {r2, r3, r4, r5}\n"
        "   subs  %2, %2, #4\n"
        "   bne   1b\n"
        : "+r"(src), "+r"(dst), "+r"(words) :: "r2", "r3", "r4", "r5", "memory", "cc");
}

/* tearing diagnostics: copies that ended later than Canon's buffer reuse time */
int r5_lv_torn, r5_lv_unsynced;
uint32_t r5_lv_sync_us;

static int copy_frame()
{
    static uint64_t last_good;
    uint32_t d = MEM(R5_DISP_IMG_PTR);
    if (!d) { r5_lv_err_why[0]++; return 0; }
    /* Canon triple-buffers and switches every ~37 ms (3:00000000 in between);
     * a buffer is rewritten ~2 frames after it was shown. Wait for the next
     * switch, so the copy starts with the whole ~74 ms before reuse (v28 started
     * at a random moment: copies of 60-80 ms tore on fast movement) */
    volatile uint64_t *cur = (volatile uint64_t *)(d + 0x130);
    uint64_t was = *cur, ibus = 0;
    int t_wait = get_us_clock();
    while ((int)get_us_clock() - t_wait < 45000)
    {
        uint64_t v = *cur;
        if (IBUS_LO(v) && v != was) { ibus = v; break; }
        if (!IBUS_LO(v)) was = 0;           /* switching: the next valid one is new */
        spin_us(150);
    }
    int t_pub = get_us_clock();
    r5_lv_sync_us = t_pub - t_wait;
    if (!ibus)
    {
        r5_lv_unsynced++;
        ibus = *cur;
    }
    if (!IBUS_LO(ibus))
    {
        r5_lv_err_why[1]++;
        if (!last_good) return 0;
        ibus = last_good;
    }
    uint32_t w = MEM(d + 0x1dc), h = MEM(d + 0x1e0);
    if (IBUS_DRAM_CH(ibus) != 3) { r5_lv_err_why[2]++; return 0; }
    if (w != R5_LV_W || h != R5_LV_H) { r5_lv_err_why[3]++; return 0; }
    last_good = ibus;

    uint32_t row_bytes = R5_LV_W * 5 / 2;          /* 2560, a multiple of 20 */
    uint32_t bytes = row_bytes * R5_LV_H;
    if ((IBUS_LO(ibus) & 0xFFFFF) + bytes > dynwin_size(R5_LV_WIN))
        { r5_lv_err_why[4]++; return 0; }

#ifdef CONFIG_EDMAC_MEMCPY_DX
    if (lv_copy_edmac && !r5_lv_dma_off)
    {
        if (!raw_buf.cpu && exmem_ibus_alloc(&raw_buf, bytes, 0x100, -1, IBUS_BUF_LONG_LIVED))
        {
            r5_lv_dma_off = 1;          /* no buffer: window path */
        }
        else
        {
            int t0 = get_us_clock();
            int ok = 0;
            /* Canon's still capture uses the same EDMAC pair: take Canon's
             * resource lock; if Canon holds it, use the window path this time */
            if (edmac_memcpy_res_trylock(20) == 0)
            {
                ok = edmac_copy_ibus(raw_buf.ibus, ibus, bytes) == 0;
                edmac_memcpy_res_unlock();
                if (!ok && ++r5_lv_dma_errors >= R5_LV_DMA_MAX_ERR)
                {
                    r5_lv_dma_off = 1;
                }
            }
            if (ok)
            {
                r5_lv_dma_us = get_us_clock() - t0;
                const uint32_t *src = raw_buf.cpu;
                uint32_t *dst = lv_buf;
                for (int y = 0; y < R5_LV_H; y++)
                {
                    convert_row((volatile uint32_t *)src, dst, row_bytes / 4);
                    src += row_bytes / 4;
                    dst += R5_LV_W / 2;
                }
                r5_lv_last_us = get_us_clock() - t0;
                r5_lv_last_ibus = IBUS_LO(ibus);
                r5_lv_dma_copies++;
                return 1;
            }
        }
    }
#endif

    uint32_t saved = *dynwin_reg(R5_LV_WIN, 0);
    if (saved != R5_LV_WIN_PARKED)
    {
        r5_lv_err_why[5]++;
        /* somebody else uses the window: leave it alone */
        return 0;
    }

    int t0 = get_us_clock();
    volatile uint32_t *src = (volatile uint32_t *)dynwin_map(R5_LV_WIN, ibus);
    if (!src) return 0;
    uint32_t *dst = lv_buf;
    for (int y = 0; y < R5_LV_H; y++)
    {
        if (lv_copy_half && (y & 1))
        {
            /* half lines: repeat the line above, read nothing */
            memcpy(dst, dst - R5_LV_W / 2, R5_LV_W * 2);
        }
        else
        {
            static uint32_t row[R5_LV_W * 5 / 8];
            read_burst(src, row, row_bytes / 4);
            convert_row(row, dst, row_bytes / 4);
        }
        src += row_bytes / 4;
        dst += R5_LV_W / 2;
        /* give the bus back now and then: a 100 ms burst of uncached Ch3 reads
         * froze LiveView when AF-ON was pressed (camera, v24) */
        if ((y & 31) == 31) spin_us(300);   /* no memory reads: the bus is free (msleep(1) = 10 ms tick) */
    }
    *dynwin_reg(R5_LV_WIN, 0) = saved;
    asm volatile ("dsb sy" ::: "memory");

    r5_lv_last_us = get_us_clock() - t0;
    r5_lv_last_ibus = IBUS_LO(ibus);
    if ((int)get_us_clock() - t_pub > 70000) r5_lv_torn++;
    return 1;
}

/* 8-bit UYVY copy of the current LV frame, or NULL if not available */
void *r5_lv_yuv422()
{
    /* while focusing, Canon's AF uses the bus heavily: keep the last frame */
    if (lv_buf_valid && get_halfshutter_pressed())
        return lv_buf;

    if (!lv || !lv_sem)
        return NULL;

    if (!lv_buf)
    {
        lv_buf = malloc(R5_LV_W * R5_LV_H * 2);
        if (!lv_buf) return NULL;
    }

    if (take_semaphore(lv_sem, 500) != 0)
        return lv_buf_valid ? lv_buf : NULL;

    int now = get_ms_clock();
#ifdef CONFIG_EDMAC_MEMCPY_DX
    /* EDMAC + conversion from RAM is much cheaper: refresh more often */
    int min_ms = (lv_copy_edmac && r5_lv_dma_copies && !r5_lv_dma_off) ? 40 :
                 R5_LV_DUTY_MS();
#else
    int min_ms = R5_LV_DUTY_MS();
#endif
    if (!lv_buf_valid || now - lv_last_ms >= min_ms)
    {
        if (copy_frame())
        {
            lv_buf_valid = 1;
            r5_lv_copies++;
        }
        else
        {
            r5_lv_errors++;
            now = lv_last_ms;       /* failed: try again at the next call */
        }
        lv_last_ms = now;
    }
    give_semaphore(lv_sem);
    return lv_buf_valid ? lv_buf : NULL;
}

#endif /* CONFIG_LV_YUV_FROM_IBUS */
