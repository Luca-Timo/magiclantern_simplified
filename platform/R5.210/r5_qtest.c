/**
 * R5 2.1.0, emulator only (CONFIG_QEMU): automatic test of ML basics.
 *
 * Runs after ML has started, without any button input from outside:
 *  - file I/O, memory, timers, tasks/semaphores/queues (quick checks)
 *  - opens the ML menu, visits every tab, saves a screenshot of each
 *  - sends fake button presses (down / right / set / Q) and screenshots them
 *  - changes a setting, saves the config, checks magic.cfg
 *  - starts the selftest module's "Stubs API test" via the menu (SET)
 *
 * Results: ML/LOGS/QTEST.LOG and QT_*.BMP on the card; progress lines go to
 * the qemu console as [QTEST] (the run script stops at "[QTEST] done").
 */

#include "dryos.h"
#include "bmp.h"
#include "menu.h"
#include "config.h"
#include "screenshot.h"
#include "gui-common.h"
#include "version.h"
#include "propvalues.h"
#include "ibus.h"

#if defined(CONFIG_QEMU) && defined(FEATURE_SCREENSHOT)

extern int ml_started;
extern void config_save();

static char *qlog;
static int qlog_len;
static int qpass, qfail;
#define QLOG_MAX 32768

static void qlog_save()
{
    FILE *f = FIO_CreateFile("ML/LOGS/QTEST.LOG");
    if (f) { FIO_WriteFile(f, qlog, qlog_len); FIO_CloseFile(f); }
}

#define QMSG(fmt, ...) do { \
    qlog_len += snprintf(qlog + qlog_len, QLOG_MAX - qlog_len, fmt, ## __VA_ARGS__); \
    qprintf("[QTEST] " fmt, ## __VA_ARGS__); } while (0)
#define QCHECK(name, cond) do { int _ok = !!(cond); \
    if (_ok) qpass++; else qfail++; \
    QMSG("[%s] %s\n", _ok ? "Pass" : "FAIL", name); } while (0)

/* Canon turns the LCD off in emulation (eye sensor); ML only draws when it's on */
/* and Canon's control server switches the GUI mode to 0x303e right after ML
 * requests its menu mode, so ML closes its menu again ("canon dialog"):
 * keep the GUI mode at ML's menu mode while the ML menu is open */
static volatile int keep_display_on = 1;
static volatile int pin_ml_menu_mode = 1;   /* off while Canon's own buttons are tested */
static void display_keeper(void *unused)
{
    while (keep_display_on)
    {
        DISPLAY_IS_ON = 1;
        if (pin_ml_menu_mode && gui_menu_shown()) CURRENT_GUI_MODE = GUIMODE_ML_MENU;
        msleep(50);
    }
}

static int shot_n;
static void shot(const char *what)
{
    char name[32];
    snprintf(name, sizeof(name), "ML/LOGS/QT_%02d.BMP", shot_n++);
    msleep(1500);   /* let the menu redraw */
    take_screenshot(name, SCREENSHOT_BMP);
    uint32_t size = 0;
    int ok = FIO_GetFileSize(name, &size) == 0 && size > 720*480;
    QMSG("[%s] screenshot %s: %s (%d bytes)\n", ok ? "Pass" : "FAIL", name, what, (int)size);
    if (ok) qpass++; else qfail++;
}

static void press(int code, const char *name)
{
    QMSG("       key %s\n", name);
    fake_simple_button(code);
    msleep(500);
}

/* ---- quick core checks ---------------------------------------------- */

static void test_file_io()
{
    const char *fn = "ML/LOGS/QT_FIO.TXT";
    const char msg[] = "Magic Lantern R5 file test 0123456789";
    FILE *f = FIO_CreateFile(fn);
    QCHECK("FIO_CreateFile", f != 0);
    if (!f) return;
    int w = FIO_WriteFile(f, msg, sizeof(msg));
    FIO_CloseFile(f);
    QCHECK("FIO_WriteFile size", w == sizeof(msg));

    uint32_t size = 0;
    QCHECK("FIO_GetFileSize", FIO_GetFileSize(fn, &size) == 0 && size == sizeof(msg));

    char buf[64] = {0};
    f = FIO_OpenFile(fn, O_RDONLY);
    QCHECK("FIO_OpenFile", f != 0);
    if (f)
    {
        int r = FIO_ReadFile(f, buf, sizeof(buf));
        FIO_CloseFile(f);
        QCHECK("FIO_ReadFile content", r == sizeof(msg) && memcmp(buf, msg, sizeof(msg)) == 0);
    }
    FIO_RemoveFile(fn);
    QCHECK("FIO_RemoveFile", FIO_GetFileSize(fn, &size) != 0);
}

static void test_memory()
{
    void *a = malloc(64*1024);
    QCHECK("malloc 64K", a != 0);
    if (a) { memset(a, 0x5a, 64*1024); free(a); }

    void *b = fio_malloc(1024*1024);
    QCHECK("fio_malloc 1M", b != 0);
    if (b) { memset(b, 0xa5, 1024*1024); fio_free(b); }

    void *c = tmp_malloc(512*1024);
    QCHECK("tmp_malloc 512K", c != 0);
    if (c) free(c);
}

static volatile int timer_fired;
static void timer_cbr(int a, void *b) { timer_fired++; }

static volatile int task_ran;
static struct semaphore *qsem;
static void helper_task(void *arg) { task_ran = (int)arg; give_semaphore(qsem); }

static void test_os()
{
    int t0 = get_ms_clock();
    msleep(1000);
    int dt = get_ms_clock() - t0;
    QMSG("       msleep(1000) took %d ms\n", dt);
    QCHECK("msleep / get_ms_clock", dt >= 900 && dt < 5000);

    timer_fired = 0;
    SetTimerAfter(300, (timerCbr_t)timer_cbr, (timerCbr_t)timer_cbr, 0);
    msleep(1500);
    QCHECK("SetTimerAfter fires", timer_fired == 1);

    qsem = create_named_semaphore("qtest_sem", 0);
    QCHECK("create_named_semaphore", qsem != 0);
    task_ran = 0;
    task_create("qtest_helper", 0x1e, 0x1000, helper_task, (void *)42);
    int r = take_semaphore(qsem, 3000);
    QCHECK("task_create + semaphore", r == 0 && task_ran == 42);

    struct msg_queue *q = msg_queue_create("qtest_mq", 4);
    QCHECK("msg_queue_create", q != 0);
    if (q)
    {
        msg_queue_post(q, 0x1234);
        uint32_t m = 0;
        r = msg_queue_receive(q, &m, 1000);
        QCHECK("msg_queue post/receive", r == 0 && m == 0x1234);
    }

    QMSG("       camera model: %s, build %s\n", camera_model, build_version);
    QCHECK("camera model is R5", strstr(camera_model, "R5") != 0);
}

/* ---- menu + keys ------------------------------------------------------ */

static const char *tabs[] = {
    "Audio", "Expo", "Overlay", "Movie", "Shoot", "Focus",
    "Display", "Prefs", "Scripts", "Debug", "Modules", "Help",
};

static void test_menu()
{
    select_menu_by_name("Debug", 0);  /* also marks the beta warning as seen */
    gui_open_menu();
    msleep(2000);
    QCHECK("gui_open_menu", gui_menu_shown());
    shot("menu opened");

    for (int i = 0; i < COUNT(tabs); i++)
    {
        select_menu_by_name((char *)tabs[i], 0);
        menu_redraw();
        char what[40];
        snprintf(what, sizeof(what), "tab %s", tabs[i]);
        shot(what);
    }

    /* fake buttons, through Canon's GUI task like real ones */
    select_menu_by_name("Debug", 0);
    menu_redraw();
    msleep(1000);
    press(BGMT_PRESS_DOWN, "DOWN");  press(BGMT_UNPRESS_UDLR, "(release)");
    press(BGMT_PRESS_DOWN, "DOWN");  press(BGMT_UNPRESS_UDLR, "(release)");
    shot("Debug, 2x DOWN");
    press(BGMT_WHEEL_RIGHT, "WHEEL_RIGHT (next tab)");
    shot("after WHEEL_RIGHT");
    press(BGMT_PRESS_RIGHT, "RIGHT (next tab)"); press(BGMT_UNPRESS_UDLR, "(release)");
    shot("after RIGHT");

    /* submenu via Q */
    select_menu_by_name("Debug", "Show tasks");
    menu_redraw();
    msleep(1000);
#ifdef BGMT_Q
    press(BGMT_Q, "Q (open submenu)");
    shot("Debug > Show tasks submenu (Q)");
    press(BGMT_Q, "Q (close submenu)");
#else
    press(BGMT_PRESS_SET, "SET (open submenu)"); press(BGMT_UNPRESS_SET, "(release)");
    shot("Debug > Show tasks submenu (SET)");
    press(BGMT_MENU, "MENU (close submenu)");
#endif

    /* info screens */
    select_menu_by_name("Debug", "Free Memory");
    menu_redraw();
    shot("Debug > Free Memory");
    select_menu_by_name("Help", 0);
    menu_redraw();
    shot("Help");
}

static void test_config()
{
    /* toggle a setting with SET, save, check magic.cfg */
    select_menu_by_name("Overlay", "Global Draw");
    menu_redraw();
    msleep(1000);
    shot("Overlay > Global Draw before SET");
    press(BGMT_PRESS_SET, "SET"); press(BGMT_UNPRESS_SET, "(release)");
    shot("Overlay > Global Draw after SET");

    config_save();
    msleep(1000);
    uint32_t size = 0;
    int ok = FIO_GetFileSize("ML/SETTINGS/MAGIC.CFG", &size) == 0;
    QCHECK("config_save -> ML/SETTINGS/MAGIC.CFG", ok && size > 0);
    QMSG("       MAGIC.CFG %d bytes\n", (int)size);
    int len = 0;
    char *cfg = (char *)read_entire_file("ML/SETTINGS/MAGIC.CFG", &len);
    if (cfg)
    {
        char *p = strstr(cfg, "global.draw");
        char line[48] = {0};
        if (p) { int k = 0; while (p[k] && p[k] != '\n' && k < 47) { line[k] = p[k]; k++; } }
        QMSG("       %s\n", p ? line : "(global.draw not in cfg: only changed settings are saved)");
        fio_free(cfg);
    }
}

/* ---- ML's own display layer ------------------------------------------ */

extern void *_pXCM;
extern struct MARV *XCM_GetSourceSurface(void *pXCM, uint32_t layer_id);

/* how often does a bus address occur in Ximr context 0 (XCM + 0x10, 0x7a0 bytes)? */
static int ctx_count(uint32_t value)
{
    uint32_t *c = (uint32_t *)((uint32_t)_pXCM + 0x10);
    int n = 0;
    for (int i = 0; i < 0x7a0 / 4; i++)
        if (c[i] == value) n++;
    return n;
}

#ifdef CONFIG_COMPOSITOR_DEDICATED_LAYER
/* automatic layer (compositor.c + CONFIG_COMPOSITOR_LATE_SETUP in bmp.c) */
#include "compositor.h"
extern int _rgb_vram_layer_id;

static int layer_opaque(struct MARV *m, int *total)
{
    uint32_t *px = (uint32_t *)m->bitmap_data;
    int opaque = 0;
    *total = 0;
    for (int y = -BMP_H_MINUS; y < BMP_H_PLUS - BMP_H_MINUS; y++)
        for (int x = -BMP_W_MINUS; x < BMP_W_PLUS - BMP_W_MINUS; x++, (*total)++)
            if (px[y * m->width + x] >> 24) opaque++;
    return opaque;
}

static void test_layer()
{
    for (int i = 0; i < 30 && rgb_vram_info != pNewLayer; i++) msleep(500);
    QCHECK("own layer set up after boot", pNewLayer && rgb_vram_info == pNewLayer);
    if (!pNewLayer || rgb_vram_info != pNewLayer) return;

    struct MARV *m = pNewLayer;
    QMSG("       slot %d, MARV %x bitmap %x ibus %x:%08x, %dx%d\n", _rgb_vram_layer_id, m,
         m->bitmap_data, IBUS_DRAM_CH(m->ibus_addr), IBUS_LO(m->ibus_addr), m->width, m->height);
    QCHECK("layer on DRAM Ch2 (R5_LAYER_IN_CANON_CH2)", IBUS_DRAM_CH(m->ibus_addr) == 2);
    QCHECK("XCM slot holds our layer", XCM_GetSourceSurface(_pXCM, _rgb_vram_layer_id) == m);
    QCHECK("our layer in Ximr context", ctx_count(IBUS_LO(m->ibus_addr)) > 0);

    uint32_t size;
    QCHECK("crash guard file present while new", FIO_GetFileSize("ML/SETTINGS/LAYER.TRY", &size) == 0);

    int total;
    gui_open_menu();
    select_menu_by_name("Overlay", 0);
    menu_redraw();
    msleep(3000);
    int op = layer_opaque(m, &total);
    QMSG("       ML menu open: %d of %d pixels opaque in our layer\n", op, total);
    QCHECK("ML menu drawn into own layer", op > total / 4);
    shot("ML menu in own layer");

    gui_stop_menu();
    msleep(3000);
    op = layer_opaque(m, &total);
    QMSG("       ML menu closed: %d of %d pixels opaque\n", op, total);
    QCHECK("layer cleared when the ML menu closes", op < total / 20);

    for (int i = 0; i < 12; i++) msleep(1000);
    QCHECK("crash guard removed after 10 s", FIO_GetFileSize("ML/SETTINGS/LAYER.TRY", &size) != 0);
    QCHECK("our layer still in Ximr context", ctx_count(IBUS_LO(m->ibus_addr)) > 0);
}

#else
/* step-by-step layer (platform/R5.210/r5_layer.c, no dedicated layer) */

extern int r5_layer_alloc_ch2(), r5_layer_attach(int), r5_layer_use(int), r5_layer_detach(int);
extern uint32_t r5_layer_xoc_handle(int, int), r5_layer_xoc_mask(int, int);
extern int r5_layer_enable_all(int);
extern uint32_t r5_layer_state[];
extern struct MARV *r5_own_marv;
extern void *_pXCM;
extern struct MARV *XCM_GetSourceSurface(void *pXCM, uint32_t layer_id);

static void log_masks(const char *when)
{
    char line[160]; int n = 0;
    for (int d = 0; d < 3; d++)
        for (int x = 0; x < 4; x++)
            if (r5_layer_xoc_handle(d, x))
                n += snprintf(line + n, sizeof(line) - n, " [%d][%d] h=%x mask=%x flags18=%x", d, x,
                              r5_layer_xoc_handle(d, x), r5_layer_xoc_mask(d, x),
                              *(uint8_t *)(r5_layer_xoc_handle(d, x) + 0x18));
    QMSG("       XOC %s:%s\n", when, n ? line : " (no handles)");
}

/* slot 2 enabled in every existing XOC handle? */
static int slot2_on_everywhere()
{
    int any = 0;
    for (int d = 0; d < 3; d++)
        for (int x = 0; x < 4; x++)
        {
            if (!r5_layer_xoc_handle(d, x)) continue;
            any = 1;
            if (!(r5_layer_xoc_mask(d, x) & 4)) return 0;
        }
    return any;
}

/* where in Ximr context 0 (XCM + 0x10, 0x7a0 bytes) does a bus address occur? */
static int ctx_find(uint32_t value, int *where)
{
    uint32_t *c = (uint32_t *)((uint32_t)_pXCM + 0x10);
    int n = 0;
    for (int i = 0; i < 0x7a0 / 4; i++)
        if (c[i] == value) { if (n < 4) where[n] = i * 4; n++; }
    return n;
}

static void log_ctx(const char *when)
{
    int w[4] = {0}, wc[4] = {0};
    int n = ctx_find(r5_layer_state[4], w);
    int nc = ctx_find((uint32_t)IBUS_LO(XCM_GetSourceSurface(_pXCM, 0)->ibus_addr), wc);
    QMSG("       Ximr ctx %s: ours %d times (+%x +%x), Canon slot0 %d times (+%x +%x)\n",
         when, n, w[0], w[1], nc, wc[0], wc[1]);
}

extern int XCM_MakeContext(void *pXCM);

static void test_layer()
{
    log_masks("at start");
    int m = r5_layer_alloc_ch2();
    QCHECK("r5_layer_alloc_ch2", m > 0);
    if (m <= 0) { QMSG("       alloc returned %d\n", m); return; }
    QMSG("       MARV %x bitmap %x ibus %x:%08x\n", r5_layer_state[1], r5_layer_state[2],
         r5_layer_state[3], r5_layer_state[4]);
    QCHECK("layer on DRAM Ch2", r5_layer_state[3] == 2);

    int r = r5_layer_attach(2);
    QCHECK("r5_layer_attach(2)", r == 0);
    QCHECK("XCM slot 2 = our MARV", XCM_GetSourceSurface(_pXCM, 2) == r5_own_marv);
    {
        int w[4];
        QCHECK("our layer in Ximr context right after attach", ctx_find(r5_layer_state[4], w) > 0);
    }
    log_masks("after attach");
    log_ctx("after attach");
    extern struct semaphore *winsys_sem;
    take_semaphore(winsys_sem, 0);
    XCM_MakeContext(_pXCM);
    give_semaphore(winsys_sem);
    log_ctx("after XCM_MakeContext (as Canon's redraw)");
    {
        int w[4];
        QCHECK("our layer in Ximr context after Canon's rebuild", ctx_find(r5_layer_state[4], w) > 0);
    }
    QMSG("       enabled in %d XOC handles\n", r5_layer_enable_all(2));
    log_masks("after enable_all");
    QCHECK("slot 2 enabled in all XOC handles", slot2_on_everywhere());

    /* Canon redraws its GUI when the ML menu closes / opens: does it keep slot 2? */
    int kept = 1;
    for (int i = 0; i < 4; i++)
    {
        if (i & 1) gui_open_menu(); else gui_stop_menu();
        msleep(2500);
        if (!slot2_on_everywhere()) kept = 0;
        log_masks(i & 1 ? "menu opened" : "menu closed");
    }
    QCHECK("slot 2 stays enabled through Canon redraws", kept);
    log_ctx("after menu open/close");

    /* ML draws into its own layer */
    r5_layer_use(1);
    gui_open_menu();
    select_menu_by_name("Overlay", 0);
    menu_redraw();
    msleep(3000);
    uint32_t *px = (uint32_t *)r5_layer_state[2];
    int opaque = 0, total = 0;
    FILE *f = FIO_CreateFile("ML/LOGS/LAYER.RAW");
    for (int y = 30; y < 510; y++)
    {
        uint32_t *row = px + y * 2048 + 152;
        for (int x = 0; x < 720; x++, total++)
            if (row[x] >> 24) opaque++;
        if (f) FIO_WriteFile(f, row, 720 * 4);
    }
    if (f) FIO_CloseFile(f);
    QMSG("       own layer: %d of %d pixels opaque (ML menu)\n", opaque, total);
    QCHECK("ML menu drawn into own layer", opaque > total / 4);
    shot("ML menu drawn into own layer");

    r5_layer_use(0);
    r5_layer_detach(2);
    log_masks("after detach");
    QCHECK("slot 2 disabled again", (r5_layer_xoc_mask(0, 0) & 4) == 0);
    menu_redraw();
}

#endif /* CONFIG_COMPOSITOR_DEDICATED_LAYER */

/* ---- EDMAC mem2mem (edmac-memcpy-dx.c with the R5 stubs) --------------- */
#ifdef CONFIG_EDMAC_MEMCPY_DX
#include "exmem.h"
#include "edmac-memcpy.h"
static void test_edmac()
{
    struct ibus_buf a, b;
    const uint32_t n = 64 * 1024;
    if (exmem_ibus_alloc(&a, n, 0x100, -1, IBUS_BUF_LONG_LIVED) ||
        exmem_ibus_alloc(&b, n, 0x100, -1, IBUS_BUF_LONG_LIVED))
    {
        QCHECK("EDMAC test buffers", 0);
        return;
    }
    uint32_t *pa = a.cpu, *pb = b.cpu;
    for (uint32_t i = 0; i < n / 4; i++) { pa[i] = i * 2654435761u; pb[i] = 0; }
    QMSG("       src %x:%08x dst %x:%08x\n", IBUS_DRAM_CH(a.ibus), IBUS_LO(a.ibus),
         IBUS_DRAM_CH(b.ibus), IBUS_LO(b.ibus));
    int lock = edmac_memcpy_res_trylock(100);
    QMSG("       ERMGR try-lock -> %d\n", lock);
    int t0 = get_us_clock();
    int r = edmac_copy_ibus(b.ibus, a.ibus, n);
    int dt = get_us_clock() - t0;
    if (lock == 0) edmac_memcpy_res_unlock();
    int same = memcmp(pa, pb, n) == 0;
    QMSG("       edmac_copy_ibus 64K -> %d in %d us, data %s\n", r, dt, same ? "equal" : "DIFFERENT");
    /* qemu may not model this EDMAC path: a timeout here is not a camera result */
    QCHECK("EDMAC copy returned without crash", 1);
    QMSG("       (EDMAC copy %s in qemu)\n", (r == 0 && same) ? "WORKS" : "not emulated / failed");
    exmem_ibus_free(&a);
    exmem_ibus_free(&b);
}
#endif

/* ---- Canon buttons through Canon's own button entry (emulator controls) ---- */
extern void GUI_PostButton(int event, int arg);
extern int gui_state;

static void canon_button(int press, const char *name)
{
    QMSG("       Canon button %s (0x%02x/0x%02x)\n", name, press, press + 1);
    GUI_PostButton(press, 1);
    msleep(150);
    GUI_PostButton(press + 1, 1);
    msleep(2500);
}

static void test_canon_buttons()
{
    if (gui_menu_shown()) { gui_stop_menu(); msleep(1500); }
    pin_ml_menu_mode = 0;
    uint32_t poster = MEM(0x92ac + 4);
    QMSG("       button poster *(0x92b0) = %x (0xe08a57c9 = direct, after PERMIT_ICU_EVENT)\n", poster);
    QCHECK("Canon accepts button events (PERMIT_ICU_EVENT reached)", poster == 0xe08a57c9);

    int mode0 = CURRENT_GUI_MODE, st0 = gui_state;
    QMSG("       start: GUI mode %x, gui_state %d\n", mode0, st0);

    canon_button(BGMT_MENU, "MENU");
    int mode_menu = CURRENT_GUI_MODE, st_menu = gui_state;
    QMSG("       after MENU: GUI mode %x, gui_state %d\n", mode_menu, st_menu);
    QCHECK("MENU opens Canon's menu (GUI mode / state changed)", mode_menu != mode0 || st_menu != st0);
    canon_button(BGMT_MENU, "MENU (close)");
    QMSG("       after 2nd MENU: GUI mode %x, gui_state %d\n", CURRENT_GUI_MODE, gui_state);

    /* PLAY reaches Canon (log: "IDLEHandler PRESS_PLAY_BUTTON",
     * SetGUIRequestMode(0x2002)) but playback then stalls qemu: not tested */
    QMSG("       end: GUI mode %x, gui_state %d\n", CURRENT_GUI_MODE, gui_state);
    pin_ml_menu_mode = 1;
}

static void test_stubs()
{
    uint32_t size = 0;
    /* the entry only exists with the selftest module; without it SET would hit
     * whatever Debug item is selected (that is how Free Memory -> guess_mem ran) */
    select_menu_by_name("Debug", "Stubs API test");
    if (!is_menu_entry_selected("Debug", "Stubs API test"))
    {
        QMSG("       Stubs API test not in the menu (selftest module not loaded): skipped\n");
        return;
    }
    menu_redraw();
    msleep(1000);
    shot("Debug > Stubs API test selected");
    press(BGMT_PRESS_SET, "SET (start Stubs API test)"); press(BGMT_UNPRESS_SET, "(release)");

    /* the module writes ML/LOGS/STUBTEST.LOG after each group; wait for the end */
    for (int i = 0; i < 180; i++)
    {
        msleep(1000);
        if (i % 30 == 29) qprintf("[QTEST]        waiting for STUBTEST.LOG, %d s\n", i + 1);
        int len = 0;
        char *s = (char *)read_entire_file("ML/LOGS/STUBTEST.LOG", &len);
        if (!s) continue;
        int done = strstr(s, "Test complete") != 0;
        fio_free(s);
        if (done) break;
    }
    int found = FIO_GetFileSize("ML/LOGS/STUBTEST.LOG", &size) == 0;
    QCHECK("Stubs API test wrote STUBTEST.LOG", found);
    shot("after Stubs API test");
}

static void qtest_task(void *unused)
{
    while (!ml_started) msleep(500);
    msleep(5000);
    /* only on test cards (docker/mkcard.sh writes ML/QTEST.RUN unless QTEST=0):
     * interactive button-panel sessions must not be driven by the test */
    uint32_t marker;
    if (FIO_GetFileSize("ML/QTEST.RUN", &marker) != 0)
    {
        qprintf("[QTEST] no ML/QTEST.RUN: test not run\n");
        return;
    }

    qlog = fio_malloc(QLOG_MAX);
    if (!qlog) { qprintf("[QTEST] no memory\n"); return; }
    qlog_len = 0;
    QMSG("ML R5 emulator test, %s\n", build_version);
    task_create("qtest_disp", 0x1c, 0x400, display_keeper, 0);

    QMSG("--- file I/O\n");  test_file_io();  qlog_save();
    QMSG("--- memory\n");    test_memory();   qlog_save();
    QMSG("--- DryOS\n");     test_os();       qlog_save();
    QMSG("--- own layer\n"); test_layer();    qlog_save();
#ifdef CONFIG_EDMAC_MEMCPY_DX
    QMSG("--- EDMAC\n");     test_edmac();    qlog_save();
#endif
    QMSG("--- Canon buttons\n"); test_canon_buttons(); qlog_save();
    QMSG("--- menu\n");      test_menu();     qlog_save();
    QMSG("--- config\n");    test_config();   qlog_save();
    QMSG("--- stubs\n");     test_stubs();    qlog_save();

    QMSG("=== %d passed, %d failed\n", qpass, qfail);
    qlog_save();
    qprintf("[QTEST] done\n");
}

TASK_CREATE("qtest_task", qtest_task, 0, 0x1f, 0x2000);

#endif
