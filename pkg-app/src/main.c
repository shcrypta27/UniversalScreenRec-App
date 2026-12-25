/* UniversalScreenRec controller app (PS4 homebrew UI scaffold).
 * This app sends control requests to the PRX. It does NOT capture video yet.
 * Build with an SDL2 port compiled for the same OpenOrbis toolchain.
 */
#include <SDL2/SDL.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define CONTROL_DIR "/user/data/UniversalRec"
#define COMMAND_FILE CONTROL_DIR "/cmd"
#define STATUS_FILE CONTROL_DIR "/status"

static void send_command(char c) {
    FILE *f = fopen(COMMAND_FILE, "wb");
    if (!f) return;
    (void)fwrite(&c, 1, 1, f);
    fclose(f);
}

static void read_status(char *out, size_t cap) {
    FILE *f;
    if (!cap) return;
    snprintf(out, cap, "No plugin status");
    f = fopen(STATUS_FILE, "rb");
    if (!f) return;
    size_t n = fread(out, 1, cap - 1, f);
    out[n] = '\0';
    fclose(f);
}

static void draw_text(SDL_Renderer *r, int x, int y, const char *s) {
    /* Keep dependencies small: render a readable menu using SDL primitives.
       Replace this helper with SDL_ttf when an SDL_ttf PS4 port is available. */
    (void)r; (void)x; (void)y; (void)s;
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) return 1;
    SDL_Window *window = SDL_CreateWindow("UniversalScreenRec", SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_SHOWN);
    if (!window) { SDL_Quit(); return 2; }
    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer) { SDL_DestroyWindow(window); SDL_Quit(); return 3; }

    SDL_GameController *pad = NULL;
    if (SDL_NumJoysticks() > 0 && SDL_IsGameController(0)) pad = SDL_GameControllerOpen(0);
    int running = 1;
    char status[128];
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = 0;
            if (e.type == SDL_CONTROLLERBUTTONDOWN) {
                switch (e.cbutton.button) {
                    case SDL_CONTROLLER_BUTTON_A: send_command('1'); break; /* Request start */
                    case SDL_CONTROLLER_BUTTON_B: send_command('0'); break; /* Request stop */
                    case SDL_CONTROLLER_BUTTON_X: send_command('s'); break; /* Status */
                    case SDL_CONTROLLER_BUTTON_Y: running = 0; break;       /* Exit */
                    default: break;
                }
            }
            if (e.type == SDL_KEYDOWN) {
                switch (e.key.keysym.sym) {
                    case SDLK_RETURN: send_command('1'); break;
                    case SDLK_BACKSPACE: send_command('0'); break;
                    case SDLK_s: send_command('s'); break;
                    case SDLK_ESCAPE: running = 0; break;
                    default: break;
                }
            }
        }
        read_status(status, sizeof(status));
        SDL_SetRenderDrawColor(renderer, 8, 12, 22, 255);
        SDL_RenderClear(renderer);
        SDL_Rect panel = { 90, 90, 1100, 540 };
        SDL_SetRenderDrawColor(renderer, 20, 32, 52, 255);
        SDL_RenderFillRect(renderer, &panel);
        SDL_SetRenderDrawColor(renderer, 40, 170, 230, 255);
        SDL_Rect accent = { 90, 90, 8, 540 };
        SDL_RenderFillRect(renderer, &accent);
        /* Text rendering intentionally left to SDL_ttf integration. */
        draw_text(renderer, 140, 140, "UniversalScreenRec");
        draw_text(renderer, 140, 240, "A / ENTER: Request start");
        draw_text(renderer, 140, 300, "B / BACKSPACE: Request stop");
        draw_text(renderer, 140, 360, "X / S: Read plugin status");
        draw_text(renderer, 140, 420, "Y / ESC: Exit");
        draw_text(renderer, 140, 520, status);
        SDL_RenderPresent(renderer);
        SDL_Delay(16);
    }
    if (pad) SDL_GameControllerClose(pad);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
