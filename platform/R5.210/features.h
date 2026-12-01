#define FEATURE_VRAM_RGBA

#define CONFIG_COMPOSITOR_XCM
// ML draws into its own XCM layer (slot 2) instead of Canon's GUI layer,
// so Canon's redraws no longer flash through / erase ML's screen.
// DISABLED: dx v5 (with it) gave Err 70 right at boot. Suspect: R5's MemiArbiter
// (table 0x137e4, 0x16f bytes per DRAM channel) does not allow the display to
// read ML's layer on the DRAM channel _malloc gave it (R8's XIMR_PID 0x12 is not
// registered on any channel on R5). Needs a DRAM Ch2 buffer, as Canon's layers.
//#define CONFIG_COMPOSITOR_DEDICATED_LAYER
//#define CONFIG_COMPOSITOR_XCM_V2

// Don't Click Me menu looks to be intended as a place
// for devs to put custom code in debug.c run_test(),
// and allowing triggering from a menu context.
#define FEATURE_DONT_CLICK_ME

#define FEATURE_SHOW_SHUTTER_COUNT

// working but incomplete, some allocators don't report
// anything yet as they're faked / not yet found
#define FEATURE_SHOW_FREE_MEMORY

#define CONFIG_TSKMON
#define FEATURE_SHOW_TASKS
#define FEATURE_SHOW_CPU_USAGE
#define FEATURE_SHOW_GUI_EVENTS

#undef CONFIG_CRASH_LOG
#undef CONFIG_PROP_REQUEST_CHANGE
#undef CONFIG_AUTOBACKUP_ROM

// 2.1.0 port: on-camera Debug > Bootflag settings (calls Enable/DisableBootDisk eventprocs via call()).
// Gives a clean way to remove the boot flag again from inside ML.
#define FEATURE_BOOTFLAG_MENU

// LiveView overlays. LV YUV buffer: the display input of XCM, see
// YUV422_LV_BUFFER_DISPLAY_ADDR in consts.h. First DIGIC X test.
#define FEATURE_GLOBAL_DRAW
#define FEATURE_ZEBRA
#define FEATURE_HISTOGRAM
#define FEATURE_WAVEFORM
#define FEATURE_VECTORSCOPE
#define FEATURE_FALSE_COLOR
#define FEATURE_SCREENSHOT
