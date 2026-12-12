#include "../../../include/replay.h"
#include "../../../include/log.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Replay
{
    FILE *stream;
    const char *path;
    unsigned line, frame;
    bool ready, ended;
    char action[32], first[64], second[64];
    int words;
};

static bool next (
    Replay *r
)
{
    char line[256];
    while (fgets(line, sizeof(line), r->stream) != NULL)
    {
        r->line++;
        const char *start = line;
        while (isspace((unsigned char)*start))
        {
            start++;
        }
        if (*start == '#' || *start == '\0')
        {
            continue;
        }
        unsigned frame;
        char extra;
        r->words = sscanf(start,
                          "%u %31s %63s %63s %c",
                          &frame,
                          r->action,
                          r->first,
                          r->second,
                          &extra);
        if (r->words < 2 || r->words > 4 ||
            frame < r->frame || frame > 12000 ||
            !isdigit((unsigned char)*start))
        {
            bf_log("error",
                   "%s line %u: invalid or out-of-order "
                   "replay action",
                   r->path,
                   r->line);
            return false;
        }
        r->frame = frame;
        r->ready = true;
        return true;
    }
    r->ready = false;
    return !ferror(r->stream);
}

Replay *replay_open (
    const char *path
)
{
    Replay *r = calloc(1, sizeof(*r));
    if (r == NULL)
    {
        return NULL;
    }
    r->path = path;
    r->stream = fopen(path, "r");
    if (r->stream == NULL)
    {
        perror(path);
        replay_close(r);
        return NULL;
    }
    if (!next(r))
    {
        replay_close(r);
        return NULL;
    }
    return r;
}

void replay_close (
    Replay *r
)
{
    if (r != NULL)
    {
        if (r->stream != NULL)
        {
            fclose(r->stream);
        }
        free(r);
    }
}

static bool parse_extent (
    const char *text, int *size
)
{
    char *end;
    long value = strtol(text, &end, 10);
    if (*end != '\0' || value < 64 || value > 4096)
    {
        return false;
    }
    *size = (int)value;
    return true;
}

static bool mouse_value (
    const char *text, float *value
)
{
    char *end;
    *value = strtof(text, &end);
    return *end == '\0' && isfinite(*value) &&
           fabsf(*value) <= 3000;
}

static bool action (
    Replay *r, SDL_Window *window, char sample[64]
)
{
    SDL_Event event = {0};
    SDL_WindowID id = SDL_GetWindowID(window);
    if (strcmp(r->action, "key") == 0 && r->words == 4)
    {
        for (char *character = r->first; *character;
             character++)
        {
            if (*character == '_')
            {
                *character = ' ';
            }
        }
        SDL_Scancode code =
            SDL_GetScancodeFromName(r->first);
        bool down = strcmp(r->second, "down") == 0;
        if (code == SDL_SCANCODE_UNKNOWN ||
            (!down && strcmp(r->second, "up") != 0))
        {
            return false;
        }
        event.key = (SDL_KeyboardEvent){
            .type = down ? SDL_EVENT_KEY_DOWN
                         : SDL_EVENT_KEY_UP,
            .windowID = id,
            .scancode = code,
            .down = down};
    }
    else if (strcmp(r->action, "mouse") == 0 &&
             r->words == 4)
    {
        float x, y;
        if (!mouse_value(r->first, &x) ||
            !mouse_value(r->second, &y))
        {
            return false;
        }
        event.motion = (SDL_MouseMotionEvent){
            .type = SDL_EVENT_MOUSE_MOTION,
            .windowID = id,
            .xrel = x,
            .yrel = y};
    }
    else if (strcmp(r->action, "resize") == 0 &&
             r->words == 4)
    {
        int w, h;
        if (!parse_extent(r->first, &w) ||
            !parse_extent(r->second, &h))
        {
            return false;
        }
        if (!SDL_SetWindowSize(window, w, h))
        {
            bf_log("error",
                   "Replay resize: %s",
                   SDL_GetError());
            return false;
        }
        return true;
    }
    else if (strcmp(r->action, "sample") == 0 &&
             r->words == 3)
    {
        if (*sample != '\0' ||
            strspn(
                r->first,
                "abcdefghijklmnopqrstuvwxyz0123456789-"
            ) != strlen(r->first))
        {
            return false;
        }
        strcpy(sample, r->first);
        return true;
    }
    else if (strcmp(r->action, "focus") == 0 &&
             r->words == 3)
    {
        if (strcmp(r->first, "lost") &&
            strcmp(r->first, "gained"))
        {
            return false;
        }
        event.window = (SDL_WindowEvent){
            .type = strcmp(r->first, "lost") == 0
                        ? SDL_EVENT_WINDOW_FOCUS_LOST
                        : SDL_EVENT_WINDOW_FOCUS_GAINED,
            .windowID = id};
    }
    else if (strcmp(r->action, "quit") == 0 &&
             r->words == 2)
    {
        event.type = SDL_EVENT_QUIT;
        r->ended = true;
    }
    else
    {
        return false;
    }
    return SDL_PushEvent(&event);
}

bool replay_poll (
    Replay *r,
    unsigned frame,
    SDL_Window *window,
    char sample[64]
)
{
    while (r->ready && r->frame == frame)
    {
        if (!action(r, window, sample) || !next(r) ||
            (r->ended && r->ready))
        {
            bf_log(
                "error",
                "%s line %u: unable to apply replay action",
                r->path,
                r->line
            );
            return false;
        }
    }
    return true;
}

bool replay_finished (
    const Replay *r
)
{
    return !r->ready;
}
