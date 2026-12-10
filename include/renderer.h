#ifndef BF_RENDERER_H
#define BF_RENDERER_H

#include "camera.h"
#include "scene.h"

typedef struct Renderer Renderer;

/* Requires a current OpenGL 3.3 core context. Destroy
 * before the context. */
Renderer *renderer_create (const Scene *scene);
void renderer_destroy (Renderer *renderer);
bool renderer_resize (Renderer *renderer,
                      int width,
                      int height);
bool renderer_draw (const Renderer *renderer,
                    const Scene *scene,
                    CameraView view,
                    bool diagnostic);
bool renderer_capture (const Renderer *renderer,
                       const char *path);
void renderer_size (const Renderer *renderer,
                    int *width,
                    int *height);

#endif
