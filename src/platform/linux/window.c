#include "../../../include/log.h"
#include "../../../include/platform.h"

bool platform_open (
    Platform *platform, bool diagnostic, bool replay
)
{
    if (!SDL_Init(SDL_INIT_VIDEO))
    {
        bf_log("error",
               "SDL video initialisation: %s",
               SDL_GetError());
        return false;
    }
    bf_log("platform",
           "SDL %d video=%s",
           SDL_GetVersion(),
           SDL_GetCurrentVideoDriver());
    if (!SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,
                             3) ||
        !SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,
                             3) ||
        !SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                             SDL_GL_CONTEXT_PROFILE_CORE) ||
        !SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1))
    {
        bf_log("error",
               "OpenGL context attributes: %s",
               SDL_GetError());
        return false;
    }
    const char *title = diagnostic
                            ? "FtR BitFront | Esc to exit"
                            : "FtR BitFront";
    platform->window =
        SDL_CreateWindow(title,
                         replay ? 640 : 1152,
                         replay ? 360 : 648,
                         SDL_WINDOW_OPENGL |
                             SDL_WINDOW_RESIZABLE |
                             SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (platform->window == NULL)
    {
        bf_log("error",
               "Window creation: %s",
               SDL_GetError());
        return false;
    }
    platform->context =
        SDL_GL_CreateContext(platform->window);
    if (platform->context == NULL)
    {
        bf_log("error",
               "OpenGL context creation: %s",
               SDL_GetError());
        return false;
    }
    if (!SDL_GL_SetSwapInterval(replay ? 0 : 1))
    {
        bf_log("platform",
               "Swap interval unavailable: %s",
               SDL_GetError());
    }
    if (!diagnostic && !replay &&
        !SDL_SetWindowRelativeMouseMode(platform->window,
                                        true))
    {
        bf_log("warning",
               "Relative mouse mode: %s",
               SDL_GetError());
    }
    return true;
}

void platform_close (
    Platform *platform
)
{
    if (platform->context != NULL &&
        !SDL_GL_DestroyContext(platform->context))
    {
        bf_log("warning",
               "Destroying OpenGL context: %s",
               SDL_GetError());
    }
    SDL_DestroyWindow(platform->window);
    SDL_Quit();
    *platform = (Platform){0};
}
