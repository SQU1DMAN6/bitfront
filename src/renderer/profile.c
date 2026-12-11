#define GL_GLEXT_PROTOTYPES
#include "profile.h"
#include "../../include/log.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

void profile_create (
    RenderProfile *p
)
{
    GLint bits = 0;
    glGetQueryiv(GL_TIME_ELAPSED,
                 GL_QUERY_COUNTER_BITS,
                 &bits);
    if (bits > 0)
    {
        glGenQueries(PROFILE_SLOTS * PROFILE_PASSES,
                     p->ids[0]);
        p->enabled = true;
    }
}

static void collect (
    RenderProfile *p, unsigned slot
)
{
    if (p->pending[slot])
    {
        GLint ready;
        glGetQueryObjectiv(p->ids[slot][PROFILE_PASSES - 1],
                           GL_QUERY_RESULT_AVAILABLE,
                           &ready);
        if (ready)
        {
            for (unsigned i = 0; i < PROFILE_PASSES; i++)
            {
                GLuint64 ns;
                glGetQueryObjectui64v(p->ids[slot][i],
                                      GL_QUERY_RESULT,
                                      &ns);
                p->gpu[i] += ns;
            }
            p->samples++;
            p->pending[slot] = false;
        }
    }
}

void profile_begin (
    RenderProfile *p, unsigned pass
)
{
    if (p->enabled && !p->pending[p->index])
    {
        glBeginQuery(GL_TIME_ELAPSED,
                     p->ids[p->index][pass]);
    }
}

void profile_end (
    RenderProfile *p
)
{
    if (p->enabled && !p->pending[p->index])
    {
        glEndQuery(GL_TIME_ELAPSED);
    }
}

void profile_frame (
    RenderProfile *p
)
{
    if (p->enabled)
    {
        p->pending[p->index] = true;
        p->index = (p->index + 1) % PROFILE_SLOTS;
        collect(p, p->index);
    }
}

void profile_log (
    RenderProfile *p
)
{
    for (unsigned i = 0; i < PROFILE_SLOTS; i++)
    {
        collect(p, i);
    }
    if (p->frames)
    {
        bf_log("profile",
               "CPU submit_ms=%.3f post_submit_ms=%.3f "
               "draws=%.1f culled=%.1f frames=%u",
               p->cpu[0] * 1e-6 / p->frames,
               p->cpu[1] * 1e-6 / p->frames,
               (double)p->draws / p->frames,
               (double)p->culled / p->frames,
               p->frames);
    }
    if (p->samples)
    {
        bf_log("profile",
               "GPU scene_ms=%.3f post_ms=%.3f samples=%u",
               p->gpu[0] * 1e-6 / p->samples,
               p->gpu[1] * 1e-6 / p->samples,
               p->samples);
    }
}

void profile_destroy (
    RenderProfile *p
)
{
    if (p->enabled)
    {
        glDeleteQueries(PROFILE_PASSES * PROFILE_SLOTS,
                        p->ids[0]);
    }
}
