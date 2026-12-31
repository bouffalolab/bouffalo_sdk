#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

#include <FreeRTOS.h>
#include <semphr.h>
#include <task.h>

#include "board.h"
#include "bflb_core.h"
#include "bflb_mtimer.h"
#include "mm.h"
#include "shell.h"
#include "wave_player.h"
#if defined(CONFIG_PVMP3DEC)
#include "mp3_player.h"
#endif
#include "recorder.h"
#ifdef CONFIG_LIBFVAD
#include "fvad.h"
#endif

#if defined(CONFIG_FATFS) && CONFIG_FATFS && defined(CONFIG_FATFS_SDH_SDCARD) && CONFIG_FATFS_SDH_SDCARD && \
    defined(CONFIG_BSP_SDH_SD) && CONFIG_BSP_SDH_SD
#include "fatfs_diskio_register.h"
#include "ff.h"
#include <stream_buffer.h>
#define RECORDER_ENABLE_SD_STORE 1
#else
#define RECORDER_ENABLE_SD_STORE 0
#endif

#define RECORDER_ENABLE_VAD      1

#define REC_VAD_MODE             2
#define REC_VAD_FRAME_MS         10U
#define REC_VAD_SETTLE_MS           100U
#define REC_VAD_MAX_FRAME_SAMPLES 480U /* 48 kHz * 10 ms */

#define REC_SD_MOUNT_PATH         "/sd"
#define REC_SD_RECORD_DIR         "/sd/records"
#define REC_SD_INDEX_PATH         REC_SD_RECORD_DIR "/RECLIST.TXT"
#define REC_SD_MKFS_WORKBUF_ALIGN 64U
#define REC_SD_MKFS_WORKBUF_SIZE  (FF_MAX_SS * 16U)
#define REC_SD_STORE_DEFAULT_ENABLE 1U
#define REC_SD_LIST_DEFAULT_LIMIT 32U
#define REC_SD_BLOCK_BYTES \
    ((WAVE_PLAYER_REC_MAX_FS_HZ * WAVE_PLAYER_REC_FRAME_MS / 1000U) * WAVE_PLAYER_REC_CHANNELS * sizeof(int16_t))
/* Absorb long SD allocation/write stalls without holding a DMA capture buffer. */
#define REC_SD_QUEUE_BYTES (30U * REC_SD_BLOCK_BYTES)
#if (WAVE_PLAYER_FIX_SAMPLE_RATE > 0U)
#define REC_SD_RAW_FALLBACK_HZ    ((uint32_t)WAVE_PLAYER_FIX_SAMPLE_RATE)
#else
#define REC_SD_RAW_FALLBACK_HZ    16000U
#endif

typedef struct {
    SemaphoreHandle_t lock;
    uint32_t cb_count;
    uint32_t cb_lock_busy_drop_count;
    uint32_t cb_max_us;
    uint32_t cb_over_2ms_count;
    uint32_t cb_over_frame_count;
    uint32_t cb_peak_abs_max;
    uint32_t cb_clip_sample_count;
#if RECORDER_ENABLE_SD_STORE
    SemaphoreHandle_t sd_lock;
    StaticStreamBuffer_t sd_stream;
    StreamBufferHandle_t sd_queue;
    TaskHandle_t sd_task;
    volatile bool sd_accepting;
    bool sd_queue_overflow;
    bool sd_write_error;
    uint32_t sd_queue_peak;
    FATFS fs;
    bool sd_driver_ready;
    bool sd_init_done;
    bool sd_fs_ready;
    bool sd_store_enabled;
    FIL wav_file;
    bool wav_file_open;
    char wav_path[64];
    uint32_t wav_seq;
    uint32_t wav_sample_rate_hz;
    uint8_t wav_channels;
    uint32_t wav_data_bytes;
    uint32_t sd_write_calls;
    uint32_t sd_write_max_us;
    uint32_t sd_write_fail_count;
    uint32_t sd_write_bytes_total;
#endif
#ifdef CONFIG_LIBFVAD
    Fvad *vad;
    uint32_t vad_sample_rate_hz;
    uint32_t vad_frame_samples;
    uint32_t vad_frame_fill;
    uint32_t vad_settle_frames;
    uint32_t vad_settle_skipped;
    int16_t vad_frame_buf[REC_VAD_MAX_FRAME_SAMPLES];
    bool speech_active;
    uint32_t vad_total_frames;
    uint32_t vad_speech_frames;
    uint32_t vad_silence_frames;
    uint32_t vad_err_frames;
    uint32_t vad_speech_start_events;
    uint32_t vad_speech_end_events;
#endif
} recorder_store_ctx_t;

static recorder_store_ctx_t g_rec_store = { 0 };

#if RECORDER_ENABLE_SD_STORE
static const MKFS_PARM g_rec_sd_mkfs_param = {
    .fmt = FM_FAT32,
    .n_fat = 1,
    .align = 0,
    .n_root = 0,
    .au_size = 0,
};

#ifdef CONFIG_PSRAM
ATTR_NOINIT_PSRAM_SECTION
#endif
static uint8_t g_sd_pcm_queue[REC_SD_QUEUE_BYTES + 1U];
static void rec_sd_drain_locked(bool finish);
static void rec_sd_close_wav_locked(void);
static void rec_sd_manifest_append_locked(const char *path);

static const char *rec_sd_fs_type_str(uint8_t fs_type)
{
    switch (fs_type) {
        case FS_FAT12:
            return "FAT12";
        case FS_FAT16:
            return "FAT16";
        case FS_FAT32:
            return "FAT32";
        case FS_EXFAT:
            return "exFAT";
        default:
            return "unknown";
    }
}
#endif

#ifdef CONFIG_LIBFVAD
static void rec_vad_diag_reset_locked(void)
{
    g_rec_store.vad_total_frames = 0U;
    g_rec_store.vad_settle_skipped = 0U;
    g_rec_store.vad_speech_frames = 0U;
    g_rec_store.vad_silence_frames = 0U;
    g_rec_store.vad_err_frames = 0U;
    g_rec_store.vad_speech_start_events = 0U;
    g_rec_store.vad_speech_end_events = 0U;
}
#endif

static void rec_diag_reset_locked(void)
{
    g_rec_store.cb_count = 0U;
    g_rec_store.cb_lock_busy_drop_count = 0U;
    g_rec_store.cb_max_us = 0U;
    g_rec_store.cb_over_2ms_count = 0U;
    g_rec_store.cb_over_frame_count = 0U;
    g_rec_store.cb_peak_abs_max = 0U;
    g_rec_store.cb_clip_sample_count = 0U;
#if RECORDER_ENABLE_SD_STORE
    g_rec_store.sd_queue_peak = 0U;
    g_rec_store.sd_write_calls = 0U;
    g_rec_store.sd_write_max_us = 0U;
    g_rec_store.sd_write_fail_count = 0U;
    g_rec_store.sd_write_bytes_total = 0U;
#endif
#ifdef CONFIG_LIBFVAD
    rec_vad_diag_reset_locked();
#endif
}

#if RECORDER_ENABLE_SD_STORE
static const char *rec_sd_mount_error_str(FRESULT ret)
{
    switch (ret) {
        case FR_OK:
            return "ok";
        case FR_NO_FILESYSTEM:
            return "no FAT filesystem";
        case FR_NO_PATH:
            return "path missing";
        case FR_INVALID_DRIVE:
            return "invalid drive";
        case FR_DISK_ERR:
            return "disk io error";
        case FR_NOT_READY:
            return "device not ready";
        case FR_INT_ERR:
            return "fatfs internal error";
        case FR_NOT_ENOUGH_CORE:
            return "out of memory";
        default:
            return "unknown";
    }
}

static void rec_sd_print_mount_hint(FRESULT ret)
{
    if (ret == FR_NO_FILESYSTEM) {
        printf("[REC] SD mount failed: no valid FAT filesystem on %s (ret=%d)\r\n", REC_SD_MOUNT_PATH, (int)ret);
#if FF_FS_EXFAT
        printf("[REC] This build supports FAT12/16/32 and exFAT.\r\n");
#else
        printf("[REC] This build supports FAT12/16/32 only; exFAT/NTFS cards will fail.\r\n");
#endif
        printf("[REC] Common causes: blank card, exFAT card, unsupported partition table, damaged filesystem.\r\n");
        printf("[REC] You can reformat to FAT32 on PC, or run `rec_sd_format confirm` here (ERASES ALL DATA).\r\n");
        return;
    }

    printf("[REC] SD mount failed: %s (ret=%d)\r\n", rec_sd_mount_error_str(ret), (int)ret);
    if (ret == FR_NOT_ENOUGH_CORE) {
        printf("[REC] FatFs could not allocate working memory during mount.\r\n");
    }
}

static void rec_sd_prepare_driver_locked(void)
{
    if (g_rec_store.sd_driver_ready) {
        return;
    }

    board_sdh_gpio_init();
    fatfs_sdh_driver_register();
    g_rec_store.sd_driver_ready = true;
}

static void rec_sd_unmount_locked(void)
{
    rec_sd_close_wav_locked();
    (void)f_mount(NULL, REC_SD_MOUNT_PATH, 0);
    g_rec_store.sd_fs_ready = false;
    g_rec_store.sd_init_done = false;
    g_rec_store.wav_sample_rate_hz = 0U;
    g_rec_store.wav_data_bytes = 0U;
}

static uint32_t rec_u32_min(uint32_t a, uint32_t b)
{
    return (a < b) ? a : b;
}

static void rec_sd_resolve_path(const char *path, char *resolved, size_t resolved_size)
{
    if (resolved == NULL || resolved_size == 0U) {
        return;
    }

    resolved[0] = '\0';
    if (path == NULL || path[0] == '\0') {
        return;
    }

    if (path[0] == '/') {
        (void)snprintf(resolved, resolved_size, "%s", path);
        return;
    }

    if (strncmp(path, "sd/", 3) == 0) {
        (void)snprintf(resolved, resolved_size, "/%s", path);
        return;
    }

    if (strncmp(path, "records/", 8) == 0) {
        (void)snprintf(resolved, resolved_size, "%s/%s", REC_SD_MOUNT_PATH, path);
        return;
    }

    if (strchr(path, '/') == NULL) {
        (void)snprintf(resolved, resolved_size, "%s/%s", REC_SD_RECORD_DIR, path);
        return;
    }

    (void)snprintf(resolved, resolved_size, "%s/%s", REC_SD_MOUNT_PATH, path);
}

static bool rec_is_seq_wav_name(const char *name, uint32_t *seq)
{
    const char *dot;
    const char *p;
    const char *base;
    const char *digits;

    if (name == NULL || seq == NULL) {
        return false;
    }

    base = strrchr(name, '/');
    base = (base != NULL) ? (base + 1) : name;
    dot = strrchr(base, '.');
    if (dot == NULL || strcasecmp(dot, ".wav") != 0) {
        return false;
    }

    if (strncmp(base, "rec_", 4) == 0) {
        digits = base + 4;
    } else if ((*base == 'r' || *base == 'R') && isdigit((unsigned char)base[1])) {
        digits = base + 1;
    } else {
        return false;
    }

    if (dot <= digits) {
        return false;
    }

    for (p = digits; p < dot; p++) {
        if (!isdigit((unsigned char)*p)) {
            return false;
        }
    }

    *seq = (uint32_t)strtoul(digits, NULL, 10);
    return true;
}

static bool rec_is_wav_file_name(const char *name)
{
    const char *base;
    const char *dot;

    if (name == NULL) {
        return false;
    }

    base = strrchr(name, '/');
    base = (base != NULL) ? (base + 1) : name;
    dot = strrchr(base, '.');
    if (dot == NULL || dot == base) {
        return false;
    }

    return strcasecmp(dot, ".wav") == 0;
}

static int rec_sd_scan_dir_next_seq_locked(void)
{
    DIR dir;
    FILINFO fno;
    FRESULT ret;
    uint32_t max_seq = 0U;
    bool found = false;

    ret = f_opendir(&dir, REC_SD_RECORD_DIR);
    if (ret != FR_OK) {
        g_rec_store.wav_seq = 0U;
        return -1;
    }

    while (f_readdir(&dir, &fno) == FR_OK) {
        uint32_t seq = 0U;

        if (fno.fname[0] == '\0') {
            break;
        }
        if ((fno.fattrib & AM_DIR) != 0U) {
            continue;
        }
        if (!rec_is_seq_wav_name(fno.fname, &seq)) {
            continue;
        }
        if (!found || seq > max_seq) {
            max_seq = seq;
            found = true;
        }
    }

    (void)f_closedir(&dir);
    g_rec_store.wav_seq = found ? (max_seq + 1U) : 0U;
    return 0;
}

static uint16_t rec_wav_get_le16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rec_wav_get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

typedef struct {
    uint32_t sample_rate_hz;
    uint16_t channels;
    uint16_t bits_per_sample;
    uint32_t data_offset;
    uint32_t data_size;
} rec_wav_info_t;

static void rec_wav_put_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xffU);
    p[1] = (uint8_t)((v >> 8) & 0xffU);
}

static void rec_wav_put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xffU);
    p[1] = (uint8_t)((v >> 8) & 0xffU);
    p[2] = (uint8_t)((v >> 16) & 0xffU);
    p[3] = (uint8_t)((v >> 24) & 0xffU);
}

static int rec_wav_write_header_locked(FIL *fp, uint32_t sample_rate_hz, uint16_t channels, uint16_t bits_per_sample,
                                       uint32_t data_bytes)
{
    if (fp == NULL || sample_rate_hz == 0U || channels == 0U || bits_per_sample == 0U) {
        return -1;
    }

    uint8_t hdr[44];
    UINT bw = 0;
    uint16_t block_align = (uint16_t)(channels * (bits_per_sample / 8U));
    uint32_t byte_rate = sample_rate_hz * (uint32_t)block_align;
    uint32_t riff_size = 36U + data_bytes;

    memcpy(&hdr[0], "RIFF", 4);
    rec_wav_put_le32(&hdr[4], riff_size);
    memcpy(&hdr[8], "WAVE", 4);
    memcpy(&hdr[12], "fmt ", 4);
    rec_wav_put_le32(&hdr[16], 16U);
    rec_wav_put_le16(&hdr[20], 1U);
    rec_wav_put_le16(&hdr[22], channels);
    rec_wav_put_le32(&hdr[24], sample_rate_hz);
    rec_wav_put_le32(&hdr[28], byte_rate);
    rec_wav_put_le16(&hdr[32], block_align);
    rec_wav_put_le16(&hdr[34], bits_per_sample);
    memcpy(&hdr[36], "data", 4);
    rec_wav_put_le32(&hdr[40], data_bytes);

    if (f_lseek(fp, 0) != FR_OK) {
        return -1;
    }
    if (f_write(fp, hdr, sizeof(hdr), &bw) != FR_OK || bw != sizeof(hdr)) {
        return -1;
    }
    return 0;
}

static void rec_sd_close_wav_locked(void)
{
    bool finalize_ok = true;

    if (!g_rec_store.wav_file_open) {
        return;
    }

    taskENTER_CRITICAL();
    g_rec_store.sd_accepting = false;
    taskEXIT_CRITICAL();
    rec_sd_drain_locked(true);
    (void)xStreamBufferReset(g_rec_store.sd_queue);
    if (g_rec_store.sd_queue_overflow) {
        printf("[REC] SD queue overflow, recording file is incomplete\r\n");
    }

    if (rec_wav_write_header_locked(&g_rec_store.wav_file, g_rec_store.wav_sample_rate_hz, g_rec_store.wav_channels, 16U,
                                    g_rec_store.wav_data_bytes) != 0) {
        printf("[REC] update wav header failed\r\n");
        finalize_ok = false;
    }
    if (f_sync(&g_rec_store.wav_file) != FR_OK) {
        printf("[REC] sync wav failed\r\n");
        finalize_ok = false;
    }
    if (f_close(&g_rec_store.wav_file) != FR_OK) {
        printf("[REC] close wav failed\r\n");
        finalize_ok = false;
    }

    g_rec_store.wav_file_open = false;
    if (finalize_ok && g_rec_store.wav_path[0] != '\0') {
        rec_sd_manifest_append_locked(g_rec_store.wav_path);
    }
    g_rec_store.wav_path[0] = '\0';
    g_rec_store.wav_sample_rate_hz = 0U;
    g_rec_store.wav_data_bytes = 0U;
}

static void rec_sd_manifest_append_locked(const char *path)
{
    FIL *fp = &g_rec_store.wav_file;
    UINT bw = 0;
    FRESULT ret;
    char line[96];
    int line_len;

    if (path == NULL || path[0] == '\0' || !g_rec_store.sd_fs_ready) {
        return;
    }

    ret = f_open(fp, REC_SD_INDEX_PATH, FA_OPEN_APPEND | FA_WRITE);
    if (ret == FR_NO_FILE) {
        ret = f_open(fp, REC_SD_INDEX_PATH, FA_CREATE_NEW | FA_WRITE);
    }
    if (ret != FR_OK) {
        printf("[REC] append %s failed: %d\r\n", REC_SD_INDEX_PATH, (int)ret);
        return;
    }

    line_len = snprintf(line, sizeof(line), "%s\r\n", path);
    if (line_len <= 0) {
        (void)f_close(fp);
        return;
    }
    if ((size_t)line_len >= sizeof(line)) {
        line_len = (int)(sizeof(line) - 1U);
        line[line_len++] = '\n';
    }

    ret = f_write(fp, line, (UINT)line_len, &bw);
    if (ret != FR_OK || bw != (UINT)line_len) {
        printf("[REC] write %s failed: ret=%d bw=%u exp=%d\r\n", REC_SD_INDEX_PATH, (int)ret, (unsigned int)bw, line_len);
    }
    (void)f_close(fp);
}

static void rec_sd_finish_active_wav_locked(void)
{
    if (!g_rec_store.wav_file_open) {
        return;
    }
    rec_sd_close_wav_locked();
}

static void rec_sd_update_next_seq_locked(void)
{
    FIL fp;
    UINT br = 0;
    FRESULT ret;
    char line[96];
    uint32_t line_len = 0U;
    uint8_t ch = 0U;
    uint32_t max_seq = 0U;
    bool found = false;

    ret = f_open(&fp, REC_SD_INDEX_PATH, FA_READ);
    if (ret == FR_OK) {
        while (f_read(&fp, &ch, 1U, &br) == FR_OK && br == 1U) {
            if (ch == '\r') {
                continue;
            }
            if (ch != '\n') {
                if (line_len + 1U < sizeof(line)) {
                    line[line_len++] = (char)ch;
                }
                continue;
            }

            if (line_len > 0U) {
                uint32_t seq = 0U;
                line[line_len] = '\0';
                if (rec_is_seq_wav_name(line, &seq)) {
                    if (!found || seq > max_seq) {
                        max_seq = seq;
                        found = true;
                    }
                }
                line_len = 0U;
            }
        }

        if (line_len > 0U) {
            uint32_t seq = 0U;
            line[line_len] = '\0';
            if (rec_is_seq_wav_name(line, &seq)) {
                if (!found || seq > max_seq) {
                    max_seq = seq;
                    found = true;
                }
            }
        }

        (void)f_close(&fp);
        if (found) {
            g_rec_store.wav_seq = max_seq + 1U;
            return;
        }
    }

    (void)rec_sd_scan_dir_next_seq_locked();
}

static int rec_sd_try_init_locked(bool force_retry)
{
    if (g_rec_store.sd_init_done && !force_retry) {
        return g_rec_store.sd_fs_ready ? 0 : -1;
    }

    rec_sd_prepare_driver_locked();

    if (force_retry) {
        rec_sd_unmount_locked();
    }

    g_rec_store.sd_init_done = true;
    FRESULT ret = f_mount(&g_rec_store.fs, REC_SD_MOUNT_PATH, 1);
    if (ret != FR_OK) {
        rec_sd_print_mount_hint(ret);
        g_rec_store.sd_fs_ready = false;
        return -1;
    }

    ret = f_mkdir(REC_SD_RECORD_DIR);
    if (ret != FR_OK && ret != FR_EXIST) {
        printf("[REC] SD init failed: mkdir %s ret=%d, storage disabled\r\n", REC_SD_RECORD_DIR, (int)ret);
        g_rec_store.sd_fs_ready = false;
        return -1;
    }

    g_rec_store.sd_fs_ready = true;
    rec_sd_update_next_seq_locked();
    printf("[REC] SD ready: fs=%s next file seq=%lu\r\n", rec_sd_fs_type_str(g_rec_store.fs.fs_type),
           (unsigned long)g_rec_store.wav_seq);
    return 0;
}

static int rec_sd_format_locked(void)
{
    void *mkfs_workbuf;
    FRESULT ret;

    rec_sd_prepare_driver_locked();
    rec_sd_unmount_locked();

    printf("[REC] formatting %s as FAT32, this may take a while...\r\n", REC_SD_MOUNT_PATH);

    mkfs_workbuf = kmemalign(REC_SD_MKFS_WORKBUF_SIZE, REC_SD_MKFS_WORKBUF_ALIGN);
    if (mkfs_workbuf == NULL) {
        printf("[REC] format failed: mkfs workbuf alloc %u bytes align %u failed\r\n",
               (unsigned)REC_SD_MKFS_WORKBUF_SIZE, (unsigned)REC_SD_MKFS_WORKBUF_ALIGN);
        return -1;
    }

    ret = f_mkfs(REC_SD_MOUNT_PATH, &g_rec_sd_mkfs_param, mkfs_workbuf, REC_SD_MKFS_WORKBUF_SIZE);
    kfree(mkfs_workbuf);
    if (ret != FR_OK) {
        printf("[REC] format failed: %s (ret=%d)\r\n", rec_sd_mount_error_str(ret), (int)ret);
        return -1;
    }

    printf("[REC] format done, remounting...\r\n");
    return rec_sd_try_init_locked(true);
}

static int rec_sd_open_next_wav_locked(uint32_t sample_rate_hz, uint8_t channels)
{
    if (sample_rate_hz == 0U) {
        return -1;
    }
    if (!g_rec_store.sd_fs_ready) {
        return -1;
    }

    char path[64];
    FRESULT ret;
    UINT attempt;
    uint32_t pass;

    for (pass = 0U; pass < 2U; pass++) {
        for (attempt = 0; attempt < 1000U; attempt++) {
            (void)snprintf(path, sizeof(path), REC_SD_RECORD_DIR "/rec_%06lu.wav", (unsigned long)g_rec_store.wav_seq);
            ret = f_open(&g_rec_store.wav_file, path, FA_CREATE_NEW | FA_WRITE);
            if (ret == FR_EXIST) {
                g_rec_store.wav_seq++;
                continue;
            }
            if (ret != FR_OK) {
                printf("[REC] open %s failed: %d\r\n", path, (int)ret);
                return -1;
            }

            if (rec_wav_write_header_locked(&g_rec_store.wav_file, sample_rate_hz, channels, 16U, 0U) != 0) {
                printf("[REC] write wav header failed: %s\r\n", path);
                (void)f_close(&g_rec_store.wav_file);
                (void)f_unlink(path);
                return -1;
            }

            g_rec_store.wav_file_open = true;
            strncpy(g_rec_store.wav_path, path, sizeof(g_rec_store.wav_path) - 1U);
            g_rec_store.wav_path[sizeof(g_rec_store.wav_path) - 1U] = '\0';
            g_rec_store.wav_sample_rate_hz = sample_rate_hz;
            g_rec_store.wav_channels = channels;
            g_rec_store.wav_data_bytes = 0U;
            g_rec_store.sd_queue_overflow = false;
            g_rec_store.sd_write_error = false;
            taskENTER_CRITICAL();
            g_rec_store.sd_accepting = true;
            taskEXIT_CRITICAL();
            g_rec_store.wav_seq++;
            return 0;
        }

        if (pass == 0U && rec_sd_scan_dir_next_seq_locked() == 0) {
            continue;
        }
    }

    printf("[REC] no available rec_xxxxxx.wav slot\r\n");
    return -1;
}

static void rec_sd_drain_locked(bool finish)
{
    static uint8_t pcm[4U * REC_SD_BLOCK_BYTES] __attribute__((aligned(4)));
    uint32_t frame_bytes = g_rec_store.wav_channels * sizeof(int16_t);
    uint32_t chunk_bytes = sizeof(pcm) / frame_bytes * frame_bytes;

    while (!g_rec_store.sd_write_error) {
        size_t available = xStreamBufferBytesAvailable(g_rec_store.sd_queue);
        if (available == 0U || (!finish && available < chunk_bytes)) {
            break;
        }
        uint32_t bytes = xStreamBufferReceive(g_rec_store.sd_queue, pcm, chunk_bytes, 0);
        /* Keep the 44-byte header and complete audio frames below 4 GiB. */
        if (bytes > UINT32_MAX - 44U - g_rec_store.wav_data_bytes) {
            printf("[REC] WAV file size limit reached, stop SD store\r\n");
            g_rec_store.sd_write_error = true;
            break;
        }

        UINT bw = 0;
        uint64_t start_us = bflb_mtimer_get_time_us();
        FRESULT result = f_write(&g_rec_store.wav_file, pcm, bytes, &bw);
        uint32_t write_us = (uint32_t)(bflb_mtimer_get_time_us() - start_us);
        g_rec_store.sd_write_calls++;
        if (write_us > g_rec_store.sd_write_max_us) {
            g_rec_store.sd_write_max_us = write_us;
        }
        uint32_t written = bw / frame_bytes * frame_bytes;
        g_rec_store.wav_data_bytes += written;
        g_rec_store.sd_write_bytes_total += written;
        if (result != FR_OK || bw != bytes) {
            printf("[REC] write failed ret=%d bw=%u exp=%lu\r\n", (int)result, (unsigned int)bw, (unsigned long)bytes);
            g_rec_store.sd_write_fail_count++;
            g_rec_store.sd_write_error = true;
            g_rec_store.sd_fs_ready = false;
            printf("[REC] disable SD store after write error\r\n");
        }
    }
}

static void rec_sd_writer(void *arg)
{
    (void)arg;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        xSemaphoreTake(g_rec_store.sd_lock, portMAX_DELAY);
        if (g_rec_store.wav_file_open) {
            rec_sd_drain_locked(false);
            if (g_rec_store.sd_write_error) {
                rec_sd_close_wav_locked();
            }
        }
        xSemaphoreGive(g_rec_store.sd_lock);
    }
}

static void rec_sd_queue_frame(const wave_player_rec_frame_t *frame)
{
    static int16_t muted_pcm[REC_SD_BLOCK_BYTES / sizeof(int16_t)];
    if (!g_rec_store.sd_accepting) {
        return;
    }

    const int16_t *samples = frame->samples;
    uint32_t bytes = frame->samples_per_channel * frame->channels * sizeof(int16_t);
    if (bytes > sizeof(muted_pcm)) {
        return;
    }
    if (frame->muted_mic_mask != 0U) {
        memcpy(muted_pcm, samples, bytes);
        for (uint32_t i = 0; i < frame->samples_per_channel; ++i) {
            for (uint8_t c = 0; c < frame->channels; ++c) {
                if (frame->muted_mic_mask & (1U << c)) {
                    muted_pcm[i * frame->channels + c] = 0;
                }
            }
        }
        samples = muted_pcm;
    }

    taskENTER_CRITICAL();
    if (g_rec_store.sd_accepting && frame->sample_rate_hz == g_rec_store.wav_sample_rate_hz &&
        frame->channels == g_rec_store.wav_channels) {
        size_t space = xStreamBufferSpacesAvailable(g_rec_store.sd_queue);
        if (space < bytes) {
            /* Stop at the first missing block rather than joining unrelated PCM. */
            g_rec_store.sd_queue_overflow = true;
            g_rec_store.sd_accepting = false;
        } else {
            (void)xStreamBufferSend(g_rec_store.sd_queue, samples, bytes, 0);
            uint32_t used = REC_SD_QUEUE_BYTES - space + bytes;
            if (used > g_rec_store.sd_queue_peak) {
                g_rec_store.sd_queue_peak = used;
            }
        }
    }
    taskEXIT_CRITICAL();
    xTaskNotifyGive(g_rec_store.sd_task);
}

static int rec_sd_rm_all_locked(void)
{
    DIR dir;
    FILINFO fno;
    FRESULT ret;
    uint32_t removed = 0U;
    char path[96];

    if (!g_rec_store.sd_fs_ready) {
        printf("rec_rm_all: SD not ready\r\n");
        return -1;
    }

    rec_sd_finish_active_wav_locked();

    ret = f_opendir(&dir, REC_SD_RECORD_DIR);
    if (ret != FR_OK) {
        printf("rec_rm_all: open dir failed: %d\r\n", (int)ret);
        return -1;
    }

    while (f_readdir(&dir, &fno) == FR_OK) {
        if (fno.fname[0] == '\0') {
            break;
        }
        if ((fno.fattrib & AM_DIR) != 0U || !rec_is_wav_file_name(fno.fname)) {
            continue;
        }
        (void)snprintf(path, sizeof(path), REC_SD_RECORD_DIR "/%s", fno.fname);
        if (f_unlink(path) == FR_OK) {
            removed++;
        }
    }

    (void)f_closedir(&dir);
    (void)f_unlink(REC_SD_INDEX_PATH);
    g_rec_store.wav_seq = 0U;
    printf("rec_rm_all: removed %lu file(s)\r\n", (unsigned long)removed);
    return 0;
}

static int rec_wav_parse_header_locked(FIL *fp, rec_wav_info_t *info)
{
    uint8_t hdr[12];
    UINT br = 0;
    bool got_fmt = false;
    bool got_data = false;
    uint16_t audio_fmt = 0U;

    if (fp == NULL || info == NULL) {
        return -1;
    }

    memset(info, 0, sizeof(*info));
    if (f_lseek(fp, 0) != FR_OK) {
        return -1;
    }
    if (f_read(fp, hdr, sizeof(hdr), &br) != FR_OK || br != sizeof(hdr)) {
        return -1;
    }
    if (memcmp(&hdr[0], "RIFF", 4) != 0 || memcmp(&hdr[8], "WAVE", 4) != 0) {
        return -1;
    }

    while (1) {
        uint8_t chdr[8];
        uint32_t csize;
        FSIZE_t next_pos;

        if (f_read(fp, chdr, sizeof(chdr), &br) != FR_OK || br != sizeof(chdr)) {
            return -1;
        }
        csize = rec_wav_get_le32(&chdr[4]);
        next_pos = f_tell(fp) + (FSIZE_t)csize + (FSIZE_t)(csize & 1U);

        if (memcmp(&chdr[0], "fmt ", 4) == 0) {
            uint8_t fmt[16];
            if (csize < 16U) {
                return -1;
            }
            if (f_read(fp, fmt, sizeof(fmt), &br) != FR_OK || br != sizeof(fmt)) {
                return -1;
            }
            audio_fmt = rec_wav_get_le16(&fmt[0]);
            info->channels = rec_wav_get_le16(&fmt[2]);
            info->sample_rate_hz = rec_wav_get_le32(&fmt[4]);
            info->bits_per_sample = rec_wav_get_le16(&fmt[14]);
            got_fmt = true;
        } else if (memcmp(&chdr[0], "data", 4) == 0) {
            info->data_offset = (uint32_t)f_tell(fp);
            info->data_size = csize;
            got_data = true;
        }

        if (f_lseek(fp, next_pos) != FR_OK) {
            return -1;
        }

        if (got_fmt && got_data) {
            break;
        }
    }

    if (!got_fmt || !got_data) {
        return -1;
    }
    if (audio_fmt != 1U) {
        return -1;
    }
    if (info->bits_per_sample != 16U) {
        return -1;
    }
    if (info->channels < 1U) {
        return -1;
    }
    if (info->sample_rate_hz == 0U) {
        return -1;
    }
    return 0;
}

static int rec_sd_list_files_locked(uint32_t limit)
{
    DIR dir;
    FILINFO fno;
    FRESULT ret;
    uint32_t cnt = 0U;
    bool truncated = false;
    char active_path[sizeof(g_rec_store.wav_path)];
    bool active_open = false;
    bool active_seen = false;
    char path[96];

    if (!g_rec_store.sd_fs_ready) {
        printf("rec_ls: SD not ready\r\n");
        return -1;
    }

    if (g_rec_store.wav_file_open && g_rec_store.wav_path[0] != '\0') {
        memcpy(active_path, g_rec_store.wav_path, sizeof(active_path));
        active_open = true;
    } else {
        active_path[0] = '\0';
    }

    ret = f_opendir(&dir, REC_SD_RECORD_DIR);
    if (ret != FR_OK) {
        printf("rec_ls: open dir failed: %d\r\n", (int)ret);
        return -1;
    }

    while (f_readdir(&dir, &fno) == FR_OK) {
        if (fno.fname[0] == '\0') {
            break;
        }
        if ((fno.fattrib & AM_DIR) != 0U || !rec_is_wav_file_name(fno.fname)) {
            continue;
        }
        (void)snprintf(path, sizeof(path), REC_SD_RECORD_DIR "/%s", fno.fname);
        if (active_open && strcmp(path, active_path) == 0) {
            printf("%s [open]\r\n", path);
            active_seen = true;
        } else {
            printf("%s\r\n", path);
        }
        cnt++;
        if (limit != 0U && cnt >= limit) {
            truncated = true;
            break;
        }
    }

    (void)f_closedir(&dir);

    if (!truncated && active_open && !active_seen) {
        if (limit == 0U || cnt < limit) {
            printf("%s [open]\r\n", active_path);
            cnt++;
        } else {
            truncated = true;
        }
    }

    if (truncated) {
        printf("rec_ls: showing first %lu file(s), use `rec_ls all` to continue scanning\r\n", (unsigned long)cnt);
    } else {
        printf("rec_ls: %lu file(s)\r\n", (unsigned long)cnt);
    }
    return 0;
}

typedef struct {
    FIL file;
    rec_wav_info_t wav;
    int slot;
    bool rec_enable_after_done;
} rec_sd_play_cfg_t;

static void rec_sd_play_source(void *arg)
{
    rec_sd_play_cfg_t *cfg = (rec_sd_play_cfg_t *)arg;
    uint32_t frame_bytes = (uint32_t)cfg->wav.channels * sizeof(int16_t);
    uint32_t remain = cfg->wav.data_size;
    int16_t io_buf[256];

    (void)xSemaphoreTake(g_rec_store.sd_lock, portMAX_DELAY);
    while (remain >= frame_bytes && wave_player_is_running()) {
        UINT br = 0;
        uint32_t to_read = rec_u32_min((uint32_t)sizeof(io_buf), remain);
        uint32_t play_bytes;

        to_read -= to_read % frame_bytes;
        if (f_read(&cfg->file, io_buf, (UINT)to_read, &br) != FR_OK) {
            printf("rec_file_play: read failed\r\n");
            break;
        }
        if (br == 0U) {
            break;
        }

        play_bytes = ((uint32_t)br / frame_bytes) * frame_bytes;
        if (cfg->slot >= 0) {
            uint32_t frames = play_bytes / frame_bytes;
            for (uint32_t i = 0U; i < frames; i++) {
                io_buf[i] = io_buf[i * cfg->wav.channels + (uint32_t)cfg->slot];
            }
            play_bytes = frames * sizeof(int16_t);
        }
        uint32_t sent = 0U;
        while (sent < play_bytes && wave_player_is_running()) {
            sent += wave_player_feed_blocking((uint8_t *)io_buf + sent, play_bytes - sent);
            if (sent < play_bytes) {
                vTaskDelay(1);
            }
        }
        if (sent != play_bytes) {
            break;
        }
        remain -= (uint32_t)br;
    }

    if (remain < frame_bytes) {
        wave_player_drain();
    }
    /* Release the file lock before stop can run the recording-finalize hook. */
    (void)f_close(&cfg->file);
    xSemaphoreGive(g_rec_store.sd_lock);
    wave_player_stop();
    (void)wave_record_enable(cfg->rec_enable_after_done);
    kfree(cfg);
}

static int rec_sd_play_file_locked(const char *path, int slot, bool rec_enable_after_done)
{
    FRESULT ret;
    uint32_t frame_bytes;
    uint8_t probe_hdr[12];
    char resolved_path[96];

    if (path == NULL || path[0] == '\0') {
        return -1;
    }
    if (!g_rec_store.sd_fs_ready) {
        printf("rec_file_play: SD not ready\r\n");
        return -1;
    }

    rec_sd_resolve_path(path, resolved_path, sizeof(resolved_path));
    if (resolved_path[0] == '\0') {
        printf("rec_file_play: bad path\r\n");
        return -1;
    }

    rec_sd_play_cfg_t *cfg = kmemalign(sizeof(*cfg), 64U);
    if (cfg == NULL) {
        return -1;
    }
    FIL *fp = &cfg->file;
    rec_wav_info_t *wav = &cfg->wav;
    cfg->slot = slot;
    cfg->rec_enable_after_done = rec_enable_after_done;
    ret = f_open(fp, resolved_path, FA_READ);
    if (ret != FR_OK) {
        printf("rec_file_play: open %s failed: %d\r\n", resolved_path, (int)ret);
        kfree(cfg);
        return -1;
    }

    if (rec_wav_parse_header_locked(fp, wav) != 0) {
        FSIZE_t file_size = f_size(fp);
        UINT probe_br = 0;
        FSIZE_t raw_offset = 0U;

        if (f_lseek(fp, 0) != FR_OK) {
            printf("rec_file_play: unsupported wav: %s\r\n", resolved_path);
            goto fail;
        }
        if (f_read(fp, probe_hdr, sizeof(probe_hdr), &probe_br) == FR_OK && probe_br == sizeof(probe_hdr) &&
            memcmp(&probe_hdr[0], "RIFF", 4) == 0 && memcmp(&probe_hdr[8], "WAVE", 4) == 0 && file_size > 44U) {
            raw_offset = 44U;
        }
        if (file_size <= raw_offset + sizeof(int16_t)) {
            printf("rec_file_play: unsupported wav: %s\r\n", resolved_path);
            goto fail;
        }

        wav->channels = 1U;
        wav->bits_per_sample = 16U;
        wav->sample_rate_hz = REC_SD_RAW_FALLBACK_HZ;
        wav->data_offset = (uint32_t)raw_offset;
        wav->data_size = (uint32_t)((file_size - raw_offset) & ~(FSIZE_t)1U);
        printf("rec_file_play: fallback raw pcm %lu Hz mono: %s\r\n",
               (unsigned long)wav->sample_rate_hz, resolved_path);
    }

    frame_bytes = (uint32_t)wav->channels * sizeof(int16_t);
    if (slot >= 0 && (uint32_t)slot >= wav->channels) {
        printf("rec_file_play: recorded slots: slot0-slot%u\r\n", (unsigned)(wav->channels - 1U));
        goto fail;
    }
    if (frame_bytes == 0U || (slot < 0 && wav->channels > 2U)) {
        printf("rec_file_play: specify slot<N> for a multichannel file\r\n");
        goto fail;
    }

    if (f_lseek(fp, (FSIZE_t)wav->data_offset) != FR_OK) {
        printf("rec_file_play: seek data failed\r\n");
        goto fail;
    }

    uint32_t tx_block_bytes = WAVE_PLAYER_OUT_SAMPLES * WAVE_PLAYER_OUT_CHANNELS * sizeof(int16_t);
    wave_player_config(wav->sample_rate_hz, tx_block_bytes, 0, slot >= 0 ? 1U : (uint8_t)wav->channels);
    if (wave_player_start() != 0) {
        printf("rec_file_play: start audio failed\r\n");
        goto fail;
    }

    if (slot >= 0) {
        printf("rec_file_play: %s slot%d, %lu Hz, %u slots\r\n", resolved_path, slot,
               (unsigned long)wav->sample_rate_hz, (unsigned)wav->channels);
    }
    if (wave_player_start_source_task(rec_sd_play_source, cfg) != 0) {
        printf("rec_file_play: create source task failed\r\n");
        goto fail;
    }
    return 0;

fail:
    (void)f_close(fp);
    kfree(cfg);
    return -1;
}
#endif

#ifdef CONFIG_LIBFVAD
static int rec_vad_set_sample_rate_locked(uint32_t sample_rate_hz)
{
    if (g_rec_store.vad == NULL) {
        g_rec_store.vad = fvad_new();
        if (g_rec_store.vad == NULL) {
            printf("[VAD] create failed\r\n");
            return -1;
        }
    }

    if (sample_rate_hz == g_rec_store.vad_sample_rate_hz) {
        return 0;
    }

    if (fvad_set_mode(g_rec_store.vad, REC_VAD_MODE) != 0 ||
        fvad_set_sample_rate(g_rec_store.vad, (int)sample_rate_hz) != 0) {
        printf("[VAD] unsupported sample rate: %lu\r\n", (unsigned long)sample_rate_hz);
        g_rec_store.vad_sample_rate_hz = 0U;
        g_rec_store.vad_frame_samples = 0U;
        g_rec_store.vad_frame_fill = 0U;
        g_rec_store.speech_active = false;
        return -1;
    }

    uint32_t frame_samples = (sample_rate_hz / 1000U) * REC_VAD_FRAME_MS;
    if (frame_samples == 0U || frame_samples > REC_VAD_MAX_FRAME_SAMPLES) {
        printf("[VAD] bad frame len: %lu\r\n", (unsigned long)frame_samples);
        g_rec_store.vad_sample_rate_hz = 0U;
        g_rec_store.vad_frame_samples = 0U;
        g_rec_store.vad_frame_fill = 0U;
        g_rec_store.speech_active = false;
        return -1;
    }

    g_rec_store.vad_sample_rate_hz = sample_rate_hz;
    g_rec_store.vad_frame_samples = frame_samples;
    g_rec_store.vad_frame_fill = 0U;
    g_rec_store.speech_active = false;
    return 0;
}

static void rec_vad_process_locked(const int16_t *samples, uint32_t sample_count, uint32_t sample_rate_hz)
{
    if (samples == NULL || sample_count == 0U || sample_rate_hz == 0U) {
        return;
    }

    if (rec_vad_set_sample_rate_locked(sample_rate_hz) != 0) {
        return;
    }

    while (sample_count > 0U) {
        uint32_t need = g_rec_store.vad_frame_samples - g_rec_store.vad_frame_fill;
        uint32_t n = (sample_count < need) ? sample_count : need;

        memcpy(&g_rec_store.vad_frame_buf[g_rec_store.vad_frame_fill], samples, n * sizeof(int16_t));
        g_rec_store.vad_frame_fill += n;
        samples += n;
        sample_count -= n;

        if (g_rec_store.vad_frame_fill == g_rec_store.vad_frame_samples) {
            g_rec_store.vad_total_frames++;
            g_rec_store.vad_frame_fill = 0U;
            int vad = fvad_process(g_rec_store.vad, g_rec_store.vad_frame_buf, g_rec_store.vad_frame_samples);
            if (g_rec_store.vad_settle_frames != 0U) {
                g_rec_store.vad_settle_frames--;
                if (vad >= 0) {
                    g_rec_store.vad_settle_skipped++;
                    continue;
                }
            }
            if (vad > 0) {
                g_rec_store.vad_speech_frames++;
                if (!g_rec_store.speech_active) {
                    printf("[VAD] speech detected\r\n");
                    g_rec_store.vad_speech_start_events++;
                }
                g_rec_store.speech_active = true;
            } else if (vad == 0) {
                g_rec_store.vad_silence_frames++;
                if (g_rec_store.speech_active) {
                    g_rec_store.vad_speech_end_events++;
                }
                g_rec_store.speech_active = false;
            } else {
                g_rec_store.vad_err_frames++;
                if (g_rec_store.speech_active) {
                    g_rec_store.vad_speech_end_events++;
                }
                g_rec_store.speech_active = false;
            }
        }
    }
}
#endif

static void rec_store_on_frame(const int16_t *samples, uint32_t sample_count, uint32_t sample_rate_hz, void *user_data)
{
    (void)user_data;
    uint64_t t0_us = bflb_mtimer_get_time_us();

    if (samples == NULL || sample_count == 0U || sample_rate_hz == 0U || g_rec_store.lock == NULL) {
        return;
    }

    if (xSemaphoreTake(g_rec_store.lock, 0) != pdTRUE) {
        g_rec_store.cb_lock_busy_drop_count++;
        return;
    }

    {
        uint32_t peak_abs = 0U;
        uint32_t clip_count = 0U;
        for (uint32_t i = 0; i < sample_count; i++) {
            int32_t v = samples[i];
            uint32_t av = (uint32_t)((v < 0) ? -v : v);
            if (av > peak_abs) {
                peak_abs = av;
            }
            if (av >= 32760U) {
                clip_count++;
            }
        }
        if (peak_abs > g_rec_store.cb_peak_abs_max) {
            g_rec_store.cb_peak_abs_max = peak_abs;
        }
        g_rec_store.cb_clip_sample_count += clip_count;
    }

#ifdef CONFIG_LIBFVAD
    rec_vad_process_locked(samples, sample_count, sample_rate_hz);
#endif

    {
        uint32_t cb_us = (uint32_t)(bflb_mtimer_get_time_us() - t0_us);
        uint64_t frame_us = ((uint64_t)sample_count * 1000000ULL) / (uint64_t)sample_rate_hz;
        g_rec_store.cb_count++;
        if (cb_us > g_rec_store.cb_max_us) {
            g_rec_store.cb_max_us = cb_us;
        }
        if (cb_us > 2000U) {
            g_rec_store.cb_over_2ms_count++;
        }
        if ((uint64_t)cb_us > frame_us) {
            g_rec_store.cb_over_frame_count++;
        }
    }

    xSemaphoreGive(g_rec_store.lock);
}

static int cmd_rec_rm_all(int argc, char **argv)
{
    (void)argc;
    (void)argv;

#if RECORDER_ENABLE_SD_STORE
    if (g_rec_store.sd_lock == NULL) {
        return -1;
    }
    if (xSemaphoreTake(g_rec_store.sd_lock, pdMS_TO_TICKS(200)) != pdTRUE) {
        return -1;
    }
    int ret = rec_sd_rm_all_locked();
    xSemaphoreGive(g_rec_store.sd_lock);
    return ret;
#else
    printf("rec_rm_all: SD storage disabled\r\n");
    return -1;
#endif
}

SHELL_CMD_EXPORT_ALIAS(cmd_rec_rm_all, rec_rm_all, "delete indexed recording wav files in /sd/records");

static int cmd_rec_ls(int argc, char **argv)
{
#if RECORDER_ENABLE_SD_STORE
    int ret;
    uint32_t limit = REC_SD_LIST_DEFAULT_LIMIT;

    if (argc >= 2) {
        if (strcmp(argv[1], "all") == 0) {
            limit = 0U;
        } else {
            unsigned long v = strtoul(argv[1], NULL, 0);
            if (v == 0UL) {
                printf("usage: rec_ls [all|limit]\r\n");
                return -1;
            }
            limit = (uint32_t)v;
        }
    }

    if (g_rec_store.sd_lock == NULL) {
        return -1;
    }
    if (xSemaphoreTake(g_rec_store.sd_lock, pdMS_TO_TICKS(1000)) != pdTRUE) {
        printf("rec_ls: recorder busy, try again\r\n");
        return -1;
    }
    ret = rec_sd_list_files_locked(limit);
    xSemaphoreGive(g_rec_store.sd_lock);
    return ret;
#else
    (void)argc;
    (void)argv;
    printf("rec_ls: SD storage disabled\r\n");
    return -1;
#endif
}

static int cmd_rec_file_play(int argc, char **argv)
{
#if RECORDER_ENABLE_SD_STORE
    int ret;
    int slot = -1;
    if (argc < 2 || argc > 3) {
        printf("usage: rec_file_play <wav_path> [slot<N>]\r\n");
        return -1;
    }
    if (argc == 3) {
        if (strncmp(argv[2], "slot", 4) != 0) {
            return -1;
        }
        char *end;
        unsigned long index = strtoul(argv[2] + 4, &end, 10);
        if (end == argv[2] + 4 || *end != '\0' || index >= 16U) {
            return -1;
        }
        slot = (int)index;
    }
    if (g_rec_store.sd_lock == NULL) {
        return -1;
    }
    ret = wave_player_stop();
#if defined(CONFIG_PVMP3DEC)
    if (ret == 0) {
        ret = mp3_player_stop();
    }
#endif
    if (ret != 0) {
        return ret;
    }
    bool rec_enable = wave_record_is_enabled();
    (void)wave_record_enable(false);
    if (xSemaphoreTake(g_rec_store.sd_lock, pdMS_TO_TICKS(200)) != pdTRUE) {
        (void)wave_record_enable(rec_enable);
        return -1;
    }
    ret = rec_sd_play_file_locked(argv[1], slot, rec_enable);
    xSemaphoreGive(g_rec_store.sd_lock);
    if (ret != 0) {
        wave_player_stop();
        (void)wave_record_enable(rec_enable);
    }
    return ret;
#else
    (void)argc;
    (void)argv;
    printf("rec_file_play: SD storage disabled\r\n");
    return -1;
#endif
}

SHELL_CMD_EXPORT_ALIAS(cmd_rec_ls, rec_ls, "list recording files in /sd/records");
SHELL_CMD_EXPORT_ALIAS(cmd_rec_file_play, rec_file_play, "play wav file: rec_file_play <wav_path> [slot<N>]");

static int cmd_rec_sd_store(int argc, char **argv)
{
#if RECORDER_ENABLE_SD_STORE
    if (g_rec_store.sd_lock == NULL) {
        return -1;
    }
    if (xSemaphoreTake(g_rec_store.sd_lock, pdMS_TO_TICKS(200)) != pdTRUE) {
        return -1;
    }

    if (argc < 2) {
        printf("usage: rec_sd_store <0|1>\r\n");
        printf("rec_sd_store=%u\r\n", g_rec_store.sd_store_enabled ? 1U : 0U);
        xSemaphoreGive(g_rec_store.sd_lock);
        return 0;
    }

    unsigned long en = strtoul(argv[1], NULL, 0);
    bool enable = (en != 0U);
    if (!enable) {
        rec_sd_close_wav_locked();
    }
    g_rec_store.sd_store_enabled = enable;
    printf("rec_sd_store=%u%s\r\n", g_rec_store.sd_store_enabled ? 1U : 0U,
           enable && !g_rec_store.wav_file_open ? " (from next recording)" : "");
    xSemaphoreGive(g_rec_store.sd_lock);
    return 0;
#else
    (void)argc;
    (void)argv;
    printf("rec_sd_store: SD storage disabled\r\n");
    return -1;
#endif
}

SHELL_CMD_EXPORT_ALIAS(cmd_rec_sd_store, rec_sd_store, "enable/disable SD store: rec_sd_store <0|1>");

static int cmd_rec_sd_mount(int argc, char **argv)
{
#if RECORDER_ENABLE_SD_STORE
    (void)argc;
    (void)argv;
    if (g_rec_store.sd_lock == NULL) {
        return -1;
    }
    if (xSemaphoreTake(g_rec_store.sd_lock, pdMS_TO_TICKS(500)) != pdTRUE) {
        return -1;
    }

    int ret = rec_sd_try_init_locked(true);
    xSemaphoreGive(g_rec_store.sd_lock);
    return ret;
#else
    (void)argc;
    (void)argv;
    printf("rec_sd_mount: SD storage disabled\r\n");
    return -1;
#endif
}

SHELL_CMD_EXPORT_ALIAS(cmd_rec_sd_mount, rec_sd_mount, "retry SD mount: rec_sd_mount");

static int cmd_rec_sd_format(int argc, char **argv)
{
#if RECORDER_ENABLE_SD_STORE
    if (argc < 2 || strcmp(argv[1], "confirm") != 0) {
        printf("usage: rec_sd_format confirm\r\n");
        printf("warning: this erases all data on %s\r\n", REC_SD_MOUNT_PATH);
        return -1;
    }
    if (g_rec_store.sd_lock == NULL) {
        return -1;
    }
    if (xSemaphoreTake(g_rec_store.sd_lock, pdMS_TO_TICKS(500)) != pdTRUE) {
        return -1;
    }

    int ret = rec_sd_format_locked();
    xSemaphoreGive(g_rec_store.sd_lock);
    return ret;
#else
    (void)argc;
    (void)argv;
    printf("rec_sd_format: SD storage disabled\r\n");
    return -1;
#endif
}

SHELL_CMD_EXPORT_ALIAS(cmd_rec_sd_format, rec_sd_format, "format SD card to FAT32: rec_sd_format confirm");

void wave_player_rec_prepare(uint32_t sample_rate_hz, uint8_t channels)
{
#ifdef CONFIG_LIBFVAD
    if (g_rec_store.lock != NULL) {
        xSemaphoreTake(g_rec_store.lock, portMAX_DELAY);
        if (g_rec_store.vad != NULL) {
            fvad_reset(g_rec_store.vad);
        }
        g_rec_store.vad_sample_rate_hz = 0U;
        g_rec_store.vad_frame_fill = 0U;
        g_rec_store.speech_active = false;
        /* Train the noise estimator before reporting speech. Keep all PCM samples. */
        g_rec_store.vad_settle_frames = REC_VAD_SETTLE_MS / REC_VAD_FRAME_MS;
        (void)rec_vad_set_sample_rate_locked(sample_rate_hz);
        xSemaphoreGive(g_rec_store.lock);
    }
#endif
#if RECORDER_ENABLE_SD_STORE
    if (g_rec_store.sd_task == NULL) {
        return;
    }
    if (xSemaphoreTake(g_rec_store.sd_lock, portMAX_DELAY) == pdTRUE) {
        if (g_rec_store.sd_store_enabled && g_rec_store.sd_fs_ready &&
            rec_sd_open_next_wav_locked(sample_rate_hz, channels) != 0) {
            g_rec_store.sd_fs_ready = false;
            printf("[REC] disable SD store after file preparation error\r\n");
        }
        xSemaphoreGive(g_rec_store.sd_lock);
    }
#else
    (void)sample_rate_hz;
    (void)channels;
#endif
}

#if RECORDER_ENABLE_SD_STORE
static void rec_store_on_stop(void *user_data)
{
    (void)user_data;
    if (g_rec_store.sd_task != NULL && xSemaphoreTake(g_rec_store.sd_lock, portMAX_DELAY) == pdTRUE) {
        rec_sd_close_wav_locked();
        xSemaphoreGive(g_rec_store.sd_lock);
    }
}
#endif

/* SD stores all RX slots and VAD uses microphone mono. */
static void rec_store_on_interleaved_frame(const wave_player_rec_frame_t *frame, void *user_data)
{
    if (frame == NULL) {
        return;
    }
    const int16_t *samples = frame->samples;
    uint32_t sample_count = frame->samples_per_channel;
    const uint8_t channels = frame->channels;
    const uint32_t mask = frame->layout.mic_mask;
    static int16_t mono[REC_VAD_MAX_FRAME_SAMPLES];
    if (samples == NULL || channels == 0U || channels > 16U) {
        return;
    }
#if RECORDER_ENABLE_SD_STORE
    rec_sd_queue_frame(frame);
#endif
    if (mask == 0U ||
        ((mask | frame->layout.ref_mask) >> channels) != 0U ||
        (mask & frame->layout.ref_mask) != 0U) {
        return;
    }
    uint32_t selected = 0U;
    for (uint32_t c = 0U; c < channels; c++) {
        if (mask & (1U << c)) {
            selected++;
        }
    }
    while (sample_count > 0U) {
        uint32_t n = sample_count;
        if (n > REC_VAD_MAX_FRAME_SAMPLES) {
            n = REC_VAD_MAX_FRAME_SAMPLES;
        }
        for (uint32_t i = 0U; i < n; i++) {
            int32_t sum = 0;
            for (uint32_t c = 0U; c < channels; c++) {
                if ((mask & ~frame->muted_mic_mask) & (1U << c)) {
                    sum += samples[i * channels + c];
                }
            }
            mono[i] = (int16_t)(sum / (int32_t)selected);
        }
        rec_store_on_frame(mono, n, frame->sample_rate_hz, user_data);
        samples += n * channels;
        sample_count -= n;
    }
}

static int cmd_rec_vad_diag(int argc, char **argv)
{
#ifdef CONFIG_LIBFVAD
    if (g_rec_store.lock == NULL) {
        return -1;
    }
    if (xSemaphoreTake(g_rec_store.lock, pdMS_TO_TICKS(200)) != pdTRUE) {
        return -1;
    }

    if (argc >= 2 && strcmp(argv[1], "clr") == 0) {
        rec_vad_diag_reset_locked();
        printf("rec_vad_diag: cleared\r\n");
        xSemaphoreGive(g_rec_store.lock);
        return 0;
    }

    printf("rec_vad_diag: total=%lu speech=%lu silence=%lu err=%lu start=%lu end=%lu active=%u\r\n",
           (unsigned long)g_rec_store.vad_total_frames, (unsigned long)g_rec_store.vad_speech_frames,
           (unsigned long)g_rec_store.vad_silence_frames, (unsigned long)g_rec_store.vad_err_frames,
           (unsigned long)g_rec_store.vad_speech_start_events, (unsigned long)g_rec_store.vad_speech_end_events,
           g_rec_store.speech_active ? 1U : 0U);
    printf("rec_vad_diag: settling=%lu\r\n", (unsigned long)g_rec_store.vad_settle_skipped);
    printf("rec_vad_diag: sample_rate=%lu frame_samples=%lu frame_fill=%lu\r\n",
           (unsigned long)g_rec_store.vad_sample_rate_hz, (unsigned long)g_rec_store.vad_frame_samples,
           (unsigned long)g_rec_store.vad_frame_fill);

    xSemaphoreGive(g_rec_store.lock);
    return 0;
#else
    (void)argc;
    (void)argv;
    printf("rec_vad_diag: VAD disabled (CONFIG_LIBFVAD=0)\r\n");
    return -1;
#endif
}

SHELL_CMD_EXPORT_ALIAS(cmd_rec_vad_diag, rec_vad_diag, "show/reset VAD diagnostics: rec_vad_diag [clr]");

static int cmd_rec_diag(int argc, char **argv)
{
    if (g_rec_store.lock == NULL) {
        return -1;
    }
#if RECORDER_ENABLE_SD_STORE
    if (g_rec_store.sd_lock != NULL && xSemaphoreTake(g_rec_store.sd_lock, pdMS_TO_TICKS(500)) != pdTRUE) {
        return -1;
    }
#endif
    if (xSemaphoreTake(g_rec_store.lock, pdMS_TO_TICKS(200)) != pdTRUE) {
#if RECORDER_ENABLE_SD_STORE
        if (g_rec_store.sd_lock != NULL) {
            xSemaphoreGive(g_rec_store.sd_lock);
        }
#endif
        return -1;
    }
    if (argc >= 2 && strcmp(argv[1], "clr") == 0) {
        taskENTER_CRITICAL();
        rec_diag_reset_locked();
        taskEXIT_CRITICAL();
        printf("rec_diag: cleared\r\n");
        goto done;
    }

    printf("rec_diag: cb_count=%lu, lock_drop=%lu, cb_max_us=%lu, cb_over_2ms=%lu, cb_over_frame=%lu\r\n",
           (unsigned long)g_rec_store.cb_count, (unsigned long)g_rec_store.cb_lock_busy_drop_count,
           (unsigned long)g_rec_store.cb_max_us, (unsigned long)g_rec_store.cb_over_2ms_count,
           (unsigned long)g_rec_store.cb_over_frame_count);
    printf("rec_diag: peak_abs_max=%lu, clip_samples=%lu\r\n", (unsigned long)g_rec_store.cb_peak_abs_max,
           (unsigned long)g_rec_store.cb_clip_sample_count);
#if RECORDER_ENABLE_SD_STORE
    printf("rec_diag: sd_write_calls=%lu, sd_write_max_us=%lu, sd_write_fail=%lu, sd_write_bytes=%lu\r\n",
           (unsigned long)g_rec_store.sd_write_calls, (unsigned long)g_rec_store.sd_write_max_us,
           (unsigned long)g_rec_store.sd_write_fail_count, (unsigned long)g_rec_store.sd_write_bytes_total);
    printf("rec_diag: sd_queue_peak=%lu, sd_queue_overflow=%u\r\n", (unsigned long)g_rec_store.sd_queue_peak,
           g_rec_store.sd_queue_overflow ? 1U : 0U);
#else
    printf("rec_diag: SD store disabled\r\n");
#endif

done:
    xSemaphoreGive(g_rec_store.lock);
#if RECORDER_ENABLE_SD_STORE
    if (g_rec_store.sd_lock != NULL) {
        xSemaphoreGive(g_rec_store.sd_lock);
    }
#endif
    return 0;
}

SHELL_CMD_EXPORT_ALIAS(cmd_rec_diag, rec_diag, "show/reset recorder diagnostics: rec_diag [clr]");

int recorder_storage_init(void)
{
    g_rec_store.lock = xSemaphoreCreateMutex();
    if (g_rec_store.lock == NULL) {
        printf("[ERROR] create recorder lock failed\r\n");
        return -1;
    }
    rec_diag_reset_locked();

#if RECORDER_ENABLE_SD_STORE
    g_rec_store.sd_store_enabled = (REC_SD_STORE_DEFAULT_ENABLE != 0U);
    g_rec_store.sd_lock = xSemaphoreCreateMutex();
    g_rec_store.sd_queue =
        xStreamBufferCreateStatic(sizeof(g_sd_pcm_queue), 1U, g_sd_pcm_queue, &g_rec_store.sd_stream);
    if (g_rec_store.sd_lock != NULL && g_rec_store.sd_queue != NULL &&
        xTaskCreate(rec_sd_writer, "rec_sd", 768U, NULL, tskIDLE_PRIORITY + 1U, &g_rec_store.sd_task) == pdPASS) {
        if (rec_sd_try_init_locked(false) != 0) {
            printf("[WARN] SD init failed, continue with VAD only\r\n");
        }
    } else {
        printf("[WARN] SD writer init failed, continue with VAD only\r\n");
    }

    printf("[REC] SD store default=%u (set via rec_sd_store <0|1>)\r\n", g_rec_store.sd_store_enabled ? 1U : 0U);
#endif

#ifdef CONFIG_LIBFVAD
    g_rec_store.vad = NULL;
    g_rec_store.vad_sample_rate_hz = 0U;
    g_rec_store.vad_frame_samples = 0U;
    g_rec_store.vad_frame_fill = 0U;
    g_rec_store.speech_active = false;
    rec_vad_diag_reset_locked();
#endif

    if (wave_player_rec_set_callback(rec_store_on_interleaved_frame, NULL) != 0) {
        printf("[ERROR] set record callback failed\r\n");
        return -1;
    }
#if RECORDER_ENABLE_SD_STORE
    if (wave_player_rec_set_stop_callback(rec_store_on_stop, NULL) != 0) {
        printf("[ERROR] set record stop callback failed\r\n");
        return -1;
    }
#endif

    (void)wave_record_enable(true);

    return 0;
}
