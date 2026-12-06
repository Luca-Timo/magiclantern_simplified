#define FEATURE_VRAM_RGBA

#define CONFIG_COMPOSITOR_XCM
// ML draws into its own XCM layer (slot 2) instead of Canon's GUI layer,
// so Canon's redraws no longer flash through / erase ML's screen.
// dx v5 set it up at boot and got Err 70 at every boot; dx v15..v17 tested
// it at runtime (USB, qemu): accepted on the camera with the layer on DRAM
// Ch2. Now created late (CONFIG_COMPOSITOR_LATE_SETUP, with a crash guard)
// and the Ximr context is rebuilt after attaching (see internals.h).
#define CONFIG_COMPOSITOR_DEDICATED_LAYER
#define CONFIG_COMPOSITOR_XCM_V2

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

// Crash log: Canon's assert (0xe0933d04) calls the handler at DRYOS_ASSERT_HANDLER
// (0x4000) as (msg, file, line), the classic layout; 0x4004 is a lock word on 2.1.0,
// not R8's second assert hook. Writes CRASHnn.LOG / ASSERTnn.LOG to the card.
#define CONFIG_CRASH_LOG
// Property writes: only the ones in property_whitelist.h prop_write_allow[]
// (shutter, aperture, ISO), see there.
#define CONFIG_PROP_REQUEST_CHANGE
// Expo menu: ISO / shutter / aperture through those writes (lens_set_raw*)
#define FEATURE_EXPO_ISO
#define FEATURE_EXPO_SHUTTER
#define FEATURE_EXPO_APERTURE

// Taking pictures: lens_take_picture uses the core of Canon's PTP remote release
// (R5_RemoteRelease, stubs.S; camera-tested from v56). No Bulb exposures yet.
#define FEATURE_HDR_BRACKETING
#define FEATURE_INTERVALOMETER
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
// cropmarks (Overlay > Cropmarks): 720x480 8-bit BMPs from ML/cropmks, drawn into
// ML's own layer like the other overlays. Thirds, ThirdsX, V916ph, V916mv added for R5.
#define FEATURE_CROPMARKS
// dots mode only (no display filters on DIGIC X); reads ML's LV copy (r5_lvbuf.c)
#define FEATURE_FOCUS_PEAK

// RAW LiveView: R5 values in consts.h (RAW_LV_*), not enabled until the camera
// test (tools/raw_lv_check.py) confirms the stream, address and pixel format.
//#define CONFIG_RAW_LIVEVIEW
#define FEATURE_SCREENSHOT
