/** \file
 * Entry points into the firmware image.
 *
 * These are the functions that we can call from our tasks
 * in the Canon 2.1.0 firmware for the EOS R5
 *
 */
/*
 * Copyright (C) 2022 Magic Lantern Team
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the
 * Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor,
 * Boston, MA  02110-1301, USA.
 */

#include <stub.h>

/* All functions are Thumb. */


/** Startup **/
NSTUB(MAIN_FIRMWARE_ADDR, firmware_entry)                       // also known as 2nd stage loader, boot2 or DryOS loader
THUMB_FN(0xe0800a04, dcache_clean)                          // 2.1.0: bl from firmware_entry @e0100058; MCR c7,c10,1 loop + DSB
THUMB_FN(0xe0800ad8, icache_invalidate)                     // 2.1.0: bl from firmware_entry @e0100062; MCR c7,c5,1 / c7,c1,6 / c7,c1,0 + ISB
THUMB_FN(0xE01000ec, cstart)                                // 2.1.0: b.w from firmware_entry @e0100022; push{r4-r6,lr}
THUMB_FN(0xe0802cb0, bzero32)                               // 2.1.0: bl from cstart @e0100138 (sp+4, 0x78); stm zero loop
THUMB_FN(0xe027a9c8, create_init_task)                      // 2.1.0: bl from cstart @e010019a
THUMB_FN(0xe010021e, init_task)                             // 2.1.0: r1=0xe010021f to create_init_task; strings USER_MEM size checking/dmSetup/termDriverInit

/** Startup - Digic X specials **/
THUMB_FN(0xE0005B79, fixup_boot_memory)                     // 2.1.0: 1st-stage loader unchanged; push.w{r4-r8,lr}

/** Tasks **/
DATA_PTR(    0x1010, current_interrupt)                     // 2.1.0: panic handler prints it after "Vector:0x%lx" (unchanged)
DATA_PTR(    0x1028, current_task)                          // 2.1.0: scheduler sets it to next task; task create reads prio at +0x50 (unchanged)
DATA_PTR(    0x4100, task_max)                              // 2.1.0: task-by-id lookup rejects id > *(0x4100) (unchanged)
THUMB_FN(0xe07e9726, msleep)                                // 2.1.0: first KerSys.c fn: asserts !irq/!locked, ms->ticks, sleep
THUMB_FN(0xe07df096, task_create)                           // 2.1.0: KerTask.c (name,prio,stack,func,arg), prio/func asserts; init_task calls it

/** File I/O **/
// kitor: ordered by ROM address, as FIO block usually holds the same in-ROM order.
THUMB_FN(0xe07d9eb6, _FIO_OpenFile)                         // 2.1.0: Storage.c "Open"
THUMB_FN(0xe07d9f76, _FIO_CreateFile)                       // 2.1.0: Storage.c "Create"
THUMB_FN(0xe07da0e8, _FIO_RemoveFile)                       // 2.1.0: Storage.c "Remove"
THUMB_FN(0xe07da17c, _FIO_ReadFile)                         // 2.1.0: Storage.c "Read"
THUMB_FN(0xe07da59e, FIO_SeekSkipFile)                      // 2.1.0: Storage.c "Search"
THUMB_FN(0xe07da664, _FIO_WriteFile)                        // 2.1.0: Storage.c "Write"; also LogFile_printf writes through it
THUMB_FN(0xe07dadda, FIO_CloseFile)                         // 2.1.0: Storage.c "Close"
THUMB_FN(0xe07daff2, _FIO_GetFileSize64)                    // 2.1.0: Storage.c "AcqSize"
THUMB_FN(0xe07dba24, _FIO_RenameFile)                       // 2.1.0: Storage.c "Rename"
THUMB_FN(0xe07dbe48, _FIO_CreateDirectory)                  // 2.1.0: Storage.c "CreateDir"
THUMB_FN(0xe07dc15a, FIO_Flush)                             // 2.1.0: Storage.c "Flush"
THUMB_FN(0xe07dc33c, _FIO_FindFirstEx)                      // 2.1.0: Storage.c "FirstEnt"
THUMB_FN(0xe07dc44c, FIO_FindNextEx)                        // 2.1.0: Storage.c "NextEnt"
THUMB_FN(0xe07dc50c, FIO_FindClose)                         // 2.1.0: Storage.c "CloseEnt"

/** Debug messages **/
THUMB_FN(0xe0801e98, DryosDebugMsg)                         // 2.1.0: (class,level,fmt,...) e.g. (0,0x16,"[MEM] NG AllocateMemory %d"); 36k call sites

/** Eventprocs (call by name) **/
THUMB_FN(0xe07eda9a, call);                                 // 2.1.0: eventproc hash lookup (default entry) + 10-arg invoke; next to register/unregister
THUMB_FN(0xe023081a, R5_ReleaseOnce)                        // 2.1.0: Release's single step (r0 = 1: wait for the job, 10 s); lens_take_picture
THUMB_FN(0xe0291afa, R5_Release)                            // 2.1.0: eventproc "Release" (FA table 0xe0d4a844): FactorySW1/SW2, 3 tries (factory job queue: jams after ~4 shots)
THUMB_FN(0xe062a5ee, R5_RemoteRelease)                      // 2.1.0: core of PTP RemoteReleaseOn / Off (0x9128 / 0x9129 handlers 0xe02b7338 / 0xe02b73ba): (on, 1 half / 2 full, af, &result); lens_take_picture

/** GUI timers **/
THUMB_FN(0xe085e4bc, SetHPTimerAfterNow)                    // 2.1.0: HPTimer.c (delay_us<=0x7ffff, cbr, overrun, priv); now+delay
THUMB_FN(0xe085e542, SetHPTimerNextTick)                    // 2.1.0: HPTimer.c (last, offset, cbr, overrun, priv); same worker; +0x86 as 1.5.2
THUMB_FN(0xe07ef4ec, SetTimerAfter)                         // 2.1.0: Timer1m.c (delay, cbr, overrun_cbr, priv); delay 0 -> overrun_cbr
THUMB_FN(0xe07ef5a2, CancelTimer)                           // 2.1.0: +0xb6 as 1.5.2; error dialog cancels its timer id then sets it to 0x17

/** Memory allocation **/
THUMB_FN(0xe0801078, _AllocateMemory)                       // 2.1.0: "[MEM] NG AllocateMemory %d"; heap handle @0x5350
THUMB_FN(0xe0801230, _FreeMemory)                           // 2.1.0: heap @0x5350 free wrapper; HPTimer frees its buffers with it
THUMB_FN(0xe0800f02, GetMemoryInformation)                  // 2.1.0: heap @0x5350 (out total, out free) wrapper
THUMB_FN(0xe0800ed6, GetSizeOfMaxRegion)                    // 2.1.0: heap @0x5350 (out max) wrapper
THUMB_FN(0xe07ef74c, _alloc_dma_memory)                     // 2.1.0: Cache.c aligned-alloc(0x20) entry; SetTimerAfter+0x260 as 1.5.2
THUMB_FN(0xe07ef752, _free_dma_memory)                      // 2.1.0: Cache.c free thunk, 6 bytes after alloc as 1.5.2
THUMB_FN(0xe04a4880, _malloc)                               // 2.1.0: "can't malloc(%d)" printed when it returns 0; CreateMemorySuite calls malloc(0x18)
THUMB_FN(0xe04a48b8, _free)                                 // 2.1.0: frees the malloc buffer right after it in ROM

/** Memory info **/
//THUMB_FN(0xe01442e0, res_memshow)                          // DIGIX X replacement of smemShowFix()  -- not located for 2.1.0; only used by minimal-d78X debug build, so left out on purpose
THUMB_FN(0xe02ee50c, memmap_info)                           // 2.1.0: "Exception vector","Heap start",... (shell cmd memmap)
THUMB_FN(0xe0329a68, malloc_info)                           // 2.1.0: "Malloc Information (%s type)"
THUMB_FN(0xe0329b00, sysmem_info)                           // 2.1.0: "System Memory Information"; +0x98 as 1.5.2

/** Misc **/
THUMB_FN(0xe07eab80, uart_printf)                           // 2.1.0: prints "%s READY" in init_task; used by malloc_info
THUMB_FN(0xe01243bc, vsnprintf)                             // 2.1.0: LogFile_printf: vsnprintf(buf,0x60,fmt,va) before FIO_WriteFile

/** Startup **/
// 16d0c + 0xd80 -> is this static location, or we have to rewrite for dynamic access?
//DATA_PTR(    0x,  additional_version)                     // via GUI_GetFirmVersion(); Points at '\n' char in char* with FW version

/** Tasks **/
DATA_PTR(    0x413c, task_dispatch_hook)                    // 2.1.0: dispatcher: if(*0x413c) hook(1|10, current_task, next) (unchanged)
THUMB_FN(0xe011f548, task_trampoline)                       // 2.1.0: entry pointer given to new task context in kernel task create (lit @e011f844)
/*
 * kitor: task_create calls internal function (e040fa1c) which set up basic
 * task structure, and part of that is call to prepare_task_trampoline (e011ecd8)
 * (it is followed by check of caller return value).
 * prepare_task_trampoline will pass task_trampoline+1 as parameter to another
 * function.
 */
THUMB_FN(0xe04f6534, _get_task_info_by_id)                  // 2.1.0: extask worker calls (task_id,&info) per task; lookup bounded by task_max

/** Recursive locks **/
THUMB_FN(0xe080186c, CreateRecursiveLock)                   // 2.1.0: KerMisc.c; calls KerRLock create, asserts on error
THUMB_FN(0xe07ed600, AcquireRecursiveLock)                  // 2.1.0: KerRLock.c (lock, timeout)
THUMB_FN(0xe07ed6ca, ReleaseRecursiveLock)                  // 2.1.0: KerRLock.c (lock)

/** Semaphores **/
THUMB_FN(0xe08019fc, create_named_semaphore)                // 2.1.0: first KerSem.c fn
THUMB_FN(0xe0801b72, give_semaphore)                        // 2.1.0: KerSem.c; VMIX gives winsys_sem with it
THUMB_FN(0xe0801af8, take_semaphore)                        // 2.1.0: KerSem.c; VMIX takes winsys_sem (…,0x1388)
THUMB_FN(0xe0801ac8, take_semaphore_now)                    // 2.1.0: KerSem.c

/** GUI **/
DATA_PTR(    0x5474, gui_main_struct)                       // 2.1.0: UiOpe_Initialize stores msg queue at +0x1c; gui_enqueue_message uses it
DATA_PTR(   0x197fc, gui_task_list)                         // 2.1.0: WINSYS_CreateController links new 0x20-byte node at +8 under lock @+0
THUMB_FN(0xe04a5048, gui_main_task)                         // 2.1.0: task_create("GuiMainTask",…,0xe04a5049); loops on msg_queue_receive, 7-entry table
THUMB_FN(0xe04a517e, gui_enqueue_message)                   // 2.1.0: "GUI::GUI.c" + "warning! QueueLength=%d"; msg_queue_post
//THUMB_FN(0xe05bbdb4, gui_massive_event_loop)               // various "GUICMD_"* strings  -- not located for 2.1.0; only declared in gui-common.h, never called
THUMB_FN(0xe07be7bc, SetGUIRequestMode)                     // 2.1.0: "SetGUIRequestMode(0x%08x)"
// gui_init_end and GUI_Control DNE. Implemented via function_overrides.
THUMB_FN(0xe08a5774, GUI_PostButton)                        // 2.1.0: (event, arg); what Canon's Sw*_ButtonCBR handlers call; jumps via *(0x92ac+4):
                                                            // 0xe08a57c9 = direct gui_enqueue_message(0, ev, 0, arg) once PERMIT_ICU_EVENT came, before that queued

/** Dialog API **/
THUMB_FN(0xe07c1b2c, dialog_redraw)                         // 2.1.0: CreateDialogBox+0x2c as 1.5.2; signature check + Dialog.c asserts
THUMB_FN(0xe07bb444, dialog_set_property_str)               // 2.1.0: called (dialog, 3, "RF-TEST")

/** GUI timers **/
THUMB_FN(0xe0b0c886, StartDateTimer)                        // 2.1.0: "StartDateTimer"
THUMB_FN(0xe0b0c942, CancelDateTimer)                       // 2.1.0: "CancelDateTimer"; +0xbc as 1.5.2

/** Queue **/
THUMB_FN(0xe07deb34, msg_queue_create)                      // 2.1.0: first KerQueue.c fn; UiOpe_Initialize
THUMB_FN(0xe07debf8, msg_queue_receive)                     // 2.1.0: KerQueue.c; gui_main_task loop
THUMB_FN(0xe07ded56, msg_queue_post)                        // 2.1.0: KerQueue.c; gui_enqueue_message
THUMB_FN(0xe07ded8c, msg_queue_count)                       // 2.1.0: KerQueue.c

/** Memory **/
THUMB_FN(0xe029c20e, ptp_register_handler)                  // 2.1.0: (opcode, handler, notify); Canon registers 0x1001.. with notify=0;
                                                            // notify!=0 sends PTP event 0x4008. Handler args as ML's PTP_HANDLER (ctx in r1)
THUMB_FN(0xe0994420, AllocateMemoryResource)                // 2.1.0: fn-ptr table @0x5284 slot 0 (4 args)
THUMB_FN(0xe099444e, AllocateContinuousMemoryResource)      // 2.1.0: slot 1; called (size,cbr,&ctx,flags) then waits; +0x2e as 1.5.2
THUMB_FN(0xe099447c, FreeMemoryResource)                    // 2.1.0: slot 2 (3 args); +0x2e as 1.5.2
//THUMB_FN(0xe07f4dbc,  ConcatMemorySuite)                  // Via debug msg with fn name (after call). Not used by ML, but utilizes functions below:
THUMB_FN(0xe07e2232, GetFirstChunkFromSuite)                // 2.1.0: PackMem.c: returns head chunk of suite
THUMB_FN(0xe07e2ae2, GetNextMemoryChunk)                    // 2.1.0: PackMem.c (suite, chunk) -> next or 0
THUMB_FN(0xe07e2002, _GetMemoryAddressOfMemoryChunk)        // 2.1.0: PackMem.c: returns chunk[6] (address). Asserts on IBus-only pools: wrapped by exmem.c (CONFIG_RSCMGR_IBUS)
THUMB_FN(0xe07e204a, GetIBusAddressOfMemoryChunk)           // 2.1.0: u64 (chunk), PackMem.c next fn; owner +0x40/+0x44 IBus base (0xe018635e), else MemifApiWrapper 0xe0831ab0
THUMB_FN(0xe07e1c8e, CreateMemoryChunk)                     // 2.1.0: PackMem.c malloc(0x30), (addr,size,flags); called from CreateMemorySuite
THUMB_FN(0xe07e21dc, AddMemoryChunk)                        // 2.1.0: PackMem.c (suite, chunk) links + adds size/count
THUMB_FN(0xe07e26a0, CreateMemorySuite)                     // 2.1.0: PackMem.c malloc(0x18) then CreateMemoryChunk
THUMB_FN(0xe07e2410, DeleteMemorySuite)                     // 2.1.0: "DeleteMemorySuite 0x%x"
// kitor: disabled using CONFIG_MEMORY_SRM_NOT_WORKING
// DIGIC X does not use RscMgr anymore, those are dummy functions that just assert!
//THUMB_FN(0xe081baa0,  SRM_AllocateMemoryResourceFor1stJob)
//THUMB_FN(0xe081baaa,  SRM_FreeMemoryResourceFor1stJob)

/** Uncategorized **/
// From function that references "SD_DeviceCreate:"; looks like now it is a part of dynamic struct
DATA_PTR(       0x0, sd_device)                             // 2.1.0: as 1.5.2 (only matters for keep-after-format)
THUMB_FN(0xe0b0a88c, _LoadCalendarFromRTC)                  // 2.1.0: (tm, a, b, timeout), builds a 0x28-byte struct tm request and reads the RTC; called (buf,0,0,0x10) in GUI_SetStartMovieRecDate. Not 0xe07d12ea (GUI_GetMovieRecDate, copies 0x54 bytes)
THUMB_FN(0xe0b2d6b4, ErrForCamera_handler)                  // 2.1.0: dialog handler; "DlgErrForCamera.c TERMINATE_WINSYS"

/** Properties **/
THUMB_FN(0xe07ea598, _prop_cleanup)                         // 2.1.0: PropertyMgr.c; +0x5aa from prop_register_slave as 1.5.2
THUMB_FN(0xe07e9fee, prop_register_slave)                   // 2.1.0: PropertyMgr.c alloc(count*4+0x10) copies prop list
THUMB_FN(0xe07ea0bc, _prop_request_change)                  // 2.1.0: PropertyMgr.c alloc(len+0xc) copies data; +0xce as 1.5.2


/** General FEATURE_VRAM_RGBA stubs **/
//THUMB_FN(0xe0257452, VMIX_TransferRectangleToVram)        // via debug message; not needed - left for references below
//THUMB_FN(0xe022b7fe, RENDERER_InitializeScreen)           // via debug message; not needed - left for references below
DATA_PTR(   0x19958, winsys_sem);                           // 2.1.0: VMIX take_semaphore arg; _rgb_vram_info+0x34 as 1.5.2
DATA_PTR(   0x19924, _rgb_vram_info);                       // 2.1.0: RENDERER_InitializeScreen writes 0x19914+0x10 after "JediWrapperClearSurface vram:%d"
THUMB_FN(0xe01a9b0c, XimrExe);                              // 2.1.0: VMIX loop call right before "XimrExe" message

/**
 * Things needed for CONFIG_COMPOSITOR_XCM.
 *
 * R5 uses two layers (GUI, focus overlays). WINSYS code swaps pointer in
 * WINSYS structure (one we know as _rgb_vram_info) to select which layer to
 * draw.
 *
 * With FEATURE_COMPOSITOR_XCM we ask XCM via XCM_GetSourceSurface() to give us
 * pointer to layer 0, which is more reliable.
 */
THUMB_FN(0xe017a000, XCM_GetSourceSurface)                  // 2.1.0: "XCM_GetSourceSurface"
THUMB_FN(0xe0179b4a, XCM_MakeContext)                       // 2.1.0: "XCM_MakeContext Illegal handle"; VMIX calls it before XimrExe; builds the Ximr contexts from the source slots
DATA_PTR(  0x1508f0, _pXCM);                                // 2.1.0: r0 to XCM_MakeContext(0xe0179b4a) from VMIX

/**
 * For CONFIG_COMPOSITOR_DEDICATED_LAYER: XCM_V2 API, same as R8 / DIGIC 8.
 * R5 2.1.0: 4 source layer slots at _pXCM + 0x1700 + 0x24 * n (R8: +0x1658):
 * MARV *, area (x, y, w, h), offset (x, y). Canon uses slots 0 and 1, both
 * 2048x1080 layers showing area (152, 30, 720, 480). Slots 2, 3 free.
 * (measured in a LiveView RAM dump, 2026-11-30)
 */
THUMB_FN(0xe0179d7e, XCM_SetSourceSurface)                  // 2.1.0: "XCM_SetSourceSurface layerIndex = %d"; (pXCM, layer < 4, MARV *)
THUMB_FN(0xe017a038, XCM_SetSourceArea)                     // 2.1.0: "XCM_SetSourceArea layerIndex = %d"; writes +0x1704.. per layer
THUMB_FN(0xe017a08a, XCM_SetLayerOffset)                    // 2.1.0: "XCM_SetLayerOffset layerIndex = %d"; x rounded down to 4
THUMB_FN(0xe0260a62, XOC_SetLayerEnable)                    // 2.1.0: VMIX wrapper (disp < 3, xoc < 4, layer, enable) -> XOC_SetLayerEnable 0xe01a5a24
DATA_PTR(   0x1996c, display_refresh_needed)                // 2.1.0: VMIX_TransferRectangleToVram (0xe026051e) does nothing while *(0x19954 + 0x18) == 0

/** Wrong on purpose **/
DATA_PTR(       0x0, LCD_Palette)                           // 2.1.0: wrong on purpose, as 1.5.2

/** App handlers **/
/**
 * Those can usually be found by looking at function address passed to
 * WINSYS_CreateDialogBox(), usually after a debug message.
 */
THUMB_FN(0xe075eed0, PlayMain_handler)                      // 2.1.0: PlayMain_StartPlayMain -> CreateDialogBox r2
THUMB_FN(0xe0aa0c8a, ShootOlcApp_handler)                   // 2.1.0: StartShootOlcApp PushPalette -> CreateDialogBox r2
THUMB_FN(0xe0ab59ea, LiveViewApp_handler)                   // 2.1.0: _StartLiveViewApp -> CreateDialogBox r2
//THUMB_FN(0xe0b76700,  LiveViewShutterApp_handler)         // via debug string "StartLiveViewShutterApp"
THUMB_FN(0xe9999999, PlayMovieGuideApp_handler)             // 2.1.0: intentional dummy (app does not exist on R5), as 1.5.2

/**
 * Code that creates / stops given task from above, also saves dialog pointer
 * somewhere. This seems to be a better way to detect if given app is running.
 *
 * Pointers to result of WINSYS_CreateDialogBox() call in given function.
 */
//DATA_PTR( 0x1719c,  PlayMain_dialog)                      // via debug string "PlayMain_StartPlayMain"
//DATA_PTR( 0x22770,  ShootOlcApp_dialog)                   // via debug string "StartShootOlcApp PushPalette(%d)"
DATA_PTR(   0x21e74, LiveViewApp_dialog)                    // 2.1.0: _StartLiveViewApp stores CreateDialogBox result there
//DATA_PTR( 0x21c60,  LiveViewShutterApp_dialog)            // via debug string "StartLiveViewShutterApp"
//DATA_PTR(      0x,  PlayMovieGuideApp_dialog)             // PlayMovieGuideApp DNE on R5

/**
 * UNUSED but referenced elsewhere
 **/
//THUMB_FN(0xe07d6458, WINSYS_CreateDialogBox)              // Equiv. of `CreateDialogBox()`. Forces layer ID to 0 (GUI)
//THUMB_FN(0xe07d6204, WINSYS_CreateDialogBoxEx)            // Actual logic. Takes one more argument than CreateDialogBox() (layer ID)

/**
 * EDMAC mem2mem (CONFIG_EDMAC_MEMCPY_DX, src/edmac-memcpy-dx.c), 2.1.0.
 * Engine::MemoryToMemoryEsub1.c, module state RAM 0x3ad9c; same layout as R8,
 * each function 0x1a below its R8 offset from Setup.
 */
THUMB_FN(0xe092c6bc, MemToMemE1_SetupEDMAC)                 // ({rd 58..70, wr 1..18}); asserts lines 0x87/0x8b
THUMB_FN(0xe092c7c0, MemToMemE1_Term)                       // frees completion flag slot, unregisters rd/wr CBRs
THUMB_FN(0xe092c7e0, MemToMemE1_RegisterCBR)                // (cbr, arg) -> state[0], state[4]
THUMB_FN(0xe092c7ea, MemToMemE1_ResetCBR)                   // state[0] = nullsub 0xe092c7e8
THUMB_FN(0xe092c7f6, MemToMemE1_Start)                      // start wr, start rd, kick rd
THUMB_FN(0xe092c810, MemToMemE1_Stop)                       // stop rd, stop wr
THUMB_FN(0xe092c8da, MemToMemE1_SetAddress)                 // ({u64 src, u64 dst}) IBus; set_address64 0xe07ec0ce
THUMB_FN(0xe092c90a, MemToMemE1_SetSize)                    // ({edmac_info *src, *dst, mode})
//THUMB_FN(0xe092c93a, MemToMemE1_SetParam)                 // geometry; unused

/** Engine::PwrMng.c - sub-chip list; on R5 10 ends it, >= 12 asserts */
THUMB_FN(0xe088cec6, PwrMng_WakeSubChips)                   // "Engine::PwrMng.c" line 0x51
THUMB_FN(0xe088cef4, PwrMng_SuspendSubChips)                // line 0x5a

/** ERMGR (Canon uses ("MemToMemEsub1", {0x100e6, 0x100f3}, 2) for rd 58 / wr 1) */
THUMB_FN(0xe07e8dbe, ErscCreateLockEntry)                   // (name, u32 *ids, n)
THUMB_FN(0xe07e8faa, ErscLockResources)                     // (entry, timeout ms); bit 0 = error
THUMB_FN(0xe07e9076, ErscUnLockResources)                   // (entry)

