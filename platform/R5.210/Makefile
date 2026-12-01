MODEL = R5
FW_VERSION = 210

TOP_DIR = ../..

AUTOEXEC_BASE = 0x800000
FIR_BASE = 0x800120

FIRMWARE_ID = 0x80000421
MAIN_FIRMWARE_ADDR = 0xE0100000

# user_mem_start from cstart struct. Align to 0x10 up
RESTARTSTART = 0x198bc0 # 2.1.0: user_mem_start = (0x1983c7&~7)+0x800 stored by cstart @e0100146; confirmed by ML boot check in QEMU

# Cortex A9, binaries loaded as Thumb
CFLAGS_PLATFORM = -mthumb -mlong-calls
PLATFORM_ARCH = armv7-a

ML_BOOT_OBJ = boot-d678.o
ML_SRC_EXTRA_OBJS += $(BUILD_DIR)/function_overrides.o
ML_SRC_EXTRA_OBJS += $(BUILD_DIR)/r5_probe.o
ML_SRC_EXTRA_OBJS += $(BUILD_DIR)/r5_lvbuf.o
ML_SRC_EXTRA_OBJS += $(BUILD_DIR)/r5_layer.o
ML_SRC_EXTRA_OBJS += $(BUILD_DIR)/r5_rawlv.o
ML_SRC_EXTRA_OBJS += $(BUILD_DIR)/r5_mpulog.o
ML_SRC_EXTRA_OBJS += $(BUILD_DIR)/r5_qpanel.o
ML_SRC_EXTRA_OBJS += $(BUILD_DIR)/r5_qtest.o

# USB debugging: CHDK PTP protocol (memory read/write, file transfer, call).
# "override": platform/Makefile sets these to n after this point
override CONFIG_PTP = y
override CONFIG_PTP_CHDK = y

include ../Makefile
.DEFAULT_GOAL := $(BUILD_DIR)/cam_complete
