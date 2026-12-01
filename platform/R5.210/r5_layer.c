/**
 * R5 2.1.0: ML's own display layer, switched on step by step over USB.
 *
 * Without its own layer ML draws into Canon's GUI layer (XCM slot 0), so every
 * Canon redraw (button press, info change) paints over ML's menu and overlays.
 * dx v5 created an own layer at boot (CONFIG_COMPOSITOR_DEDICATED_LAYER) and
 * the camera then showed Err 70 at every boot. So here nothing happens at
 * boot: each step is a function called over USB (tools/layer_test.py, CHDK
 * CallFunction), and a battery pull always gives a normal boot.
 *
 *   r5_layer_alloc()      buffer + MARV, cloned from Canon's slot 0 MARV
 *                         (same 2048 pitch, flags, geometry), test pattern
 *   r5_layer_attach(n)    put it into XCM slot n (2 or 3), same source area as
 *                         Canon's slot 0, enable, XimrExe -> visible?
 *   r5_layer_use(1/0)     make ML draw into it (rgb_vram_info) / back to Canon
 *   r5_layer_detach(n)    disable slot n again
 *
 * Results / state in r5_layer_state[] for readback.
 */

#include "dryos.h"
#include "bmp.h"
#include "ibus.h"

#if defined(FEATURE_VRAM_RGBA) && defined(CONFIG_COMPOSITOR_XCM) && !defined(CONFIG_COMPOSITOR_DEDICATED_LAYER)

extern void *_pXCM;
extern struct MARV *XCM_GetSourceSurface(void *pXCM, uint32_t layer_id);
extern uint32_t XCM_SetSourceSurface(void *pXCM, uint32_t layer, struct MARV *pMARV);
extern uint32_t XCM_SetSourceArea(void *pXCM, uint32_t layer, uint16_t x, uint16_t y, uint16_t w, uint16_t h);
extern uint32_t XCM_SetLayerOffset(void *pXCM, uint32_t layer, uint16_t x, uint16_t y);
extern uint32_t XOC_SetLayerEnable(int p1, int p2, uint32_t layer, int enable);
extern int XimrExe(void *);
extern int XCM_MakeContext(void *pXCM);
extern struct semaphore *winsys_sem;

#define R5_SLOT_BASE   0x1700           /* XCM source slots: +0x1700 + 0x24 * n */
#define R5_LAYER_W     2048             /* as Canon's layers (pitch) */
#define R5_LAYER_H     540              /* ML uses 152,30 .. 872,510 of it */

/* readback over USB:
 *  [0] state (1 alloc, 2 attached, 3 in use)  [1] MARV  [2] bitmap  [3] ibus hi  [4] ibus lo
 *  [5] slot  [6] attach ret  [7] XimrExe ret  [8..10] Canon slot0 area words  [11] Canon MARV */
uint32_t r5_layer_state[16];
struct MARV *r5_own_marv;
int r5_layer_in_use;                   /* bmp.c: write every pixel (no Canon redraw below us) */

static struct MARV *canon_marv;

#define XOC_HANDLES    0x1508fc         /* VMIX: XOC handle [disp 0..2][xoc 0..3]; +4 = layer mask */

/* ch2 = 0: buffer from fio_malloc (DRAM Ch1, as dx v5: Err 70 on the camera).
 * ch2 = 1: lower half (rows 540..1079) of Canon's slot 0 buffer, DRAM Ch2 like
 *          Canon's own layers; the LCD only shows rows 30..509 of it. Tested
 *          on the camera 2026-12-01 (via USB): accepted, test bar shown. */
static int layer_alloc(int ch2)
{
    if (r5_own_marv) return (int)r5_own_marv;

    canon_marv = XCM_GetSourceSurface(_pXCM, 0);
    if (!canon_marv || canon_marv->signature != 0x5652414D) return -1;

    struct MARV *m = malloc(sizeof(struct MARV));
    if (!m) return -2;
    uint8_t *bm;
    if (ch2)
    {
        if (canon_marv->width != 2048 || canon_marv->height != 1080 ||
            IBUS_DRAM_CH(canon_marv->ibus_addr) != 2)
        {
            free(m);
            return -3;
        }
        bm = UNCACHEABLE(canon_marv->bitmap_data + R5_LAYER_W * R5_LAYER_H * 4);
    }
    else
    {
        uint8_t *raw = fio_malloc(R5_LAYER_W * R5_LAYER_H * 4 + 0x100);
        if (!raw) { free(m); return -2; }
        bm = UNCACHEABLE((uint8_t *)(((uintptr_t)raw + 0xFF) & ~0xFFu));
    }

    memcpy(m, canon_marv, sizeof(struct MARV));   /* flags, pmem etc. as Canon's */
    m->bitmap_data = bm;
    m->opacity_data = 0;
    m->ibus_addr = ch2 ? canon_marv->ibus_addr + R5_LAYER_W * R5_LAYER_H * 4 : cpu_to_ibus(bm);
    m->width = R5_LAYER_W;
    m->height = R5_LAYER_H;
    m->req_width = R5_LAYER_W;

    /* transparent, plus a test pattern: a half-transparent red box at ML
     * screen 40,40 .. 240,120 (layer 192,70) and a white frame round 720x480 */
    uint32_t *px = (uint32_t *)bm;
    memset(bm, 0, R5_LAYER_W * R5_LAYER_H * 4);
    for (int y = 70; y < 150; y++)
        for (int x = 192; x < 392; x++)
            px[y * R5_LAYER_W + x] = 0x80ff0000;
    for (int x = 152; x < 872; x++)
    {
        px[30 * R5_LAYER_W + x] = 0xffffffff;
        px[509 * R5_LAYER_W + x] = 0xffffffff;
    }
    for (int y = 30; y < 510; y++)
    {
        px[y * R5_LAYER_W + 152] = 0xffffffff;
        px[y * R5_LAYER_W + 871] = 0xffffffff;
    }

    r5_own_marv = m;
    r5_layer_state[0] = 1;
    r5_layer_state[1] = (uint32_t)m;
    r5_layer_state[2] = (uint32_t)bm;
    r5_layer_state[3] = IBUS_DRAM_CH(m->ibus_addr);
    r5_layer_state[4] = IBUS_LO(m->ibus_addr);
    uint32_t s0 = (uint32_t)_pXCM + R5_SLOT_BASE;
    r5_layer_state[8]  = MEM(s0 + 4);
    r5_layer_state[9]  = MEM(s0 + 8);
    r5_layer_state[10] = MEM(s0 + 12);
    r5_layer_state[11] = (uint32_t)canon_marv;
    return (int)m;
}

int r5_layer_alloc()     { return layer_alloc(0); }
int r5_layer_alloc_ch2() { return layer_alloc(1); }

/* XOC handle [disp][xoc] (0 = none); its layer mask is at +4 */
uint32_t r5_layer_xoc_handle(int disp, int xoc)
{
    if (disp < 0 || disp > 2 || xoc < 0 || xoc > 3) return 0;
    return MEM(XOC_HANDLES + 16 * disp + 4 * xoc);
}

uint32_t r5_layer_xoc_mask(int disp, int xoc)
{
    uint32_t h = r5_layer_xoc_handle(disp, xoc);
    return h ? MEM(h + 4) : 0;
}

/* switch `slot` on in every existing XOC handle; returns how many */
int r5_layer_enable_all(int slot)
{
    int n = 0;
    take_semaphore(winsys_sem, 0);
    for (int d = 0; d < 3; d++)
        for (int x = 0; x < 4; x++)
            if (MEM(XOC_HANDLES + 16 * d + 4 * x))
            {
                XOC_SetLayerEnable(d, x, slot, 1);
                n++;
            }
    give_semaphore(winsys_sem);
    return n;
}

int r5_layer_attach(int slot)
{
    if (!r5_own_marv || slot < 2 || slot > 3) return -1;
    if (XCM_GetSourceSurface(_pXCM, slot)) return -2;      /* slot in use */

    uint32_t s0 = (uint32_t)_pXCM + R5_SLOT_BASE;
    uint16_t x = *(uint16_t *)(s0 + 4), y = *(uint16_t *)(s0 + 6);
    uint16_t w = *(uint16_t *)(s0 + 8), h = *(uint16_t *)(s0 + 10);

    r5_layer_state[5] = slot;
    /* as Canon's VMIX: XCM changes and XimrExe under winsys_sem */
    take_semaphore(winsys_sem, 0);
    r5_layer_state[6] = XCM_SetSourceSurface(_pXCM, slot, r5_own_marv);
    XCM_SetSourceArea(_pXCM, slot, x, y, w, h);
    XCM_SetLayerOffset(_pXCM, slot, 0, 0);
    XOC_SetLayerEnable(0, 0, slot, 1);
    /* SetSourceSurface only fills the slot table; the Ximr context gets the
     * layer when it is rebuilt (emulator: not in it before, in it after) */
    XCM_MakeContext(_pXCM);
    r5_layer_state[7] = XimrExe((void *)XIMR_CONTEXT);
    give_semaphore(winsys_sem);
    r5_layer_state[0] = 2;
    return r5_layer_state[6];
}

int r5_layer_use(int on)
{
    if (on)
    {
        if (r5_layer_state[0] < 2) return -1;
        rgb_vram_info = r5_own_marv;
        r5_layer_in_use = 1;
        r5_layer_state[0] = 3;
    }
    else
    {
        r5_layer_in_use = 0;
        if (canon_marv) rgb_vram_info = canon_marv;
        if (r5_layer_state[0] == 3) r5_layer_state[0] = 2;
    }
    extern uint32_t ml_refresh_display_needed;
    ml_refresh_display_needed = 1;
    return 0;
}

int r5_layer_detach(int slot)
{
    if (slot < 2 || slot > 3) return -1;
    r5_layer_use(0);
    take_semaphore(winsys_sem, 0);
    XOC_SetLayerEnable(0, 0, slot, 0);
    XCM_MakeContext(_pXCM);
    r5_layer_state[7] = XimrExe((void *)XIMR_CONTEXT);
    give_semaphore(winsys_sem);
    r5_layer_state[0] = 1;
    return 0;
}

#endif

#if defined(CONFIG_COMPOSITOR_DEDICATED_LAYER) && defined(CONFIG_COMPOSITOR_PLATFORM_MEMORY)
/*
 * Memory for ML's own layer (compositor.c, _compositor_create_layer()).
 *
 * R5_LAYER_IN_CANON_CH2 1: the lower half (rows 540..1079) of Canon's XCM
 * slot 0 buffer. Canon's layers are 2048x1080 on DRAM Ch2; the LCD shows only
 * rows 30..509, and the USB test (dx v15, 2026-12-01) put a layer there that
 * the display accepted (test bar shown, no Err 70). Unknown yet: whether
 * Canon draws into that half in some mode (it was not all zero): then switch
 * to 0 (ML's heap, DRAM Ch1, as on the R8).
 *
 * Returns the uncached CPU address and sets *ibus, or NULL for the default.
 */
#include "compositor.h"

extern void *_pXCM;
extern struct MARV *XCM_GetSourceSurface(void *pXCM, uint32_t layer_id);

void *compositor_platform_layer_memory(uint32_t size, uint64_t *ibus)
{
#if R5_LAYER_IN_CANON_CH2
    struct MARV *canon = XCM_GetSourceSurface(_pXCM, 0);
    if (!canon || canon->signature != 0x5652414D || canon->width != 2048 ||
        canon->height != 1080 || IBUS_DRAM_CH(canon->ibus_addr) != 2)
    {
        DryosDebugMsg(0, 15, "own layer: Canon slot 0 not as expected, using the heap");
        return NULL;
    }
    uint32_t half = 2048 * 540 * 4;
    if (size > half)
    {
        return NULL;
    }
    uint8_t *cpu = UNCACHEABLE(canon->bitmap_data + half);
    *ibus = canon->ibus_addr + half;
    bzero32(cpu, size);
    DryosDebugMsg(0, 15, "own layer in Canon's slot 0 lower half: %x, ibus %x:%08x",
                  cpu, IBUS_DRAM_CH(*ibus), IBUS_LO(*ibus));
    return cpu;
#else
    (void)size; (void)ibus;
    return NULL;
#endif
}
#endif

#if defined(CONFIG_COMPOSITOR_DEDICATED_LAYER) && defined(CONFIG_COMPOSITOR_HIDE_CANON_UNDER_MENU)
/* Overlay > Hide Canon LV info: bmp.c switches Canon's GUI layers off while ML's
 * LV overlays are shown (LiveView idle only). Saved in the config. */
#include "menu.h"
#include "config.h"

extern int hide_canon_lv_info;
static CONFIG_INT("lv.hide.canon.info", hide_canon_cfg, 1);

static MENU_SELECT_FUNC(hide_canon_toggle)
{
    hide_canon_cfg = !hide_canon_cfg;
    hide_canon_lv_info = hide_canon_cfg;
}

static struct menu_entry hide_canon_menu[] = {
    {
        .name   = "Hide Canon LV info",
        .priv   = &hide_canon_cfg,
        .max    = 1,
        .select = hide_canon_toggle,
        .help   = "While ML overlays are on in LiveView, hide Canon's info layer",
        .help2  = "(shutter, ISO, grid). Canon menus / Q always show. Rear LCD only.",
    },
};

static void hide_canon_init()
{
    menu_add("Overlay", hide_canon_menu, COUNT(hide_canon_menu));
}
INIT_FUNC("hide_canon_lv", hide_canon_init);

/* the saved setting is known only after ML loaded its config */
static void hide_canon_sync(void *unused)
{
    extern int ml_started;
    while (!ml_started) msleep(50);
    hide_canon_lv_info = hide_canon_cfg;
}
TASK_CREATE("hide_canon_sync", hide_canon_sync, 0, 0x1e, 0x400);
#endif

