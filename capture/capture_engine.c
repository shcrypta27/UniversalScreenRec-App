#include "capture_engine.h"
#include "usr_ipc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <errno.h>
#include <limits.h>

#pragma pack(push, 1)
typedef struct {
    char magic[4];      /* "USRV" */
    uint32_t version;   /* 1 */
    uint32_t width;
    uint32_t height;
    uint32_t fps;
    uint32_t format;    /* 1 = BGRA8888 / ARGB8888 */
} usr_video_header_t;

typedef struct {
    uint32_t frame_index;
    uint32_t data_size;
} usr_frame_header_t;
#pragma pack(pop)

static usr_capture_config_t g_config;
static usr_capture_status_t g_status;
static FILE *g_out_file = NULL;
static int g_initialized = 0;

static int sync_ipc(void) {
    usr_ipc_state_t ipc;
    memset(&ipc, 0, sizeof(ipc));
    ipc.is_recording = (g_status.state == USR_STATE_RECORDING) ? 1 : 0;
    ipc.frames_captured = g_status.frames_captured;
    ipc.bytes_written = g_status.bytes_written;
    strncpy(ipc.current_file, g_status.current_file, sizeof(ipc.current_file) - 1);
    return usr_ipc_write_state(&ipc);
}

int usr_capture_init(const usr_capture_config_t *config) {
    memset(&g_status, 0, sizeof(g_status));
    memset(&g_config, 0, sizeof(g_config));
    if (config != NULL) {
        g_config = *config;
        g_config.output_dir[sizeof(g_config.output_dir) - 1] = '\0';
    } else {
        g_config.width = 1920;
        g_config.height = 1080;
        g_config.fps = 30;
        (void)snprintf(g_config.output_dir, sizeof(g_config.output_dir),
                       "%s", "/data/UniversalScreenRec");
    }
    if (g_config.width == 0 || g_config.height == 0 ||
        g_config.width > 3840 || g_config.height > 2160 ||
        g_config.fps == 0 || g_config.fps > 120 || g_config.output_dir[0] == '\0') {
        return -1;
    }
    if (mkdir(g_config.output_dir, 0777) != 0 && errno != EEXIST) return -1;
    if (usr_ipc_init() != 0) return -1;

    g_status.state = USR_STATE_IDLE;
    g_initialized = 1;
    return sync_ipc();
}

int usr_capture_start(void) {
    if (!g_initialized) return -1;
    if (g_status.state == USR_STATE_RECORDING) return 0;

    if (mkdir(g_config.output_dir, 0777) != 0 && errno != EEXIST) return -1;

    time_t now = time(NULL);
    struct tm *tm_info = localtime(&now);
    char timestamp[32];
    if (tm_info) {
        strftime(timestamp, sizeof(timestamp), "%Y%m%d_%H%M%S", tm_info);
    } else {
        snprintf(timestamp, sizeof(timestamp), "%lu", (unsigned long)now);
    }

    snprintf(g_status.current_file, sizeof(g_status.current_file),
             "%s/USR_%s.usrv", g_config.output_dir, timestamp);

    g_out_file = fopen(g_status.current_file, "wb");
    if (!g_out_file) {
        g_status.state = USR_STATE_ERROR;
        strncpy(g_status.last_error, "Failed to open output file", sizeof(g_status.last_error) - 1);
        sync_ipc();
        return -1;
    }

    usr_video_header_t hdr;
    memcpy(hdr.magic, "USRV", 4);
    hdr.version = 1;
    hdr.width = g_config.width;
    hdr.height = g_config.height;
    hdr.fps = g_config.fps;
    hdr.format = 1;

    size_t written = fwrite(&hdr, 1, sizeof(hdr), g_out_file);
    if (written != sizeof(hdr) || fflush(g_out_file) != 0) {
        (void)fclose(g_out_file);
        g_out_file = NULL;
        g_status.state = USR_STATE_ERROR;
        sync_ipc();
        return -1;
    }

    g_status.frames_captured = 0;
    g_status.bytes_written = written;
    g_status.last_error[0] = '\0';
    g_status.state = USR_STATE_RECORDING;
    return sync_ipc();
}

int usr_capture_push_frame(const void *rgba_buffer, uint32_t width, uint32_t height, uint32_t pitch) {
    if (g_status.state != USR_STATE_RECORDING || !g_out_file || !rgba_buffer) {
        return -1;
    }
    if (width == 0 || height == 0 || width > 3840 || height > 2160) return -1;
    if (width != g_config.width || height != g_config.height) return -1;
    if (width > UINT32_MAX / 4U) return -1;

    uint32_t row_bytes = width * 4U;
    if (pitch < row_bytes) return -1;
    if ((uint64_t)row_bytes * height > UINT32_MAX) return -1;

    usr_frame_header_t fhdr;
    fhdr.frame_index = g_status.frames_captured;
    fhdr.data_size = row_bytes * height;

    if (fwrite(&fhdr, 1, sizeof(fhdr), g_out_file) != sizeof(fhdr)) {
        usr_capture_stop();
        return -1;
    }
    g_status.bytes_written += sizeof(fhdr);

    const uint8_t *src = (const uint8_t *)rgba_buffer;
    for (uint32_t y = 0; y < height; y++) {
        size_t w_row = fwrite(src + ((size_t)y * pitch), 1, row_bytes, g_out_file);
        if (w_row != row_bytes) {
            usr_capture_stop();
            return -1;
        }
        g_status.bytes_written += w_row;
    }

    g_status.frames_captured++;
    if ((g_status.frames_captured % 30) == 0) {
        if (fflush(g_out_file) != 0 || sync_ipc() != 0) {
            (void)usr_capture_stop();
            return -1;
        }
    }
    return 0;
}

int usr_capture_stop(void) {
    int result = 0;
    if (g_out_file != NULL) {
        if (fflush(g_out_file) != 0) result = -1;
        if (fclose(g_out_file) != 0) result = -1;
        g_out_file = NULL;
    }
    g_status.state = USR_STATE_IDLE;
    if (sync_ipc() != 0) result = -1;
    return result;
}

void usr_capture_get_status(usr_capture_status_t *out_status) {
    if (out_status) {
        *out_status = g_status;
    }
}

void usr_capture_shutdown(void) {
    usr_capture_stop();
    g_initialized = 0;
}
