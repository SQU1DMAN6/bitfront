#ifndef BF_FRAMEBUFFER_H
#define BF_FRAMEBUFFER_H

#include <stdbool.h>
typedef struct
{
    unsigned target, colour, depth, output, display;
    int width, height;
} Framebuffer;

bool framebuffer_create (Framebuffer *frame,
                         int width,
                         int height);
void framebuffer_destroy (Framebuffer *frame);
#endif
