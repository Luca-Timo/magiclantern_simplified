/**
 * R5 2.1.0, emulator builds only (CONFIG_QEMU): input from the button panel.
 *
 * qemu-eos (hw/eos/eos_ml_helpers.c) listens on TCP $EOS_HOSTCMD_PORT and hands
 * out one event per read of REG_HOST_INPUT 0xC0123440: (arg << 16) | code, or
 * 0xFFFFFFFF when there is none. This task polls it and posts the event the way
 * Canon's own button handlers do: GUI_PostButton(code, arg) (0xe08a5774), which
 * reaches GuiMainTask once Canon has permitted button events.
 * Codes >= 0x100 are panel commands handled here (ML menu open / close).
 * Panel: tools/qemu_panel.py; runner: docker/panel_run.sh.
 */

#include "dryos.h"
#include "menu.h"
#include "propvalues.h"
#include "gui.h"

#ifdef CONFIG_QEMU

#define REG_HOST_INPUT  0xC0123440
#define PANEL_ML_MENU_OPEN   0x100
#define PANEL_ML_MENU_CLOSE  0x101

extern void GUI_PostButton(int event, int arg);
extern int ml_started;

/* Canon's LiveView view (what INFO cycles on the camera, LV_OVERLAYS_MODE in
 * consts.h). ML draws overlays only in the clean view 3. Canon's INFO handler
 * does nothing in the emulated LiveView, so the emulator keeps the view here:
 * starts clean, INFO in LiveView (ML menu closed) cycles 0..3 */
static uint32_t qp_view = 3;

static void qpanel_task(void *unused)
{
    while (!ml_started) msleep(200);
    qprintf("[QPANEL] button panel input ready\n");
    TASK_LOOP
    {
        if (lv && LV_OVERLAYS_MODE != qp_view)
            LV_OVERLAYS_MODE = qp_view;
        uint32_t v = *(volatile uint32_t *)REG_HOST_INPUT;
        if (v == 0xFFFFFFFF)
        {
            msleep(20);
            continue;
        }
        int code = v & 0xFFFF, arg = v >> 16;
        if (code == PANEL_ML_MENU_OPEN)       gui_open_menu();
        else if (code == PANEL_ML_MENU_CLOSE) gui_stop_menu();
        else
        {
            if (code == BGMT_INFO && lv && !gui_menu_shown())
            {
                qp_view = (qp_view + 1) & 3;
                qprintf("[QPANEL] LiveView view %d%s\n", qp_view, qp_view == 3 ? " (clean: ML overlays)" : "");
            }
            GUI_PostButton(code, arg);
        }
        qprintf("[QPANEL] posted 0x%x arg %d\n", code, arg);
    }
}

TASK_CREATE("qpanel_task", qpanel_task, 0, 0x1c, 0x800);

#endif
