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

#ifdef CONFIG_LV_YUV_FROM_IBUS

#define R5_DISP_IMG_PTR   0x10644
#define R5_LV_WIN         15
#define R5_LV_WIN_PARKED  0xf0000001
#define R5_LV_W           1024
#define R5_LV_H           682
#define R5_LV_MIN_MS      200     /* a copy takes ~110 ms (device memory reads): keep the CPU free */

static uint32_t *lv_buf;            /* 8-bit UYVY, R5_LV_W * R5_LV_H * 2 bytes */
static int lv_buf_valid;
static int lv_last_ms;
static struct semaphore *lv_sem;

int r5_lv_copies, r5_lv_errors;     /* counters, for the Debug menu / USB */
uint32_t r5_lv_last_ibus, r5_lv_last_us;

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

static int copy_frame()
{
    uint32_t d = MEM(R5_DISP_IMG_PTR);
    if (!d) return 0;
    uint64_t ibus = *(volatile uint64_t *)(d + 0x130);
    uint32_t w = MEM(d + 0x1dc), h = MEM(d + 0x1e0);
    if (IBUS_DRAM_CH(ibus) != 3 || w != R5_LV_W || h != R5_LV_H)
        return 0;

    uint32_t row_bytes = R5_LV_W * 5 / 2;          /* 2560, a multiple of 20 */
    uint32_t bytes = row_bytes * R5_LV_H;
    if ((IBUS_LO(ibus) & 0xFFFFF) + bytes > dynwin_size(R5_LV_WIN))
        return 0;

#ifdef CONFIG_EDMAC_MEMCPY_DX
    if (!r5_lv_dma_off)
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
        /* somebody else uses the window: leave it alone */
        return 0;
    }

    int t0 = get_us_clock();
    volatile uint32_t *src = (volatile uint32_t *)dynwin_map(R5_LV_WIN, ibus);
    if (!src) return 0;
    uint32_t *dst = lv_buf;
    for (int y = 0; y < R5_LV_H; y++)
    {
        convert_row(src, dst, row_bytes / 4);
        src += row_bytes / 4;
        dst += R5_LV_W / 2;
    }
    *dynwin_reg(R5_LV_WIN, 0) = saved;
    asm volatile ("dsb sy" ::: "memory");

    r5_lv_last_us = get_us_clock() - t0;
    r5_lv_last_ibus = IBUS_LO(ibus);
    return 1;
}

/* 8-bit UYVY copy of the current LV frame, or NULL if not available */
void *r5_lv_yuv422()
{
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
    int min_ms = (r5_lv_dma_copies && !r5_lv_dma_off) ? 40 : R5_LV_MIN_MS;
#else
    int min_ms = R5_LV_MIN_MS;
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
        }
        lv_last_ms = now;
    }
    give_semaphore(lv_sem);
    return lv_buf_valid ? lv_buf : NULL;
}

#endif /* CONFIG_LV_YUV_FROM_IBUS */
