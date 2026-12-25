#include <SDL2/SDL.h>
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <orbis/Pad.h>
#include <orbis/SysUtil.h>
#include <orbis/libkernel.h>

#include "usr_ipc.h"

#define SCREEN_W 1920
#define SCREEN_H 1080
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

static rec_entry_t g_files[MAX_FILES];
static int g_file_count = 0;
static int g_selected = 0;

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

static void play_recording(SDL_Renderer *ren, int pad_handle, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return;

    usrv_header_t hdr;
    if (fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) || memcmp(hdr.magic, "USRV", 4) != 0) {
        fclose(f);
        return;
    }
    if (hdr.width == 0 || hdr.height == 0 || hdr.width > 3840 || hdr.height > 2160) {
        fclose(f);
        return;
    }

    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, hdr.width, hdr.height);
    if (!tex) {
        fclose(f);
        return;
    }

    uint32_t frame_bytes = hdr.width * hdr.height * 4;
    uint8_t *frame_buf = (uint8_t *)malloc(frame_bytes);
    if (!frame_buf) {
        SDL_DestroyTexture(tex);
        fclose(f);
        return;
    }

    uint32_t delay_ms = (hdr.fps > 0) ? (1000 / hdr.fps) : 33;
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

        SDL_UpdateTexture(tex, NULL, frame_buf, hdr.width * 4);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        SDL_Delay(delay_ms);
    }

    free(frame_buf);
    SDL_DestroyTexture(tex);
    fclose(f);
}

static void draw_bar(SDL_Renderer *ren, int x, int y, int w, int h, Uint8 r, Uint8 g, Uint8 b) {
    SDL_Rect rc = {x, y, w, h};
    SDL_SetRenderDrawColor(ren, r, g, b, 255);
    SDL_RenderFillRect(ren, &rc);
}

int main(void) {
    mkdir(REC_DIR, 0777);
    usr_ipc_init();

    scePadInit();
    int pad_handle = scePadOpen(0xFF, 0, 0, NULL);

    SDL_Init(SDL_INIT_VIDEO);
    SDL_Window *win = SDL_CreateWindow("UniversalScreenRec", 0, 0, SCREEN_W, SCREEN_H, 0);
    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);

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
                play_recording(ren, pad_handle, g_files[g_selected].full_path);
                prev_btn = 0xFFFFFFFF;
            }
            if ((pressed & ORBIS_PAD_BUTTON_TRIANGLE) && g_file_count > 0) {
                unlink(g_files[g_selected].full_path);
                scan_recordings();
            }
        }

        /* Background */
        SDL_SetRenderDrawColor(ren, 14, 20, 36, 255);
        SDL_RenderClear(ren);

        /* Top Header & Start/Stop Status Bar */
        draw_bar(ren, 80, 60, SCREEN_W - 160, 120, 24, 38, 68);
        if (ipc.is_recording) {
            draw_bar(ren, 110, 95, 50, 50, 235, 40, 55); /* Red REC indicator */
        } else {
            draw_bar(ren, 110, 95, 50, 50, 45, 190, 110); /* Green Ready indicator */
        }

        /* Gallery Cards */
        int visible = 8;
        int start_idx = (g_selected >= visible) ? (g_selected - visible + 1) : 0;
        for (int i = 0; i < visible && (start_idx + i) < g_file_count; i++) {
            int idx = start_idx + i;
            int y = 220 + i * 95;
            if (idx == g_selected) {
                draw_bar(ren, 80, y, SCREEN_W - 160, 80, 45, 135, 230);
            } else {
                draw_bar(ren, 80, y, SCREEN_W - 160, 80, 24, 34, 58);
            }
            /* Thumbnail preview badge */
            draw_bar(ren, 100, y + 12, 96, 56, 12, 18, 32);
        }

        /* Bottom Controls Bar: [Square] Start/Stop | [X] Play | [Triangle] Delete | [O] Back */
        draw_bar(ren, 80, SCREEN_H - 100, SCREEN_W - 160, 50, 20, 30, 52);

        SDL_RenderPresent(ren);
        SDL_Delay(16);
    }

    return 0;
}
