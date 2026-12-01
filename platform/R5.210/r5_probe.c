/**
 * R5 2.1.0: IBus / memory probe (Debug > Don't click me!).
 *
 * Writes ML/LOGS/R5PROBE.TXT with what the next steps need and can't be
 * read from a RAM dump alone:
 *  - fixed + dynamic MEMIF windows (MMIO), MemiArbiter state and table
 *  - Canon's XCM GUI layers (address, IBus address = DRAM channel)
 *  - DRAM channel of each allocator ML could use for its own layer
 *  - Canon's LiveView image addresses (CurrentImgAddr struct)
 * and copies the LiveView images (DRAM Ch3) through a parked dynamic window
 * to ML/LOGS/LV_T0.422 and LV_T1.422 (1024x682 UYVY).
 *
 * The text file is rewritten after every section, so a crash in a later
 * step still leaves the earlier results on the card.
 */

#include "dryos.h"
#include "bmp.h"
#include "mem.h"
#include "ibus.h"
#include "version.h"
#include "menu.h"

#ifdef CONFIG_DIGIC_X

#define R5_MEMIF_BASE       0xd2144000
#define R5_DYNWIN_REGS      (R5_MEMIF_BASE + 0xb0)  /* win 12..15: target, range */
#define R5_MEMIARB_TABLE_P  0xe08e085c              /* ROM literal -> table (RAM) */
#define R5_MEMIARB_STRIDE   0x16f                   /* bytes per DRAM channel */
#define R5_MEMIARB_ENABLED  0x72f4                  /* checks active when != 0 */
#define R5_DISP_IMG_PTR     0x10644                 /* CurrentImgAddr struct ptr */
#define R5_XCM_PTR          0x1508f0
#define R5_DYNWIN_PID       5                       /* Canon's dynwin setter checks pid 5 */

#define LV_W 1024
#define LV_H 682

extern void *_malloc(size_t size);
extern void  _free(void *ptr);
extern void *_AllocateMemory(size_t size);
extern void  _FreeMemory(void *ptr);

static char probe_log[12288];
static int  probe_len = 0;

static void P(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(probe_log + probe_len, sizeof(probe_log) - probe_len, fmt, ap);
    va_end(ap);
    if (n > 0)
    {
        probe_len = MIN(probe_len + n, (int)sizeof(probe_log) - 1);
    }
}

static void probe_save(void)
{
    FILE *f = FIO_CreateFile("ML/LOGS/R5PROBE.TXT");
    if (f)
    {
        FIO_WriteFile(f, probe_log, probe_len);
        FIO_CloseFile(f);
    }
}

static void print_ibus(const char *what, void *cpu)
{
    uint64_t ibus = cpu ? cpu_to_ibus(cpu) : 0;
    /* Canon's vsnprintf has no '-' flag ("%-22s" printed "-22s"): pad by hand */
    char label[24];
    int n = snprintf(label, sizeof(label), "%s", what);
    while (n < 22) label[n++] = ' ';
    label[n] = 0;
    P("%s cpu %08x  ibus %x:%08x\n", label, (uint32_t)cpu,
      IBUS_DRAM_CH(ibus), IBUS_LO(ibus));
}

static int memiarb(int ch, int pid)
{
    const uint8_t *t = (const uint8_t *)MEM(R5_MEMIARB_TABLE_P);
    return t[(ch - 1) * R5_MEMIARB_STRIDE + pid];
}

static volatile uint32_t *dynwin(int win, int idx)
{
    return (volatile uint32_t *)(R5_DYNWIN_REGS + 8 * (win - 12) + 4 * idx);
}

/* copy one LV image (64-bit IBus address) through dynamic window `win` */
static int copy_ibus_image(int win, uint64_t ibus, uint32_t *dst, uint32_t bytes)
{
    uint32_t saved  = *dynwin(win, 0);
    uint32_t range  = *dynwin(win, 1);
    uint32_t base   = range & 0xFFFF0000;
    uint32_t size   = ((range & 0xFFFF) << 16) + 0x10000 - base;
    uint32_t offset = IBUS_LO(ibus) & 0xFFFFF;

    if (offset + bytes > size)
    {
        P("  window too small: size %x offset %x\n", size, offset);
        return -1;
    }

    *dynwin(win, 0) = (IBUS_LO(ibus) & ~0xFFFFFu) | IBUS_DRAM_CH(ibus);
    asm volatile ("dsb sy" ::: "memory");

    /* device memory: aligned 32-bit reads only */
    volatile uint32_t *src = (volatile uint32_t *)(base + offset);
    for (uint32_t i = 0; i < bytes / 4; i++)
    {
        dst[i] = src[i];
    }

    *dynwin(win, 0) = saved;
    asm volatile ("dsb sy" ::: "memory");
    return 0;
}

/*
 * Canon GUI capture: Canon's GUI is drawn by Zico into the XCM layers
 * (DRAM Ch2, CPU-readable). Closes the ML menu, then saves the visible area
 * of slots 0 and 1 (32-bit ARGB) every 5 s, 6 times, to ML/LOGS/GUIn_s.RAW,
 * so Canon screens can be switched in between. Nothing is drawn by ML
 * meanwhile (no NotifyBox), so the captures show only Canon's pixels.
 */
#define GUI_SHOTS     6
#define GUI_INTERVAL  5000

static void r5_gui_capture(void)
{
    gui_stop_menu();
    msleep(GUI_INTERVAL);

    uint32_t xcm = MEM(R5_XCM_PTR);
    if (!xcm)
    {
        return;
    }

    uint32_t *buf = fio_malloc(720 * 480 * 4);
    if (!buf)
    {
        return;
    }

    for (int shot = 0; shot < GUI_SHOTS; shot++)
    {
        for (int n = 0; n < 2; n++)
        {
            uint32_t s = xcm + 0x1700 + 0x24 * n;
            uint32_t m = MEM(s);
            if (!m || MEM(m) != 0x5652414D)
            {
                continue;
            }
            uint32_t *bmp = (uint32_t *)MEM(m + 4);
            int pitch = MEM(m + 0x1c);
            int x0 = *(uint16_t *)(s + 4), y0 = *(uint16_t *)(s + 6);
            int w  = MIN(*(uint16_t *)(s + 8), 720), h = MIN(*(uint16_t *)(s + 10), 480);
            for (int y = 0; y < h; y++)
            {
                memcpy(buf + y * w, bmp + (y0 + y) * pitch + x0, w * 4);
            }
            char name[32];
            snprintf(name, sizeof(name), "ML/LOGS/GUI%d_%d.RAW", n, shot);
            FILE *f = FIO_CreateFile(name);
            if (f)
            {
                FIO_WriteFile(f, buf, w * h * 4);
                FIO_CloseFile(f);
            }
        }
        msleep(GUI_INTERVAL);
    }
    free(buf);
}

void r5_probe(void)
{
    r5_gui_capture();
    probe_len = 0;
    NotifyBox(2000, "R5 probe...");
    P("R5 probe, ML %s\n\n", build_version);

    /* 1. MEMIF windows */
    P("[MEMIF fixed windows] (reg = bus 31..28 | DRAM ch)\n");
    for (int i = 0; i < MEMIF_WINDOW_COUNT; i++)
    {
        P("  cpu %X0000000: %08x\n", i, memif_window(i));
    }
    P("[MEMIF dynamic windows] target, range\n");
    for (int w = 12; w <= 15; w++)
    {
        P("  win %d: %08x %08x\n", w, *dynwin(w, 0), *dynwin(w, 1));
    }
    P("  Canon state @0x7300:\n");
    for (int w = 0; w < 4; w++)
    {
        uint32_t s = 0x7300 + w * 0x18;
        P("   %08x %08x %08x %08x %08x %08x\n",
          MEM(s), MEM(s + 4), MEM(s + 8), MEM(s + 12), MEM(s + 16), MEM(s + 20));
    }
    probe_save();

    /* 2. MemiArbiter */
    P("\n[MemiArbiter] enabled %d, table %08x (first byte %02x)\n",
      MEM(R5_MEMIARB_ENABLED), MEM(R5_MEMIARB_TABLE_P),
      *(uint8_t *)MEM(R5_MEMIARB_TABLE_P));
    static const int pids[] = { 0x5, 0x12, 0x15, 0x81, 0x120, 0x124, 0x125, 0x126, 0x127, 0x10a, 0x112 };
    for (int i = 0; i < COUNT(pids); i++)
    {
        P("  pid %3x: ch1 %d ch2 %d ch3 %d\n", pids[i],
          memiarb(1, pids[i]), memiarb(2, pids[i]), memiarb(3, pids[i]));
    }
    probe_save();

    /* 3. Canon's XCM layers */
    uint32_t xcm = MEM(R5_XCM_PTR);
    P("\n[XCM] ctx %08x\n", xcm);
    if (xcm)
    {
        for (int n = 0; n < 4; n++)
        {
            uint32_t s = xcm + 0x1700 + 0x24 * n;
            uint32_t m = MEM(s);
            P("  slot %d: MARV %08x area %d,%d %dx%d\n", n, m,
              *(uint16_t *)(s + 4), *(uint16_t *)(s + 6),
              *(uint16_t *)(s + 8), *(uint16_t *)(s + 10));
            if (m && MEM(m) == 0x5652414D)
            {
                P("    bitmap %08x ibus %x:%08x flags %08x %dx%d\n",
                  MEM(m + 4), MEM(m + 0x14), MEM(m + 0x10),
                  MEM(m + 0x18), MEM(m + 0x1c), MEM(m + 0x20));
                print_ibus("    bitmap (cpu_to_ibus)", (void *)MEM(m + 4));
            }
        }
        P("  +0x6d0 sig %08x bitmap %08x\n", MEM(xcm + 0x6d0), MEM(xcm + 0x6d4));
    }
    probe_save();

    /* 4. allocators */
    P("\n[allocators]\n");
    void *p;
    p = _malloc(64 * 1024);          print_ibus("_malloc 64K", p);          if (p) _free(p);
    p = _AllocateMemory(64 * 1024);  print_ibus("_AllocateMemory 64K", p);  if (p) _FreeMemory(p);
    p = _AllocateMemory(2400000);    print_ibus("_AllocateMemory 2.4M", p); if (p) _FreeMemory(p);
    probe_save();
    p = malloc(64 * 1024);           print_ibus("malloc (ML) 64K", p);      if (p) free(p);
    p = fio_malloc(2400000);         print_ibus("fio_malloc 2.4M", p);      if (p) free(p);
    probe_save();

    /* 5. LiveView image addresses */
    uint32_t d = MEM(R5_DISP_IMG_PTR);
    P("\n[CurrentImgAddr struct] %08x\n", d);
    static const int offs[] = { 0x130, 0x140, 0x120, 0x150, 0x160 };
    uint64_t img[5] = { 0 };
    if (d)
    {
        for (int t = 0; t < 5; t++)
        {
            img[t] = *(uint64_t *)(d + offs[t]);
            P("  type %d (+%x): %x:%08x\n", t, offs[t], IBUS_DRAM_CH(img[t]), IBUS_LO(img[t]));
        }
        P("  +1d0: %08x %08x %08x %08x %08x\n",
          MEM(d + 0x1d0), MEM(d + 0x1d4), MEM(d + 0x1d8), MEM(d + 0x1dc), MEM(d + 0x1e0));
    }
    probe_save();

    /* 6. LV images through a parked dynamic window */
    int win = 0;
    for (int w = 15; w >= 12; w--)
    {
        uint32_t t = *dynwin(w, 0);
        if ((t & 7) == 1 && (t & 0xFFF00000) >= 0xC0000000)
        {
            win = w;
            break;
        }
    }
    P("\n[LV copy] parked window %d, pid %d allowed on ch3: %d\n",
      win, R5_DYNWIN_PID, memiarb(3, R5_DYNWIN_PID));
    probe_save();

    uint32_t bytes = LV_W * LV_H * 2;
    uint32_t *buf = fio_malloc(bytes);
    if (win && buf && memiarb(3, R5_DYNWIN_PID) == 1)
    {
        for (int t = 0; t < 2; t++)
        {
            int ch = IBUS_DRAM_CH(img[t]);
            if (ch < 1 || ch > 3)
            {
                P("  type %d: no image\n", t);
                continue;
            }
            P("  type %d: copying %x:%08x ...\n", t, ch, IBUS_LO(img[t]));
            probe_save();
            if (copy_ibus_image(win, img[t], buf, bytes) == 0)
            {
                char name[32];
                snprintf(name, sizeof(name), "ML/LOGS/LV_T%d.422", t);
                FILE *f = FIO_CreateFile(name);
                if (f)
                {
                    FIO_WriteFile(f, buf, bytes);
                    FIO_CloseFile(f);
                }
                P("  type %d: saved, first words %08x %08x %08x %08x\n",
                  t, buf[0], buf[1], buf[2], buf[3]);
            }
        }
    }
    else
    {
        P("  skipped (window %d, buffer %08x)\n", win, (uint32_t)buf);
    }
    if (buf) free(buf);

    P("\ndone\n");
    probe_save();
    NotifyBox(3000, "R5 probe done: ML/LOGS/R5PROBE.TXT");
}

#endif /* CONFIG_DIGIC_X */
