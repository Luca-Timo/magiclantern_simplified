/**
 * Camera internals for EOS R5 2.1.0
 */

/** This camera has a DIGIC X chip */
#define CONFIG_DIGIC_X

/** LV image is copied from DRAM Ch3 (10-bit) to an 8-bit UYVY buffer by
 *  platform/R5.210/r5_lvbuf.c; vram.c uses that instead of a fixed buffer */
#define CONFIG_LV_YUV_FROM_IBUS

/** LiveViewApp_dialog stays NULL in LiveView on 2.1.0: liveview_display_idle()
 *  (zebra.c) relies on gui_state / CURRENT_GUI_MODE instead */
#define CONFIG_LV_NO_LIVEVIEWAPP_DIALOG

/** Own display layer (CONFIG_COMPOSITOR_DEDICATED_LAYER, features.h):
 *  - LATE_SETUP: created a few seconds after ML started, not when the refresh
 *    task starts; ML/SETTINGS/LAYER.TRY guards against a crash during setup
 *    (if it is still there at boot, the layer is skipped: delete it to retry).
 *  - REBUILD_CONTEXT: XCM_MakeContext() after attaching; XCM_SetSourceSurface()
 *    alone does not put the layer into the Ximr context (seen in qemu).
 *  - PLATFORM_MEMORY: layer memory from compositor_platform_layer_memory()
 *    (r5_layer.c). R5_LAYER_IN_CANON_CH2 1 = unused lower half of Canon's
 *    slot 0 buffer (DRAM Ch2, like Canon's layers; accepted on the camera),
 *    0 = ML's heap (DRAM Ch1, as the R8; dx v5 used that and got Err 70). */
#define CONFIG_COMPOSITOR_LATE_SETUP
#define CONFIG_COMPOSITOR_REBUILD_CONTEXT
#define CONFIG_COMPOSITOR_PLATFORM_MEMORY
#define R5_LAYER_IN_CANON_CH2       1

/** Hide Canon's GUI layers (XCM slots 0, 1) while ML's menu is shown in our own
 *  layer (bmp.c); XOC_HANDLE_00 = VMIX's XOC handle [disp 0][xoc 0] (consts.h) */
#define CONFIG_COMPOSITOR_HIDE_CANON_UNDER_MENU

/** EDMAC mem2mem (src/edmac-memcpy-dx.c), used by r5_lvbuf.c to copy the LV
 *  frame from DRAM Ch3; falls back to the CPU window copy on any error */
#define CONFIG_EDMAC_MEMCPY_DX

/* has LV (as on R6/R/RP). Without this ML's `lv` stays 0 on R5, so opening the
 * ML menu in LiveView requested Canon's MENU mode and froze the GUI (2.1.0 test). */
#define CONFIG_LIVEVIEW

/* Canon drops the LV dialog behind the ML menu (GUI mode 0xC048) after ~10 s,
 * which closes the ML menu. Re-request the mode every 2 s while it is open
 * (as on EOSM/6D/70D/...). Seen on R5 2.1.0 via R5DIAG: gm 0xc048 -> 0 at ~10 s. */
#define CONFIG_MENU_TIMEOUT_FIX
/* Each refresh makes Canon rebuild its LV screen (0xC048 is the normal LV
 * shooting-screen mode in 2.1.0), visible as flicker. Canon times out after
 * ~10 s, so refresh just before that instead of every 2 s. */
#define MENU_TIMEOUT_FIX_INTERVAL 8000
/* repaint the ML menu right after each refresh to cover Canon's redraw */
#define MENU_TIMEOUT_FIX_FLOOD

/** Digic 6 and up does not have bitmap font in ROM, try to load it from card **/
#define CONFIG_NO_BFNT

/** disable SRM for now
 * in current state SRM_AllocateMemoryResourceFor1stJob makes camera crash
 * even if just one buffer is requested.
 */
#define CONFIG_MEMORY_SRM_NOT_WORKING

#define CONFIG_MALLOC_STRUCT_V2

#define CONFIG_TASK_STRUCT_V2_SMP
#define CONFIG_TASK_ATTR_STRUCT_V5

/** RscMgr pools described by an IBus base: GetMemoryAddressOfMemoryChunk
 *  is implemented in exmem.c on top of GetIBusAddressOfMemoryChunk + src/ibus.h.
 *  Also gives exmem_ibus_alloc() the IBus address of ML's compositor layer. */
#define CONFIG_RSCMGR_IBUS

/** Photo / movie is switched by a button (M-Fn on the test camera), not the mode dial:
 * shooting_mode stays P / Tv / Av / M; PROP_LV_MOVIE_SELECT is 1 in photo, 2 in movie
 * (USB, v65). is_movie_mode() uses that instead of SHOOTMODE_MOVIE. */
#define CONFIG_NO_DEDICATED_MOVIE_MODE

/** Property spy (src/debug.c, Debug menu, tools/prop_spy.py): research tool, passive
 * until started (48 KB ring buffer). Off by default; uncomment for research builds. */
//#define CONFIG_R5_PROP_SPY
