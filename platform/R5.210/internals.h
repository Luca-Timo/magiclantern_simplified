/**
 * Camera internals for EOS R5 2.1.0
 */

/** This camera has a DIGIC X chip */
#define CONFIG_DIGIC_X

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
