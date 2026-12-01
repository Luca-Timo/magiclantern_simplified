#ifndef _cameraspecific_gui_h_
#define _cameraspecific_gui_h_

/* R5 1.5.2 */

/* rear thumb wheel: 0x01 = clockwise (camera, 2.1.0: clockwise stepped the ML
 * selection backwards with 0x00 = DOWN, as copied from 1.5.2). ML convention:
 * clockwise = DOWN = next item / next value, as on Canon's DSLRs (850D: same codes) */
#define BGMT_WHEEL_DOWN              0x01 // thumb wheel, clockwise
#define BGMT_WHEEL_UP                0x00

// BGMT MODE_WHEEL_LEFT              0x04
// BGMT_MODE_WHEEL_RIGHT             0x05

#define BGMT_WHEEL_LEFT              0x08 // top wheel
#define BGMT_WHEEL_RIGHT             0x09

#define BGMT_PRESS_SET               0x0A
#define BGMT_UNPRESS_SET             0x0B
#define BGMT_MENU                    0x0C // UNPRESS 0x0D
#define BGMT_INFO                    0x0E // UNPRESS 0x0F

#define BGMT_PLAY                    0x12 // UNPRESS 0x13
#define BGMT_TRASH                   0x14 // UNPRESS 0x15
// 2.1.0 (ROM, 2026-12-01): Q = SwUNAVI_ButtonCBR, MPU sw 0x13, used as a pair by
// Canon's dev_cmd_operation. Not yet pressed on the camera.
#define BGMT_Q                       0x2B
#define BGMT_UNPRESS_Q               0x2C

#define BGMT_PRESS_ZOOM_IN           0x1C
#define BGMT_UNPRESS_ZOOM_IN         0x1D

#define BGMT_UNPRESS_UDLR            0x76
/* joystick (multi-controller) pressed in: 0x7F, released with UNPRESS_UDLR
 * (MPU switch map, README). Acts as SET in ML's menu, like in Canon's menus. */
#define BGMT_JOY_CENTER              0x7F
#define BGMT_PRESS_UP                0x77
#define BGMT_PRESS_UP_RIGHT          0x78
#define BGMT_PRESS_UP_LEFT           0x79
#define BGMT_PRESS_RIGHT             0x7A
#define BGMT_PRESS_LEFT              0x7B
#define BGMT_PRESS_DOWN_RIGHT        0x7C
#define BGMT_PRESS_DOWN_LEFT         0x7D
#define BGMT_PRESS_DOWN              0x7E


// 2.1.0: probably WRONG - 0x9F is posted as a type 2 (GUI command) event in the ROM,
// not type 0; half / full shutter (MPU sw 0x05 / 0x06) go to CameraConductor only
// and reach the GUI some other way (not found yet).
#define BGMT_PRESS_HALFSHUTTER       0x9F

// needed for correct shutdown from powersave modes
#define GMT_GUICMD_LOCK_OFF          0xAF // GUICMD_LOCK_OFF
#define GMT_GUICMD_OPEN_SLOT_COVER   0xB1 // GUICMD_OPEN_SLOT_COVER
#define GMT_GUICMD_START_AS_CHECK    0xB6 // GUICMD_START_AS_CHECK

#define GMT_OLC_INFO_CHANGED         0xB7 // copyOlcDataToStorage uiCommand(%d)

/* Codes below are WRONG: DNE in R5 */
#define BGMT_LV                      -0xF3 // MILC, always LV.

//#define BGMT_PRESS_ZOOM_OUT          -0xF6
//#define BGMT_UNPRESS_ZOOM_OUT        -0xF7
#endif
