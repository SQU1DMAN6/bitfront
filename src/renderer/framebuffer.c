#define GL_GLEXT_PROTOTYPES
#include <SDL3/SDL_opengl.h>

#include "../../include/log.h"
#include "framebuffer.h"
#include <stdbool.h>
#include <stddef.h>

void framebuffer_destroy (
    Framebuffer *frame
)
{
    glDeleteTextures(1, &frame->depth);
    glDeleteTextures(1, &frame->colour);
    glDeleteTextures(1, &frame->display);
    glDeleteFramebuffers(1, &frame->target);
    glDeleteFramebuffers(1, &frame->output);
    *frame = (Framebuffer){0};
}

static void attachment (
    GLuint *texture,
    int width,
    int height,
    GLint format,
    GLenum channels,
    GLenum type,
    GLenum point
)
{
    glGenTextures(1, texture);
    glBindTexture(GL_TEXTURE_2D, *texture);
    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 format,
                 width,
                 height,
                 0,
                 channels,
                 type,
                 NULL);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_MIN_FILTER,
                    GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_MAG_FILTER,
                    GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_WRAP_S,
                    GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_WRAP_T,
                    GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER, point, GL_TEXTURE_2D, *texture, 0
    );
}

bool framebuffer_create (
    Framebuffer *frame, int width, int height
)
{
    *frame =
        (Framebuffer){.width = width, .height = height};
    glGenFramebuffers(1, &frame->target);
    glBindFramebuffer(GL_FRAMEBUFFER, frame->target);
    attachment(&frame->colour,
               width,
               height,
               GL_RGBA16F,
               GL_RGBA,
               GL_HALF_FLOAT,
               GL_COLOR_ATTACHMENT0);
    attachment(&frame->depth,
               width,
               height,
               GL_DEPTH_COMPONENT24,
               GL_DEPTH_COMPONENT,
               GL_UNSIGNED_INT,
               GL_DEPTH_ATTACHMENT);
    GLenum hdr = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glGenFramebuffers(1, &frame->output);
    glBindFramebuffer(GL_FRAMEBUFFER, frame->output);
    attachment(&frame->display,
               width,
               height,
               GL_RGBA8,
               GL_RGBA,
               GL_UNSIGNED_BYTE,
               GL_COLOR_ATTACHMENT0);
    GLenum output =
        glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    GLenum error = glGetError();
    if (hdr != GL_FRAMEBUFFER_COMPLETE ||
        output != GL_FRAMEBUFFER_COMPLETE ||
        error != GL_NO_ERROR)
    {
        bf_log("error",
               "Framebuffer %dx%d incomplete, HDR=%#x "
               "output=%#x error=%#x",
               width,
               height,
               hdr,
               output,
               error);
        framebuffer_destroy(frame);
        return false;
    }
    bf_log("resource",
           "Framebuffer %dx%d HDR=RGBA16F depth=24 "
           "output=RGBA8 estimated_bytes=%zu",
           width,
           height,
           (size_t)width * height * 16);
    return true;
}
