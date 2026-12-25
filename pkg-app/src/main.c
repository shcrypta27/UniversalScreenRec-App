#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <orbis/Pad.h>
#include <orbis/Sysmodule.h>
#include <orbis/SystemService.h>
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
    time_t modified_time;
} rec_entry_t;

static int g_video_handle = -1;
static OrbisKernelEqueue g_flip_queue = 0;
static void *g_fb_addr[FB_COUNT];
static int g_cur_fb = 0;

static rec_entry_t g_files[MAX_FILES];
static int g_file_count = 0;
static int g_selected = 0;

static const uint8_t FONT5X7[][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /* ' ' (32) */
    {0x00,0x00,0x5F,0x00,0x00}, /* ! */
    {0x00,0x07,0x00,0x07,0x00}, /* " */
    {0x14,0x7F,0x14,0x7F,0x14}, /* # */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* $ */
    {0x23,0x13,0x08,0x64,0x62}, /* % */
    {0x36,0x49,0x55,0x22,0x50}, /* & */
    {0x00,0x05,0x03,0x00,0x00}, /* ' */
    {0x00,0x1C,0x22,0x41,0x00}, /* ( */
    {0x00,0x41,0x22,0x1C,0x00}, /* ) */
    {0x14,0x08,0x3E,0x08,0x14}, /* * */
    {0x08,0x08,0x3E,0x08,0x08}, /* + */
    {0x00,0x50,0x30,0x00,0x00}, /* , */
    {0x08,0x08,0x08,0x08,0x08}, /* - */
    {0x00,0x60,0x60,0x00,0x00}, /* . */
    {0x20,0x10,0x08,0x04,0x02}, /* / */
    {0x3E,0x51,0x49,0x45,0x3E}, /* 0 */
    {0x00,0x42,0x7F,0x40,0x00}, /* 1 */
    {0x42,0x61,0x51,0x49,0x46}, /* 2 */
    {0x21,0x41,0x45,0x4B,0x31}, /* 3 */
    {0x18,0x14,0x12,0x7F,0x10}, /* 4 */
    {0x27,0x45,0x45,0x45,0x39}, /* 5 */
    {0x3C,0x4A,0x49,0x49,0x30}, /* 6 */
    {0x01,0x71,0x09,0x05,0x03}, /* 7 */
    {0x36,0x49,0x49,0x49,0x36}, /* 8 */
    {0x06,0x49,0x49,0x29,0x1E}, /* 9 */
    {0x00,0x36,0x36,0x00,0x00}, /* : */
    {0x00,0x56,0x36,0x00,0x00}, /* ; */
    {0x08,0x14,0x22,0x41,0x00}, /* < */
    {0x14,0x14,0x14,0x14,0x14}, /* = */
    {0x00,0x41,0x22,0x14,0x08}, /* > */
    {0x02,0x01,0x51,0x09,0x06}, /* ? */
    {0x32,0x49,0x79,0x41,0x3E}, /* @ */
    {0x7E,0x11,0x11,0x11,0x7E}, /* A */
    {0x7F,0x49,0x49,0x49,0x36}, /* B */
    {0x3E,0x41,0x41,0x41,0x22}, /* C */
    {0x7F,0x41,0x41,0x22,0x1C}, /* D */
    {0x7F,0x49,0x49,0x49,0x41}, /* E */
    {0x7F,0x09,0x09,0x09,0x01}, /* F */
    {0x3E,0x41,0x49,0x49,0x7A}, /* G */
    {0x7F,0x08,0x08,0x08,0x7F}, /* H */
    {0x00,0x41,0x7F,0x41,0x00}, /* I */
    {0x20,0x40,0x41,0x3F,0x01}, /* J */
    {0x7F,0x08,0x14,0x22,0x41}, /* K */
    {0x7F,0x40,0x40,0x40,0x40}, /* L */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* M */
    {0x7F,0x04,0x08,0x10,0x7F}, /* N */
    {0x3E,0x41,0x41,0x41,0x3E}, /* O */
    {0x7F,0x09,0x09,0x09,0x06}, /* P */
    {0x3E,0x41,0x51,0x21,0x5E}, /* Q */
    {0x7F,0x09,0x19,0x29,0x46}, /* R */
    {0x46,0x49,0x49,0x49,0x31}, /* S */
    {0x01,0x01,0x7F,0x01,0x01}, /* T */
    {0x3F,0x40,0x40,0x40,0x3F}, /* U */
    {0x1F,0x20,0x40,0x20,0x1F}, /* V */
    {0x3F,0x40,0x38,0x40,0x3F}, /* W */
    {0x63,0x14,0x08,0x14,0x63}, /* X */
    {0x07,0x08,0x70,0x08,0x07}, /* Y */
    {0x61,0x51,0x49,0x45,0x43}, /* Z */
    {0x00,0x7F,0x41,0x41,0x00}, /* [ */
    {0x02,0x04,0x08,0x10,0x20}, /* \ */
    {0x00,0x41,0x41,0x7F,0x00}, /* ] */
    {0x04,0x02,0x01,0x02,0x04}, /* ^ */
    {0x40,0x40,0x40,0x40,0x40}  /* _ */
};

static void fill_rect(uint32_t *fb, int x, int y, int w, int h, uint32_t argb) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    for (int row = y; row < y + h; row++) {
        uint32_t *line = fb + ((size_t)row * SCREEN_W) + x;
        for (int col = 0; col < w; col++) {
            line[col] = argb;
        }
    }
}

static void draw_text(uint32_t *fb, int x, int y, int scale, uint32_t color, const char *str) {
    int cx = x;
    for (size_t i = 0; str[i] != '\0'; i++) {
        char c = str[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c < 32 || c > 95) c = '?';
        const uint8_t *glyph = FONT5X7[c - 32];
        for (int col = 0; col < 5; col++) {
            uint8_t bits = glyph[col];
            for (int row = 0; row < 7; row++) {
                if (bits & (1 << row)) {
                    fill_rect(fb, cx + col * scale, y + row * scale, scale, scale, color);
                }
            }
        }
        cx += 6 * scale;
    }
}

static int init_video(void) {
    g_video_handle = sceVideoOutOpen(ORBIS_VIDEO_USER_MAIN, 0, 0, NULL);
    if (g_video_handle < 0) return -1;

    if (sceKernelCreateEqueue(&g_flip_queue, "USRFlipQueue") < 0) return -1;
    if (sceVideoOutAddFlipEvent(g_flip_queue, g_video_handle, NULL) < 0) return -1;

    size_t fb_size = (size_t)SCREEN_W * SCREEN_H * 4;
    size_t total_size = (fb_size * FB_COUNT + 0x1FFFFF) & ~0x1FFFFFULL;

    off_t phys_addr = 0;
    if (sceKernelAllocateDirectMemory(0, sceKernelGetDirectMemorySize(), total_size, 0x200000, 3, &phys_addr) < 0) {
        return -1;
    }

    off_t mapped_addr = 0;
    if (sceKernelMapDirectMemory(&mapped_addr, total_size, 0x33, 0, phys_addr, 0x200000) < 0) {
        return -1;
    }
    void *base_addr = (void *)(uintptr_t)mapped_addr;

    for (int i = 0; i < FB_COUNT; i++) {
        g_fb_addr[i] = (uint8_t *)base_addr + (i * fb_size);
        memset(g_fb_addr[i], 0x14, fb_size);
    }

    OrbisVideoOutBufferAttribute attr;
    sceVideoOutSetBufferAttribute(&attr, ORBIS_VIDEO_OUT_PIXEL_FORMAT_A8B8G8R8_SRGB, 1, 0, SCREEN_W, SCREEN_H, SCREEN_W);
    if (sceVideoOutRegisterBuffers(g_video_handle, 0, g_fb_addr, FB_COUNT, &attr) < 0) {
        return -1;
    }
    if (sceVideoOutSetFlipRate(g_video_handle, 0) < 0) return -1;
    return 0;
}

static void swap_buffers(void) {
    if (g_video_handle < 0 || g_flip_queue == 0) return;
    if (sceVideoOutSubmitFlip(g_video_handle, g_cur_fb, 1, 0) < 0) return;
    OrbisKernelEvent ev;
    int out_count = 0;
    if (sceKernelWaitEqueue(g_flip_queue, &ev, 1, &out_count, NULL) == 0 && out_count > 0) {
        g_cur_fb = (g_cur_fb + 1) % FB_COUNT;
    }
}

static int compare_recordings(const void *left, const void *right) {
    const rec_entry_t *a = (const rec_entry_t *)left;
    const rec_entry_t *b = (const rec_entry_t *)right;
    if (a->modified_time < b->modified_time) return 1;
    if (a->modified_time > b->modified_time) return -1;
    return strcmp(a->name, b->name);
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
        if (stat(item->full_path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        item->size_bytes = (uint64_t)st.st_size;
        item->modified_time = st.st_mtime;
        g_file_count++;
    }
    closedir(d);
    qsort(g_files, (size_t)g_file_count, sizeof(g_files[0]), compare_recordings);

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
    if (hdr.version != 1 || hdr.width == 0 || hdr.height == 0 ||
        hdr.width > SCREEN_W || hdr.height > SCREEN_H || hdr.fps == 0 || hdr.fps > 120 ||
        hdr.format != 1) {
        fclose(f);
        return;
    }

    size_t frame_bytes = (size_t)hdr.width * hdr.height * 4;
    uint8_t *frame_buf = (uint8_t *)malloc(frame_bytes);
    if (!frame_buf) {
        fclose(f);
        return;
    }

    OrbisPadData pad;
    uint32_t prev_btn = 0xFFFFFFFF;

    uint32_t expected_frame = 0;
    while (1) {
        if (pad_handle >= 0 && scePadReadState(pad_handle, &pad) == 0 && pad.connected) {
            if ((pad.buttons & ORBIS_PAD_BUTTON_CIRCLE) && !(prev_btn & ORBIS_PAD_BUTTON_CIRCLE)) {
                break;
            }
            prev_btn = pad.buttons;
        }

        usrv_frame_hdr_t fhdr;
        if (fread(&fhdr, 1, sizeof(fhdr), f) != sizeof(fhdr)) break;
        if (fhdr.data_size != frame_bytes || fhdr.frame_index != expected_frame++) break;
        if (fread(frame_buf, 1, frame_bytes, f) != frame_bytes) break;

        uint32_t *dst = (uint32_t *)g_fb_addr[g_cur_fb];
        memset(dst, 0, (size_t)SCREEN_W * SCREEN_H * 4);
        for (uint32_t y = 0; y < hdr.height; y++) {
            memcpy(dst + ((size_t)y * SCREEN_W), frame_buf + ((size_t)y * hdr.width * 4), (size_t)hdr.width * 4);
        }
        draw_text(dst, 40, 40, 3, 0xFFFFFFFF, "PLAYING - PRESS [O] TO EXIT");
        swap_buffers();
    }

    free(frame_buf);
    fclose(f);
}

int main(void) {
    (void)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_SYSTEM_SERVICE);
    (void)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_VIDEO_OUT);
    (void)sceSystemServiceHideSplashScreen();
    (void)mkdir(REC_DIR, 0777);
    if (usr_ipc_init() < 0) return 1;

    if (init_video() < 0) {
        return 0;
    }

    (void)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_USER_SERVICE);
    (void)sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_PAD);

    OrbisUserServiceInitializeParams init_params;
    memset(&init_params, 0, sizeof(init_params));
    init_params.priority = 256;
    if (sceUserServiceInitialize(&init_params) < 0) return 1;

    int user_id = 0;
    if (sceUserServiceGetInitialUser(&user_id) < 0) {
        user_id = 0xFF;
    }

    if (scePadInit() < 0) return 1;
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
        int has_plugin = (usr_ipc_read_state(&ipc) == 0);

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

        /* Top Header & Start/Stop Panel */
        fill_rect(fb, 80, 50, SCREEN_W - 160, 140, 0xFF182644);
        draw_text(fb, 110, 75, 4, 0xFFFFFFFF, "UNIVERSALSCREENREC");

        if (ipc.is_recording) {
            fill_rect(fb, 110, 125, 36, 36, 0xFFEB2837);
            char status_line[128];
            snprintf(status_line, sizeof(status_line), "STATUS: RECORDING (%u FRAMES) - PRESS [SQUARE] TO STOP", ipc.frames_captured);
            draw_text(fb, 165, 132, 3, 0xFFFF6B6B, status_line);
        } else if (has_plugin) {
            fill_rect(fb, 110, 125, 36, 36, 0xFF2DBE6E);
            draw_text(fb, 165, 132, 3, 0xFF69DB7C, "STATUS: READY - PRESS [SQUARE] TO START RECORDING");
        } else {
            fill_rect(fb, 110, 125, 36, 36, 0xFFF59F00);
            draw_text(fb, 165, 132, 3, 0xFFFFD43B, "PLUGIN NOT ACTIVE YET - LOAD PRX IN GOLDHEN");
        }

        /* Gallery Section */
        draw_text(fb, 80, 220, 3, 0xFF74C0FC, "RECORDING GALLERY (/DATA/UNIVERSALSCREENREC):");

        if (g_file_count == 0) {
            fill_rect(fb, 80, 270, SCREEN_W - 160, 100, 0xFF18223A);
            draw_text(fb, 110, 308, 3, 0xFFADB5BD, "NO RECORDINGS FOUND. PRESS [SQUARE] OR L1+R1+OPTIONS IN GAME.");
        } else {
            int visible = 7;
            int start_idx = (g_selected >= visible) ? (g_selected - visible + 1) : 0;
            for (int i = 0; i < visible && (start_idx + i) < g_file_count; i++) {
                int idx = start_idx + i;
                int y = 270 + i * 95;
                uint32_t card_col = (idx == g_selected) ? 0xFF2D87E6 : 0xFF18223A;
                fill_rect(fb, 80, y, SCREEN_W - 160, 80, card_col);
                fill_rect(fb, 100, y + 12, 80, 56, 0xFF0C1220);
                draw_text(fb, 116, y + 30, 2, 0xFFFFFFFF, "PLAY");

                char row_text[256];
                unsigned long mb = (unsigned long)(g_files[idx].size_bytes / (1024 * 1024));
                snprintf(row_text, sizeof(row_text), "%s  (%lu MB)", g_files[idx].name, mb);
                draw_text(fb, 205, y + 28, 3, 0xFFFFFFFF, row_text);
            }
        }

        /* Bottom Controls Bar */
        fill_rect(fb, 80, SCREEN_H - 95, SCREEN_W - 160, 55, 0xFF141E34);
        draw_text(fb, 105, SCREEN_H - 78, 3, 0xFFD0EBFF, "[SQUARE] START/STOP   [X] PLAY VIDEO   [TRIANGLE] DELETE   [UP/DOWN] SELECT");

        swap_buffers();
    }

    return 0;
}
