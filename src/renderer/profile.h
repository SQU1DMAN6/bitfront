#ifndef BF_RENDER_PROFILE_H
#define BF_RENDER_PROFILE_H

#include <stdbool.h>
#include <stdint.h>

enum
{
    PROFILE_SLOTS = 12,
    PROFILE_PASSES = 2
};

typedef struct
{
    unsigned ids[PROFILE_SLOTS][PROFILE_PASSES];
    bool pending[PROFILE_SLOTS], enabled;
    unsigned index, samples, frames;
    uint64_t gpu[PROFILE_PASSES], cpu[PROFILE_PASSES],
        draws, culled;
} RenderProfile;

void profile_create (RenderProfile *profile);
void profile_begin (RenderProfile *profile, unsigned pass);
void profile_end (RenderProfile *profile);
void profile_frame (RenderProfile *profile);
void profile_log (RenderProfile *profile);
void profile_destroy (RenderProfile *profile);
#endif
