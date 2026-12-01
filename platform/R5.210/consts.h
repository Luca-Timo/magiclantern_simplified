/*
 *  EOS R5 2.1.0 consts (ported from 1.5.2; see tools/r5_210/verified.tsv for evidence)
 */

#define CARD_LED_ADDRESS            0xD22392B8   /* assume the same as R6 */
#define LEDON                       0x24D0002
#define LEDOFF                      0x24C0003

#define BR_DCACHE_CLN_1     0xe0100058   /* first call to dcache_clean, before cstart */
#define BR_ICACHE_INV_1     0xe0100062   /* first call to icache_invalidate, before cstart */
#define BR_DCACHE_CLN_2     0xe010008e   /* second call to dcache_clean, before cstart */
#define BR_ICACHE_INV_2     0xe0100098   /* second call to icache_invalidate, before cstart */
#define BR_BR_CSTART        0xe01000ae   // indirect branch to cstart; the first branch is
                                         // absolute to original, we must patch
#define BR_BZERO32          0xe0100138   /* called from cstart */
#define BR_CREATE_ITASK     0xe010019a   /* called from cstart */

// from dryos bootloader to init_task + a little bit of overhead just in case
#define FIRMWARE_ENTRY_LEN 0x1000

/* "Malloc Information" */
#define MALLOC_STRUCT_ADDR 0x100540 // 2.1.0: heap struct used by malloc_info helper 0xe037e944 (lit @e037e9b4), V2 layout
//#define MALLOC_FREE_MEMORY (MEM(MALLOC_STRUCT + 8) - MEM(MALLOC_STRUCT + 0x1C)) // "Total Size" - "Allocated Size"

/* high confidence */
#define DRYOS_ASSERT_HANDLER        0x4000               //from debug_asset function, hard to miss

#define CURRENT_GUI_MODE            (*(int*)0x8F28) // 2.1.0: SetGUIRequestMode compares param with [0x8eb8+0x70]      // see SetGUIRequestMode, Compared with param 1 before write to 0x8708

/**
// new GUI MODE numering scheme!
 */
#define GUIMODE_PLAY 0x2002
#define GUIMODE_MENU 0x2003
#define GUIMODE_ML_MENU (lv ? 0xC048 : GUIMODE_MENU)
//#define GUIMODE_ML_MENU (RECORDING ? 0 : lv ? 0x68 : GUIMODE_MENU)

#define CANON_SHUTTER_RATING 500000 // Yes, that is official

#define DISPLAY_IS_ON               (*(int *)0x10b88) // 2.1.0: DisplayTurnOffOn setter @e0753580 stores to 0x10ad4+0xb4     //search for "DispOperator_PropertyMasterSetDisplayTurnOffOn (%d)"

#define GMT_FUNCTABLE               0xe0d49ef0 // 2.1.0: gui_main_task copies 7 entries from lit @e04a5444           //from gui_main_task
#define GMT_NFUNCS                  0x7                  //size of table above

#define LVAE_STRUCT                 0x1293ac // 2.1.0: base used by lvae_set* eventproc handlers (lit @e0742d5c); field offsets verified unchanged             // First value written in 0xe12f9d86
#define CONTROL_BV      (*(uint16_t*)(LVAE_STRUCT+0x28)) // via "lvae_setcontrolbv", maybe 0x40?
#define CONTROL_BV_TV   (*(uint16_t*)(LVAE_STRUCT+0x42)) // via "lvae_setcontrolaeparam"
#define CONTROL_BV_AV   (*(uint16_t*)(LVAE_STRUCT+0x44)) // via "lvae_setcontrolaeparam"
#define CONTROL_BV_ISO  (*(uint16_t*)(LVAE_STRUCT+0x46)) // via "lvae_setcontrolaeparam"
#define CONTROL_BV_ZERO (*(uint16_t*)(LVAE_STRUCT+0x48)) // via "lvae_setcontrolaccumh"
#define LVAE_DISP_GAIN  (*(uint16_t*)(LVAE_STRUCT+0x74)) // via "lvae_setdispgain"
#define LVAE_MOV_M_CTRL (*(uint8_t* )(LVAE_STRUCT+0x24)) // via "lvae_setmoviemanualcontrol"

/*
 * kitor: DIGIC 8+ has no PROP_LV_OUTPUT_TYPE (PROP_HOUTPUT_TYPE in ML source)
 * I looked around LiveViewApp and found `LvInfoToggle_Update()` which updates
 * variable to represent currently display overlays:
 *    0x0 - 1st overlays mode in LV (top+bottom)
 *    0x1 - above + sides
 *    0x2 - above + level
 *    0x3 - clean overlays
 *    0x6 - OlcApp? The screen like outside LV on DSLR
 *    0x7 - Nothing? Executes "LvInfoToggle_Update TURNOFF"
 */
#define LV_OVERLAYS_MODE MEM(0x2290c) // 2.1.0: toggle index cycled by LvInfoToggle_Update (lit @e0a617c4)

// kitor: ISO related stuff is not in LVAE struct anymore?
#define LVAE_ISO_STRUCT 0x129364 // 2.1.0: DERIVED (LVAE_STRUCT-0x48 as on 1.5.2), not verified; unused by ML
#define LVAE_ISO_MIN    (*(uint8_t* )LVAE_ISO_STRUCT + 0x0E ) // via string: ISOMin:%d

//#define LVAE_ISO_HIS    (*(uint8_t* )(LVAE_STRUCT+0xXX)) // no idea, not referenced in ./src?!
//#define LVAE_ISO_SPEED  (*(uint8_t* )(LVAE_STRUCT+0xXX))  //WRONG, not sure how to follow

/*
 * LiveView YUV buffers (2.1.0, from a LiveView RAM dump, 2026-11-30).
 *
 * Canon's display manager (CurrentImgAddr getter 0xe025d82a, struct *(0x10644))
 * keeps the LV image as 64-bit IBus addresses on DRAM Ch3 (e.g. 3:00ed5400),
 * which no fixed CPU memory window maps (see src/ibus.h).
 *
 * NOT the LV image (checked live over USB, 2026-12-01): the MARV embedded
 * in the XCM context at +0x6d0 (1024 x 682, flags 0x11060200, DRAM Ch2,
 * double-buffered 0x60677900 / 0x60ccbc00) holds Canon's GUI only (shooting
 * info, histogram, grid) as 12-bit YUV 4:2:2, 3 bytes per pixel (6 bytes per
 * pixel pair, big-endian 12-bit fields, field 0 = chroma ~0x800). No camera
 * image in it, even with a lens and LiveView running.
 */
#define YUV422_LV_BUFFER_1   0x0
#define YUV422_LV_BUFFER_2   0x0
#define YUV422_LV_BUFFER_3   0x0

/* Unknown: the LV image is the DRAM Ch3 one above (not CPU-mapped); XCM+0x6d0
 * is the GUI, see above. Access via a dynamic window / EDMAC still to do. */
#define YUV422_LV_BUFFER_DISPLAY_ADDR 0x0

#define YUV422_LV_PITCH               1024       // depends on display type

#define YUV422_HD_BUFFER_DMA_ADDR 0x0 // it expects this to be shamem_read(some_DMA_ADDR)

/* WRONG! */
#define HALFSHUTTER_PRESSED         0

#define NUM_PICSTYLES 11

#define AUDIO_MONITORING_HEADPHONES_CONNECTED 0
#define INFO_BTN_NAME               "INFO"
#define Q_BTN_NAME                  "Q/SET"

#define MIN_MSLEEP 11
#define PLAY_MODE (gui_state == GUISTATE_PLAYMENU && CURRENT_GUI_MODE == GUIMODE_PLAY)
#define MENU_MODE (gui_state == GUISTATE_PLAYMENU && CURRENT_GUI_MODE == GUIMODE_MENU)

/* WRONG: copied straight from 200d/50d */
// Definitely wrong / hacks / no testing at all:
#define IMGPLAY_ZOOM_LEVEL_ADDR (0x2CBC) //wrong

extern int winsys_bmp_dirty_bit_neg;
#define WINSYS_BMP_DIRTY_BIT_NEG MEM(&winsys_bmp_dirty_bit_neg) // faked via function_overrides.c
#define FOCUS_CONFIRMATION 0 // wrong, but safe, no focus lock

#define LV_BOTTOM_BAR_DISPLAYED 0x0 // wrong, fake bool
// this block all copied from 50D, and probably wrong, though likely safe
#define FASTEST_SHUTTER_SPEED_RAW 160
#define MAX_AE_EV 2
#define FLASH_MAX_EV 3
#define FLASH_MIN_EV -10
#define COLOR_FG_NONLV 80
#define AF_BTN_HALFSHUTTER 0
#define AF_BTN_STAR 2
// another block copied from 50D
#define GUIMODE_WB 5
#define GUIMODE_FOCUS_MODE 9
#define GUIMODE_DRIVE_MODE 8
#define GUIMODE_PICTURE_STYLE 4
#define GUIMODE_Q_UNAVI 0x18
#define GUIMODE_FLASH_AE 0x22
#define GUIMODE_PICQ 6

// all these MVR ones are junk, don't try and record video and they probably don't get used?
#define MVR_190_STRUCT (*(void**)0x9f54) // 2.1.0: MVR_Initialize stores its 0x848 struct at [0x9f40+0x14] // look in MVR_Initialize for AllocateMemory call;
                                         // decompile it and see where ret_AllocateMemory is stored.
#define div_maybe(a,b) ((a)/(b))
// see mvrGetBufferUsage, which is not really safe to call => err70
// macros copied from arm-console
#define MVR_BUFFER_USAGE 70 /* obviously wrong, don't try and record video
       // div_maybe(-100*MEM(236 + MVR_190_STRUCT) - \
       // 100*MEM(244 + MVR_190_STRUCT) - 100*MEM(384 + MVR_190_STRUCT) - \
       // 100*MEM(392 + MVR_190_STRUCT) + 100*MEM(240 + MVR_190_STRUCT) + \
       // 100*MEM(248 + MVR_190_STRUCT), \
       // - MEM(236 + MVR_190_STRUCT) - MEM(244 + MVR_190_STRUCT) + \
       // MEM(240 + MVR_190_STRUCT) +  MEM(248 + MVR_190_STRUCT)) */
#define MVR_FRAME_NUMBER (*(int*)(220 + MVR_190_STRUCT))
//#define MVR_LAST_FRAME_SIZE (*(int*)(512 + MVR_752_STRUCT))
#define MVR_BYTES_WRITTEN MEM((212 + MVR_190_STRUCT))

// address of XimrContext structure to redraw in FEATURE_VRAM_RGBA
// XCM + 0x10 is first XC
#define XCM_PTR *(unsigned int *)0x1508F0 // 2.1.0: same as _pXCM
#define XIMR_CONTEXT ((unsigned int *)(XCM_PTR + 0x10))

/**
 * DIGIC X IBus, see src/ibus.h. R5 2.1.0: MEMIF base 0xd2144000 (R8: 0xd2044000).
 * Boot code 0xe000bc30 programs the 12 fixed windows exactly as on R8;
 * DRAM Ch3 has no fixed window.
 */
#define MEMIF_WINDOW_REGS         0xd2144080    // MMIO, 12 fixed memory windows (boot code 0xe000bc30)
#define MEMIF_DYNWIN_REGS         0xd21440b0    // MMIO, dynamic windows 12..15 (target, range); Canon parks them at c/d/e/f0000001
// Ximr's bus master pid on R5 is unknown (R8's 0x12 is allowed on no R5 DRAM
// channel): -1 = no MemiArbiter check for the own layer's memory (exmem_ibus_alloc)
#define XIMR_PID                  -1

/**
 * RscMgr pool type ID (4th argument of (Continuous)AllocateMemoryResource),
 * used by shoot_malloc / fio_malloc. ML's default 0x50 asserts in
 * RscMgrOldApiWrapper.c line 319 on R5 2.1.0 (seen in qemu: fio_malloc(1M)),
 * as on R8. 0 = generic pool, as R8.
 */
#define RSCMGR_TYPE_ID            0

/**
 * MemiArbiter (Peripheral::MemiArbiter.c, check 0xe08e07c4): table in RAM,
 * 0x16f bytes per DRAM channel, 5 channels, byte[pid] == 1 = allowed
 * (R8: 253 bytes, 3 channels). Canon checks only while MEMIARB_ENABLED != 0.
 */
#define MEMIARB_PID_TABLE         0x137e4
#define MEMIARB_STRIDE            0x16f
#define MEMIARB_DRAM_CHANNELS     5
#define MEMIARB_ENABLED           0x72f4

/**
 * EDMAC mem2mem through Engine::MemoryToMemoryEsub1 (CONFIG_EDMAC_MEMCPY_DX,
 * src/edmac-memcpy-dx.c), found 2026-12-01 (ROM analysis, not yet run on the
 * camera). Same module and call sequence as the R8; differences:
 *  - channel table 0xe1ac0d6c, 0x76 channels (R8: 0x6f)
 *  - power list {0, 10}: on R5 10 ends the list, >= 12 asserts (R8: {1, 9, -1})
 *  - rd 58 / wr 1 = Canon's own Esub1 pair (Diva::ShtCapMemoryToMemoryEsub1,
 *    rd 58 -> wr 4 elsewhere); pids 0xd2 / 0xc0, both allowed on DRAM Ch1 and
 *    Ch3; modes 0..3. wr 1 is used by Canon's still capture path, so ML takes
 *    Canon's ERMGR entry for this pair ({0x100e6, 0x100f3}, "MemToMemEsub1")
 *    around each copy. Fallback write channel if wr 1 conflicts: 5 (modes 0..2).
 */
#define EDMAC_DX_CHANNEL_TABLE    0xe1ac0d6c    // ROM, 0x14 bytes per channel: {base, base2, slot, pid, flags}
#define EDMAC_DX_CHANNEL_COUNT    0x76
// Survey of block 0xd242 in LiveView (tools/edmac_survey.py, camera, v32):
//  rd 58 = Canon's LV reader: cycles through the 3 LV frames on DRAM Ch3 every frame.
//          The v22 EDMAC copy reprogrammed it -> Canon's LiveView crashed.
//  wr 6 = Canon's LV writer (DRAM Ch3); wr 3, 7, 8, 9, 14, 15, rd 69, 70 also busy.
//  wr 1, 5 = idle (leftover address, never changes); rd 60 idle, rd 61 never set.
//  Only rd 58, 60, 61 may read DRAM Ch3 (MemiArbiter); wr 5 may write DRAM Ch1 (heap).
// Runtime choice: Debug > "LV copy EDMAC channels" (r5_lvbuf.c).
#define EDMAC_DX_M2M_RD_CH        61            // pid 0xd5, modes 0..2, DRAM Ch3 + Ch5
#define EDMAC_DX_M2M_WR_CH        5             // pid 0xc4, modes 0..2, DRAM Ch1
#define EDMAC_DX_M2M_SUBCHIPS     { 0, 10 }     // as Canon's Esub1 users (EDMAC block 0xd242)
#define EDMAC_DX_M2M_MODE         2
#define EDMAC_DX_M2M_RESIDS       { 0x100e6, 0x100f3 }
// v20 on the camera: LV copies via EDMAC worked (fast false color), then the
// camera froze; suspect: suspending sub-chips {0, 10} after each copy also
// powers down part of Canon's pipeline. Wake only, never suspend.
#define EDMAC_DX_M2M_NO_SUSPEND

/**
 * RAW LiveView (CONFIG_RAW_LIVEVIEW, NOT enabled yet: features.h), from ROM
 * analysis 2026-12-01; to be confirmed on the camera (tools/raw_lv_check.py).
 *
 * LiveViewDrive::Mem1Path.c (R8: Prima::Mem1WritePath.c). Setup 0xE0374BA0 at
 * every LV path start (0xE032AF06), per frame 0xE0374F7A (from 0xE032B00C):
 * set_size + set_address64 on EDMAC ch 3 from the frame job (+0x48 u64), stop
 * 0xE0375048. Enabled with call("lv_save_raw", 1) (handler 0xE0160A30 writes
 * state +0x2c); tap point lv_set_raw_wp (state +0x00, 0 = SAP HEAD);
 * bit depth lv_set_raw_bitwidth (state +0x10, 12/14/16, applies at the next
 * LV start).
 *
 * State 0x18358: +0x00 raw type, +0x10 bpp, +0x14/+0x18 current w/h (0 until
 * the first raw frame), +0x1c/+0x20 configured 4176x2784 (photo LV), +0x24/+0x28
 * 4112x2736 (type 14), +0x2c save_raw, +0x3c channel set up, +0x50 u64 current
 * IBus write address, +0x58 u64 first address seen.
 * The buffer comes from Canon per frame (EvfDevState / MemoryNavigator type
 * 0x10007, u64 at 0x182B8); ch 3's bus master pid 0xC2 may only use DRAM Ch4
 * and Ch5 (MemiArbiter), so the raw frame is on Ch4/5: no fixed CPU window.
 * Pack unit 7: PACK32_MODE 0xD24251B4, value code << 4 | 1, 12 bit 0x11,
 * 14 bit 0x21 (as R8's encoding; LSB-first packing likely, CONFIG_RAW_LE14).
 */
#define RAW_LV_SAVE_EVENTPROC     "lv_save_raw"
#define RAW_LV_EDMAC_CHANNEL_ADDR 0xD2422200    // EDMAC ch 3 (channel table entry 3), pid 0xC2
#define RAW_LV_EDMAC_CHANNEL_NUM  3
#define RAW_LV_IMGC_STATE         0x18358       // LiveViewDrive::Mem1Path state, offsets above
#define RAW_LV_WIDTH              (*(int *)(RAW_LV_IMGC_STATE + 0x14))
#define RAW_LV_PACK_CTRL          0xD24251B4    // pack unit 7 (base 0xD2425180) + 0x34

/** VMIX XOC handle [disp 0][xoc 0] (table 0x1508fc); handle + 4 = layer mask, bit n = XCM slot n */
#define XOC_HANDLE_00             0x1508fc

/** ML's bottom LV info bar is about 34 px high (screen grab 2026-12-01): keep the
 *  histogram / waveform above it (zebra.c; os.off_169 is 0 on this 3:2 screen) */
#define LV_BOTTOM_BAR_HEIGHT      36

