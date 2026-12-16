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
NSTUB(MAIN_FIRMWARE_ADDR, firmware_entry)                   // also known as 2nd stage loader, boot2 or DryOS loader
THUMB_FN(0xe0800a04,  dcache_clean)                         // call from firmware_entry(); in assembly: loop with MCR p15 c7,c10,1; DSB
THUMB_FN(0xe0800ad8,  icache_invalidate)                    // call from firmware_entry(); in assembly: loop with MCR p15 c7,c5,1; c7,c1,6; c7,c1,0; ISB
THUMB_FN(0xE01000ec,  cstart)                               // call from firmware_entry(); calls bzero32 and create_init_task(..., init_task, ...)
THUMB_FN(0xe0802cb0,  bzero32)                              // call from cstart(); zeros out a data structure
THUMB_FN(0xe027a9c8,  create_init_task)                     // call from cstart() only on core0; low-level DryOS initialization
THUMB_FN(0xe010021e,  init_task)                            // 2nd param to create_init_task(); xrefs strings like USER_MEM size checking, dmSetup, termDriverInit...

/** Startup - Digic X specials **/
THUMB_FN(0xE0005B79,  fixup_boot_memory)                    // called from 1st stage loader, just before decision where to jump next.

/** Tasks **/
DATA_PTR(    0x1010,  current_interrupt)                    // DryosDebugMsg() prints "TASK Name:Interrupt" and "Vector:0x%l", argument to 2nd print.
DATA_PTR(    0x1028,  current_task)                         // from task_create(); pointer to the current task structure
DATA_PTR(    0x4100,  task_max)                             // entry in SysConfig struct
THUMB_FN(0xe07e9726,  msleep)                               // first fn using "SystemIF::KerSys.c"
THUMB_FN(0xe07df096,  task_create)                          // "SystemIF::KerTask.c"; init_task calls it

/** File I/O **/
// kitor: ordered by ROM address, as FIO block usually holds the same in-ROM order.
THUMB_FN(0xe07d9eb6, _FIO_OpenFile)                         // Storage::Storage.c Open
THUMB_FN(0xe07d9f76, _FIO_CreateFile)                       // Storage::Storage.c Create
THUMB_FN(0xe07da0e8, _FIO_RemoveFile)                       // Storage::Storage.c Remove
THUMB_FN(0xe07da17c, _FIO_ReadFile)                         // Storage::Storage.c Read
THUMB_FN(0xe07da59e,  FIO_SeekSkipFile)                     // Storage::Storage.c Search
THUMB_FN(0xe07da664, _FIO_WriteFile)                        // Storage::Storage.c Write
THUMB_FN(0xe07dadda,  FIO_CloseFile)                        // Storage::Storage.c Close
THUMB_FN(0xe07daff2, _FIO_GetFileSize64)                    // Storage::Storage.c AcqSize
THUMB_FN(0xe07dba24, _FIO_RenameFile)                       // Storage::Storage.c Rename
THUMB_FN(0xe07dbe48, _FIO_CreateDirectory)                  // Storage::Storage.c CreateDir
THUMB_FN(0xe07dc15a,  FIO_Flush)                            // Storage::Storage.c Flush
THUMB_FN(0xe07dc33c, _FIO_FindFirstEx)                      // Storage::Storage.c FirstEnt
THUMB_FN(0xe07dc44c,  FIO_FindNextEx)                       // Storage::Storage.c NextEnt
THUMB_FN(0xe07dc50c,  FIO_FindClose)                        // Storage::Storage.c CloseEnt

/** Debug messages **/
THUMB_FN(0xe0801e98,  DryosDebugMsg)                        // Easy to catch in init task: "InitializeIntercom", "CreateSequencer"

/** Eventprocs (call by name) **/
THUMB_FN(0xe07eda9a, call);

/** GUI timers **/
THUMB_FN(0xe085e4bc,  SetHPTimerAfterNow)                   // System::HPTimer.c
THUMB_FN(0xe085e542,  SetHPTimerNextTick)                   // "System::HPTimer.c"; +0x86 after AfterNow, as in 1.5.2
THUMB_FN(0xe07ef4ec,  SetTimerAfter)                        // SystemIF::Timer1m.c
THUMB_FN(0xe07ef5a2,  CancelTimer)                          // +0xb6 after SetTimerAfter, as in 1.5.2

/** Memory allocation **/
THUMB_FN(0xe0801078, _AllocateMemory)                       // NG AllocateMemory
THUMB_FN(0xe0801230, _FreeMemory)                           // uses the same heap
THUMB_FN(0xe0800f02,  GetMemoryInformation)                 // called from _AllocateMemory()
THUMB_FN(0xe0800ed6,  GetSizeOfMaxRegion)                   // called from _AllocateMemory()
THUMB_FN(0xe07ef74c, _alloc_dma_memory)                     // allocates 64 bytes more, aligns at 32 and sets the uncacheable bit
THUMB_FN(0xe07ef752, _free_dma_memory)                      // paired with the above; clears the uncacheable bit and frees the raw pointer
THUMB_FN(0xe04a4880, _malloc)                               // Just before conditional uart_printf("can't malloc")
THUMB_FN(0xe04a48b8, _free)                                 // After malloc() in ROM

/** Memory info **/
THUMB_FN(0xe07dfd4c,  res_memshow)                          // DIGIC X replacement of smemShowFix(); arg is a pointer to the args (call() style)
THUMB_FN(0xe02ee50c,  memmap_info)                          // Exception vector, DRYOS system memory etc
THUMB_FN(0xe0329a68,  malloc_info)                          // Malloc Information */
THUMB_FN(0xe0329b00,  sysmem_info)                          // System Memory Information */

/** Misc **/
THUMB_FN(0xe07eab80,  uart_printf)                          // in init task, prints "%s READY\n"
THUMB_FN(0xe01243bc,  vsnprintf)                            // called by LogFile_printf(..., "*Data Lost*\n", ...); the one called by DebugMsg only knows %s

/** Startup **/
// 16d0c + 0xd80 -> is this static location, or we have to rewrite for dynamic access?
//DATA_PTR(    0x,  additional_version)                     // via GUI_GetFirmVersion(); Points at '\n' char in char* with FW version

/** Tasks **/
DATA_PTR(    0x413c,  task_dispatch_hook)
THUMB_FN(0xe011f548,  task_trampoline)
/*
 * kitor: task_create calls internal function (e047d358) which set up basic
 * task structure, and part of that is call to prepare_task_trampoline (e011f568)
 * (it is followed by check of caller return value).
 * prepare_task_trampoline will pass task_trampoline+1 as parameter to another
 * function.
 */
THUMB_FN(0xe04f6534, _get_task_info_by_id)                  // via extask

/** Recursive locks **/
THUMB_FN(0xe080186c,  CreateRecursiveLock)                  // SystemIF::KerMisc.c
THUMB_FN(0xe07ed600,  AcquireRecursiveLock)                 // SystemIF::KerRLock.c
THUMB_FN(0xe07ed6ca,  ReleaseRecursiveLock)                 // SystemIF::KerRLock.c

/** Semaphores **/
THUMB_FN(0xe08019fc,  create_named_semaphore)               // SystemIF::KerSem.c, called from init task with "PU0Wait", "PU1Wait", "CCInit"... as 1st arg
THUMB_FN(0xe0801b72,  give_semaphore)                       // SystemIF::KerSem.c, follow xrefs to result of any of create_named_semaphore()
THUMB_FN(0xe0801af8,  take_semaphore)                       // SystemIF::KerSem.c, follow xrefs like in give_semaphore()
THUMB_FN(0xe0801ac8,  take_semaphore_now)

/** GUI **/
DATA_PTR(    0x5474,  gui_main_struct)                      // via string "QueueClearFlg Clear", accessed by that function
DATA_PTR(   0x197fc,  gui_task_list)                        // via WINSYS_CreateController()
THUMB_FN(0xe04a5048,  gui_main_task)                        // via task_create("GuiMainTask"...
THUMB_FN(0xe04a517e,  gui_enqueue_message)                  // via string "warning! QueueLength=" and "GUI::GUI.c" in one function
THUMB_FN(0xe05a1d3c,  gui_massive_event_loop)               // various "GUICMD_"* strings
THUMB_FN(0xe07be7bc,  SetGUIRequestMode)                    // by debug message. New style (RP+)
// gui_init_end and GUI_Control DNE. Implemented via function_overrides.

/** Dialog API **/
THUMB_FN(0xe07c1b2c,  dialog_redraw)                        // via xrefs to "pDialog->pSignature == m_pcSignature"
THUMB_FN(0xe07bb444,  dialog_set_property_str)              // call with "RF-TEST" as 3rd arg

/** GUI timers **/
THUMB_FN(0xe0b0c886,  StartDateTimer)                       // by debug message
THUMB_FN(0xe0b0c942,  CancelDateTimer)                      // by debug message

/** Queue **/
THUMB_FN(0xe07deb34,  msg_queue_create)                     // SystemIF::KerQueue.c; used in UiOpe_Initialize() (function that creates gui_main_task)
THUMB_FN(0xe07debf8,  msg_queue_receive)                    // SystemIF::KerQueue.c; used in gui_main_task()
THUMB_FN(0xe07ded56,  msg_queue_post)                       // SystemIF::KerQueue.c; used in gui_enqueue_message()
THUMB_FN(0xe07ded8c,  msg_queue_count)                      // via string "warning! QueueLength"

/** Memory **/
THUMB_FN(0xe0994420,  AllocateMemoryResource)               // missing debug string on R5, matched via xrefs to R
THUMB_FN(0xe099444e,  AllocateContinuousMemoryResource)     // missing debug string on R5, matched via xrefs to R
THUMB_FN(0xe099447c,  FreeMemoryResource)                   // missing debug string on R5, matched via xrefs to R
//THUMB_FN(0xe07e22a8,  ConcatMemorySuite)                    // Via debug msg with fn name (after call). Not used by ML, but utilizes functions below:
THUMB_FN(0xe07e2232,  GetFirstChunkFromSuite)               // In ConcatMemorySuite(), First function called.
THUMB_FN(0xe07e2ae2,  GetNextMemoryChunk)                   // In ConcatMemorySuite(), function called in first loop with param2 passed as 1st arg
THUMB_FN(0xe07e2002,  GetMemoryAddressOfMemoryChunk)        // In ConcatMemorySuite(), uses param2 from GetNextMemoryChunk() as own param1
THUMB_FN(0xe07e1c8e,  CreateMemoryChunk)                    // In ConcatMemorySuite(), just after calls to GetMemoryAddressOfMemoryChunk(); also called from CreateMemorySuite()
THUMB_FN(0xe07e21dc,  AddMemoryChunk)                       // In ConcatMemorySuite(), just after calls to CreateMemoryChunk()
THUMB_FN(0xe07e26a0,  CreateMemorySuite)                    // One of just a few xrefs of CreateMemoryChunk(); String "PackMem.c", calls malloc(0x18)
THUMB_FN(0xe07e2410,  DeleteMemorySuite)                    // DebugMsg "DeleteMemorySuite 0x%x"
// kitor: disabled using CONFIG_MEMORY_SRM_NOT_WORKING
// DIGIC X does not use RscMgr anymore, those are dummy functions that just assert!
//THUMB_FN(0xe08c4d6c,  SRM_AllocateMemoryResourceFor1stJob)
//THUMB_FN(0xe08c4d76,  SRM_FreeMemoryResourceFor1stJob)

/** Uncategorized **/
// From function that references "SD_DeviceCreate:"; looks like now it is a part of dynamic struct
DATA_PTR(       0x0,  sd_device)                            // shouldn't matter unless "keep after format" feature is enabled
THUMB_FN(0xe0b0a88c,  _LoadCalendarFromRTC)                 // Used in GUI_SetStartMovieRecDate();
THUMB_FN(0xe0b2d6b4,  ErrForCamera_handler)                 // via debug msg: "DlgErrForCamera.c TERMINATE_WINSYS"

/** Properties **/
THUMB_FN(0xe07ea598, _prop_cleanup)                         // missing debug string on R5, matched via xrefs to R
THUMB_FN(0xe07e9fee,  prop_register_slave)                  // missing debug string on R5, matched via xrefs to R
THUMB_FN(0xe07ea0bc, _prop_request_change)                  // missing debug string on R5, matched via xrefs to R


/** General FEATURE_VRAM_RGBA stubs **/
//THUMB_FN(0xe026051e, VMIX_TransferRectangleToVram)        // via debug message; not needed - left for references below
//THUMB_FN(0xe0233692, RENDERER_InitializeScreen)           // via debug message; not needed - left for references below
DATA_PTR(   0x19958, winsys_sem);                           // Used in VMIX_TransferRectangleToVram() as first arg of take_semaphore()
DATA_PTR(   0x19924, _rgb_vram_info);                       // in RENDERER_InitializeScreen(), written just after "JediWrapperClearSurface vram:%d" message
THUMB_FN(0xe01a9b0c, XimrExe);                              // In VMIX_TransferRectangleToVram(), just before "XimrExe" debug message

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
THUMB_FN(0xe017a000, XCM_GetSourceSurface)                  // by debug message
//THUMB_FN(0xe0179b4a, XCM_MakeContext)                     // by debug message. Not used in code, left for reference below.
DATA_PTR(  0x1508f0, _pXCM);                                // param1 to XCM_MakeContext() when called from VMIX_TransferRectangleToVram()

/** Wrong on purpose **/
DATA_PTR(       0x0,  LCD_Palette)                          // same as 1.5.2

/** App handlers **/
/**
 * Those can usually be found by looking at function address passed to
 * WINSYS_CreateDialogBox(), usually after a debug message.
 */
THUMB_FN(0xe075eed0,  PlayMain_handler)                     // via debug string "PlayMain_StartPlayMain"
THUMB_FN(0xe0aa0c8a,  ShootOlcApp_handler)                  // via debug string "StartShootOlcApp PushPalette(%d)"
THUMB_FN(0xe0ab59ea,  LiveViewApp_handler)                  // via debug string "StartLiveViewApp(%#x)"
//THUMB_FN(0xe0b037c0,  LiveViewShutterApp_handler)         // via debug string "StartLiveViewShutterApp"
THUMB_FN(0xe9999999,  PlayMovieGuideApp_handler)            // PlayMovieGuideApp DNE on R5, used for comparison so it is safe-ish.

/**
 * Code that creates / stops given task from above, also saves dialog pointer
 * somewhere. This seems to be a better way to detect if given app is running.
 *
 * Pointers to result of WINSYS_CreateDialogBox() call in given function.
 */
//DATA_PTR( 0x17604,  PlayMain_dialog)                      // via debug string "PlayMain_StartPlayMain"
//DATA_PTR( 0x22cb4,  ShootOlcApp_dialog)                   // via debug string "StartShootOlcApp PushPalette(%d)"
DATA_PTR(   0x21e74,  LiveViewApp_dialog)                   // via debug string "StartLiveViewApp(%#x)"
//DATA_PTR( 0x22198,  LiveViewShutterApp_dialog)            // via debug string "StartLiveViewShutterApp"
//DATA_PTR(      0x,  PlayMovieGuideApp_dialog)             // PlayMovieGuideApp DNE on R5

/**
 * UNUSED but referenced elsewhere
 **/
//THUMB_FN(0xe07c1b00, WINSYS_CreateDialogBox)              // Equiv. of `CreateDialogBox()`. Forces layer ID to 0 (GUI)
//THUMB_FN(0xe07c18ac, WINSYS_CreateDialogBoxEx)            // Actual logic. Takes one more argument than CreateDialogBox() (layer ID)
