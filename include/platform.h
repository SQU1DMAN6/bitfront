#ifndef BF_PLATFORM_H
#define BF_PLATFORM_H

#include <SDL3/SDL.h>

typedef struct
{
    SDL_Window *window;
    SDL_GLContext context;
} Platform;

/* Initialises SDL video and owns the window and OpenGL
 * context. */
bool platform_open (Platform *platform,
                    bool diagnostic,
                    bool replay);
void platform_close (Platform *platform);

typedef struct
{
    bool held[SDL_SCANCODE_COUNT];
    bool crouch, prone, vault, jump, query, capture, quit,
        debug, render_view, render_ao;
    float mouse_x, mouse_y;
} Input;

/* Collect held controls and retain action edges until the
 * next simulation tick. */
void input_collect (Input *input,
                    SDL_Window *window,
                    bool replay);
void input_consume (Input *input);

#endif
