/**
 * R5 2.1.0: MPU message log (Debug > MPU message log), for building emulator
 * input / HLE from real traffic.
 *
 * Canon's InterCom::Siodriver keeps the last messages in two rings (found
 * 2026-12-01, setup 0xe0230c8e): send 50 x 0x100-byte buffers (pointer array
 * 0x12c590, tail at 0x10590, mpu_send 0xe0230d3c) and receive 80 (pointer
 * array 0x12c450, tail at 0x10588, filled by the SIO3 path 0xe02309b0).
 * Buffer: [2] = 1 while queued for sending, [3] padded size, [4..] message:
 * msg[0] padded size, msg[1] length, msg[2] class, msg[3] id (class 3 =
 * switches: 06 05 03 <sw id> <value> 00).
 *
 * No hooks: a task polls both tails every 2 ms and copies new messages into a
 * RAM log, saved to ML/LOGS/MPU.LOG every 2 s. When it starts (at boot if the
 * menu option is on) it first saves what is still in the rings, so the tail of
 * Canon's boot traffic is kept too. Messages are lost only if more than 50
 * sends / 80 receives arrive within 2 ms.
 */

#include "dryos.h"
#include "menu.h"
#include "config.h"

#ifdef CONFIG_R5

#define MPU_SEND_RING   ((uint8_t **)0x12c590)
#define MPU_SEND_N      50
#define MPU_SEND_TAIL   (*(volatile int *)0x10590)
#define MPU_RECV_RING   ((uint8_t **)0x12c450)
#define MPU_RECV_N      80
#define MPU_RECV_TAIL   (*(volatile int *)0x10588)

#define LOG_SIZE        (1024 * 1024)
#define LOG_FILE        "ML/LOGS/MPU.LOG"

static CONFIG_INT("debug.mpu_log", mpu_log_enabled, 0);
static char *log_buf;
static int log_len, log_saved_len, log_full;
static int n_send, n_recv;

static void log_msg(char dir, int idx, const uint8_t *buf, int us)
{
    if (log_full || !buf) return;
    const uint8_t *msg = buf + 4;
    int n = msg[0];
    if (n < 2 || n > 0xfc) n = msg[1] + 2;      /* fall back to the length byte */
    if (n > 0xfc) n = 0xfc;
    if (LOG_SIZE - log_len < 16 + 3 * n)
    {
        log_full = 1;
        log_len += snprintf(log_buf + log_len, LOG_SIZE - log_len, "# log full\n");
        return;
    }
    log_len += snprintf(log_buf + log_len, LOG_SIZE - log_len, "%d.%06d %c%02d", us / 1000000, us % 1000000, dir, idx);
    for (int i = 0; i < n; i++)
        log_len += snprintf(log_buf + log_len, LOG_SIZE - log_len, " %02x", msg[i]);
    log_buf[log_len++] = '\n';
}

static void log_save()
{
    if (log_len == log_saved_len) return;
    FILE *f = FIO_CreateFile(LOG_FILE);
    if (f)
    {
        FIO_WriteFile(f, log_buf, log_len);
        FIO_CloseFile(f);
        log_saved_len = log_len;
    }
}

static void mpu_log_task()
{
    log_buf = malloc(LOG_SIZE);
    if (!log_buf) return;
    log_len = snprintf(log_buf, LOG_SIZE,
        "# R5 MPU log (S = to MPU, R = from MPU; index = ring slot; bytes = message,\n"
        "# first = padded size, then length, class, id). Ring history first.\n");

    /* what is still in the rings (oldest first) */
    int us = (int)get_us_clock();
    int st = MPU_SEND_TAIL, rt = MPU_RECV_TAIL;
    log_len += snprintf(log_buf + log_len, LOG_SIZE - log_len, "# history\n");
    for (int i = 1; i <= MPU_SEND_N; i++) log_msg('S', (st + i) % MPU_SEND_N, MPU_SEND_RING[(st + i) % MPU_SEND_N], us);
    for (int i = 1; i <= MPU_RECV_N; i++) log_msg('R', (rt + i) % MPU_RECV_N, MPU_RECV_RING[(rt + i) % MPU_RECV_N], us);
    log_len += snprintf(log_buf + log_len, LOG_SIZE - log_len, "# live\n");

    int last_save = get_ms_clock();
    while (mpu_log_enabled && !log_full)
    {
        int s = MPU_SEND_TAIL, r = MPU_RECV_TAIL;
        us = (int)get_us_clock();
        while (st != s)
        {
            log_msg('S', st, MPU_SEND_RING[st], us);
            st = (st + 1) % MPU_SEND_N;
            n_send++;
        }
        while (rt != r)
        {
            log_msg('R', rt, MPU_RECV_RING[rt], us);
            rt = (rt + 1) % MPU_RECV_N;
            n_recv++;
        }
        if (get_ms_clock() - last_save > 2000)
        {
            log_save();
            last_save = get_ms_clock();
        }
        msleep(2);
    }
    log_save();
    free(log_buf);
    log_buf = 0;
}

static void mpu_log_start()
{
    if (!log_buf)
        task_create("mpu_log", 0x1a, 0x1000, mpu_log_task, 0);
}

static MENU_UPDATE_FUNC(mpu_log_update)
{
    if (log_buf)
        MENU_SET_WARNING(MENU_WARN_INFO, "Logging: %d sent, %d received, %d KB (" LOG_FILE ")",
                         n_send, n_recv, log_len / 1024);
    else
        MENU_SET_WARNING(MENU_WARN_INFO, "Logs MPU messages to " LOG_FILE "; stays on across restarts.");
}

static MENU_SELECT_FUNC(mpu_log_toggle)
{
    mpu_log_enabled = !mpu_log_enabled;
    if (mpu_log_enabled) mpu_log_start();
}

static struct menu_entry mpu_log_menu[] = {
    {
        .name   = "MPU message log",
        .priv   = &mpu_log_enabled,
        .max    = 1,
        .select = mpu_log_toggle,
        .update = mpu_log_update,
        .help   = "Record Canon's MPU messages (buttons, power, status) for emulator work.",
    },
};

static void mpu_log_init()
{
    menu_add("Debug", mpu_log_menu, COUNT(mpu_log_menu));
}

INIT_FUNC("mpu_log", mpu_log_init);

/* ML loads its config after the INIT_FUNCs: start at boot once it is known */
static void mpu_log_boot(void *unused)
{
    extern int ml_started;
    while (!ml_started) msleep(20);
    if (mpu_log_enabled) mpu_log_start();
}

TASK_CREATE("mpu_log_boot", mpu_log_boot, 0, 0x1e, 0x400);

#endif
