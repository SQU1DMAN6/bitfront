#include "../../../include/log.h"
#include "../../../include/platform.h"

#include <string.h>

static void key_event (
    Input *input, SDL_KeyboardEvent key
)
{
    SDL_Scancode code = key.scancode;
    bool pressed = key.type == SDL_EVENT_KEY_DOWN;
    if ((unsigned)code >= SDL_SCANCODE_COUNT)
    {
        return;
    }
    input->held[code] = pressed;
    if (!pressed || key.repeat)
    {
        return;
    }
    switch (code)
    {
    case SDL_SCANCODE_ESCAPE:
        input->quit = true;
        break;
    case SDL_SCANCODE_C:
        input->crouch = true;
        break;
    case SDL_SCANCODE_Z:
        input->prone = true;
        break;
    case SDL_SCANCODE_SPACE:
        input->jump = true;
        break;
    case SDL_SCANCODE_V:
        input->vault = true;
        break;
    case SDL_SCANCODE_F6:
        input->camera_mode = true;
        break;
    case SDL_SCANCODE_F3:
        input->debug = true;
        break;
    case SDL_SCANCODE_F:
        input->query = true;
        break;
    case SDL_SCANCODE_F4:
        input->render_view = true;
        break;
    case SDL_SCANCODE_F5:
        input->render_ao = true;
        break;
    case SDL_SCANCODE_F12:
        input->capture = true;
        break;
    default:
        break;
    }
}

bool input_alt (
    const Input *input
)
{
    return input->held[SDL_SCANCODE_LALT] ||
           input->held[SDL_SCANCODE_RALT];
}

void input_collect (
    Input *input, SDL_Window *window, bool replay
)
{
    SDL_Event event;
    SDL_WindowID id = SDL_GetWindowID(window);
    while (SDL_PollEvent(&event))
    {
        switch (event.type)
        {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            input->quit = true;
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (event.key.windowID == id &&
                (!input->unfocused ||
                 event.type == SDL_EVENT_KEY_UP))
            {
                key_event(input, event.key);
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (event.motion.windowID == id &&
                !input->unfocused &&
                (replay ||
                 SDL_GetWindowRelativeMouseMode(window)))
            {
                if (input_alt(input))
                {
                    input->free_x += event.motion.xrel;
                    input->free_y += event.motion.yrel;
                }
                else
                {
                    input->mouse_x += event.motion.xrel;
                    input->mouse_y += event.motion.yrel;
                }
            }
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            if (event.window.windowID == id)
            {
                input->unfocused = true;
                input->camera_mode = false;
                memset(input->held, 0, sizeof(input->held));
                input_consume(input);
            }
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            if (event.window.windowID == id)
            {
                input->unfocused = false;
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (!replay &&
                !SDL_GetWindowRelativeMouseMode(window) &&
                !SDL_SetWindowRelativeMouseMode(window,
                                                true))
            {
                bf_log("warning",
                       "Capturing relative mouse input: %s",
                       SDL_GetError());
            }
            break;
        default:
            break;
        }
    }
}

void input_consume (
    Input *input
)
{
    input->crouch = input->prone = input->vault =
        input->jump = input->query = false;
    input->mouse_x = input->mouse_y = input->free_x =
        input->free_y = 0;
}
