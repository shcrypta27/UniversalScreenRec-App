#include <dirent.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <orbis/Pad.h>
#include <orbis/SysUtil.h>
#include <orbis/UserService.h>
#include <orbis/VideoOut.h>
#include <orbis/libkernel.h>

#include "usr_ipc.h"

#define SCREEN_W 1920
#define SCREEN_H 1080
#define FB_COUNT 2
#define MAX_FILES 128
#define REC_DIR "/data/UniversalScreenRec"

#pragma pack(push, 1)
typedef struct {
    char magic[4];
    uint32_t version;
    uint32_t width;
    uint32_t height;
    uint32_t fps;
    uint32_t format;
} usrv_header_t;

typedef struct {
    uint32_t frame_index;
    uint32_t data_size;
} usrv_frame_hdr_t;
#pragma pack(pop)

typedef struct {
    char name[128];
    char full_path[256];
    uint64_t size_bytes;
} rec_entry_t;

static int g_video_handle = -1;
static int g_flip_queue = -1;
static void *g_fb_addr[FB_COUNT];
static int g_cur_fb = 0;

static rec_entry_t g_files[MAX_FILES];
static int g_file_count = 0;
static int g_selected = 0;

static int init_video(void) {
    g_video_handle = sceVideoOutOpen(0xFF, 0, 0, NULL);
    if (g_video_handle < 0) return -1;

    sceKernelCreateEqueue(&g_flip_queue, "USRFlipQueue");
    sceVideoOutAddFlipEvent(g_flip_queue, g_video_handle, NULL);

    size_t fb_size = (size_t)SCREEN_W * SCREEN_H * 4;
    size_t total_size = (fb_size * FB_COUNT + 0x1FFFFF) & ~0x1FFFFFULL;

    off_t phys_addr = 0;
    if (sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), total_size, 0x200000, 3, &phys_addr) < 0) {
        return -1;
    }

    void *base_addr = NULL;
    if (sceKernelMapDirectMemory(&base_addr, total_size, 0x33, 0, phys_addr, 0x200000) < 0) {
        return -1;
    }

    for (int i = 0; i < FB_COUNT; i++) {
        g_fb_addr[i] = (uint8_t *)base_addr + (i * fb_size);
        memset(g_fb_addr[i], 0x14, fb_size);
    }

    OrbisVideoOutBufferAttribute attr;
    sceVideoOutSetBufferAttribute(&attr, 0x80000000, 1, 0, SCREEN_W, SCREEN_H, SCREEN_W);
    sceVideoOutRegisterBuffers(g_video_handle, 0, g_fb_addr, FB_COUNT, &attr);
    sceVideoOutSetFlipRate(g_video_handle, 0);
    return 0;
}

static void swap_buffers(void) {
    sceVideoOutSubmitFlip(g_video_handle, g_cur_fb, 1, 0);
    OrbisKernelEvent ev;
    int out_count = 0;
    sceKernelWaitEqueue(g_flip_queue, &ev, 1, &out_count, NULL);
    g_cur_fb = (g_cur_fb + 1) % FB_COUNT;
}

static void fill_rect(uint32_t *fb, int x, int y, int w, int h, uint32_t argb) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    for (int row = y; row < y + h; row++) {
        uint32_t *line = fb + (row * SCREEN_W) + x;
        for (int col = 0; col < w; col++) {
            line[col] = argb;
        }
    }
}

static void scan_recordings(void) {
    g_file_count = 0;
    DIR *d = opendir(REC_DIR);
    if (!d) return;

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && g_file_count < MAX_FILES) {
        if (ent->d_name[0] == '.') continue;
        const char *ext = strrchr(ent->d_name, '.');
        if (!ext || strcmp(ext, ".usrv") != 0) continue;

        rec_entry_t *item = &g_files[g_file_count];
        snprintf(item->name, sizeof(item->name), "%s", ent->d_name);
        snprintf(item->full_path, sizeof(item->full_path), "%s/%s", REC_DIR, ent->d_name);

        struct stat st;
        item->size_bytes = (stat(item->full_path, &st) == 0) ? (uint64_t)st.st_size : 0;
        g_file_count++;
    }
    closedir(d);

    if (g_selected >= g_file_count) {
        g_selected = (g_file_count > 0) ? (g_file_count - 1) : 0;
    }
}

static void play_recording(int pad_handle, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return;

    usrv_header_t hdr;
    if (fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) || memcmp(hdr.magic, "USRV", 4) != 0) {
        fclose(f);
        return;
    }
    if (hdr.width == 0 || hdr.height == 0 || hdr.width > SCREEN_W || hdr.height > SCREEN_H) {
        fclose(f);
        return;
    }

    uint32_t frame_bytes = hdr.width * hdr.height * 4;
    uint8_t *frame_buf = (uint8_t *)malloc(frame_bytes);
    if (!frame_buf) {
        fclose(f);
        return;
    }

    OrbisPadData pad;
    uint32_t prev_btn = 0xFFFFFFFF;

    while (1) {
        if (pad_handle >= 0 && scePadReadState(pad_handle, &pad) == 0 && pad.connected) {
            if ((pad.buttons & ORBIS_PAD_BUTTON_CIRCLE) && !(prev_btn & ORBIS_PAD_BUTTON_CIRCLE)) {
                break;
            }
            prev_btn = pad.buttons;
        }

        usrv_frame_hdr_t fhdr;
        if (fread(&fhdr, 1, sizeof(fhdr), f) != sizeof(fhdr)) break;
        if (fhdr.data_size != frame_bytes) break;
        if (fread(frame_buf, 1, frame_bytes, f) != frame_bytes) break;

        uint32_t *dst = (uint32_t *)g_fb_addr[g_cur_fb];
        memset(dst, 0, (size_t)SCREEN_W * SCREEN_H * 4);
        for (uint32_t y = 0; y < hdr.height; y++) {
            memcpy(dst + (y * SCREEN_W), frame_buf + (y * hdr.width * 4), hdr.width * 4);
        }
        swap_buffers();
    }

    free(frame_buf);
    fclose(f);
}

int main(void) {
    mkdir(REC_DIR, 0777);
    usr_ipc_init();

    if (init_video() < 0) {
        return 0;
    }

    sceUserServiceInitialize(NULL);
    int user_id = 0;
    sceUserServiceGetInitialUser(&user_id);

    scePadInit();
    int pad_handle = scePadOpen(user_id, 0, 0, NULL);

    scan_recordings();

    OrbisPadData pad;
    uint32_t prev_btn = 0;
    uint32_t tick = 0;

    while (1) {
        if ((tick % 60) == 0) {
            scan_recordings();
        }
        tick++;

        usr_ipc_state_t ipc;
        memset(&ipc, 0, sizeof(ipc));
        usr_ipc_read_state(&ipc);

        if (pad_handle >= 0 && scePadReadState(pad_handle, &pad) == 0 && pad.connected) {
            uint32_t pressed = pad.buttons & ~prev_btn;
            prev_btn = pad.buttons;

            if (pressed & ORBIS_PAD_BUTTON_SQUARE) {
                usr_ipc_send_command(USR_CMD_TOGGLE);
            }
            if (pressed & ORBIS_PAD_BUTTON_UP) {
                if (g_selected > 0) g_selected--;
            }
            if (pressed & ORBIS_PAD_BUTTON_DOWN) {
                if (g_selected + 1 < g_file_count) g_selected++;
            }
            if ((pressed & ORBIS_PAD_BUTTON_CROSS) && g_file_count > 0) {
                play_recording(pad_handle, g_files[g_selected].full_path);
                prev_btn = 0xFFFFFFFF;
            }
            if ((pressed & ORBIS_PAD_BUTTON_TRIANGLE) && g_file_count > 0) {
                unlink(g_files[g_selected].full_path);
                scan_recordings();
            }
        }

        uint32_t *fb = (uint32_t *)g_fb_addr[g_cur_fb];
        fill_rect(fb, 0, 0, SCREEN_W, SCREEN_H, 0xFF0E1424);

        /* Top Bar & Start/Stop Status Indicator */
        fill_rect(fb, 80, 60, SCREEN_W - 160, 120, 0xFF182644);
        if (ipc.is_recording) {
            fill_rect(fb, 110, 95, 50, 50, 0xFFEB2837); /* Red REC dot */
        } else {
            fill_rect(fb, 110, 95, 50, 50, 0xFF2DBE6E); /* Green Ready */
        }

        /* Gallery Cards */
        int visible = 8;
        int start_idx = (g_selected >= visible) ? (g_selected - visible + 1) : 0;
        for (int i = 0; i < visible && (start_idx + i) < g_file_count; i++) {
            int idx = start_idx + i;
            int y = 220 + i * 95;
            uint32_t card_col = (idx == g_selected) ? 0xFF2D87E6 : 0xFF18223A;
            fill_rect(fb, 80, y, SCREEN_W - 160, 80, card_col);
            fill_rect(fb, 100, y + 12, 96, 56, 0xFF0C1220);
        }

        /* Bottom Bar */
        fill_rect(fb, 80, SCREEN_H - 100, SCREEN_W - 160, 50, 0xFF141E34);

        swap_buffers();
    }

    return 0;
}
