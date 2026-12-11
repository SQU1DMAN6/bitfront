#ifndef BF_RENDERER_H
#define BF_RENDERER_H

#include "camera.h"
#include "scene.h"

typedef struct Renderer Renderer;

typedef enum
{
    VIEW_FINAL,
    VIEW_ALBEDO,
    VIEW_NORMALS,
    VIEW_ROUGHNESS,
    VIEW_METALLIC,
    VIEW_DEPTH,
    VIEW_SHADOW,
    VIEW_AO,
    VIEW_COUNT
} RenderView;

typedef enum
{
    MAP_ALBEDO,
    MAP_NORMAL,
    MAP_ROUGHNESS,
    MAP_METALLIC,
    MAP_AO,
    MAP_HEIGHT,
    MAP_COUNT
} MapKind;

typedef struct
{
    Vec3 sun_direction, sun_colour, fog_colour;
    float sun_intensity, ambient, exposure, shadow_distance,
        shadow_bias;
    float ao_radius, ao_strength, fog_density, cloud_cover,
        shadow_filter;
    int shadow_size;
    RenderView view;
    const char *maps[MAP_COUNT];
    bool ao, profile, wait_for_gpu;
} RenderConfig;

void renderer_lighting (RenderConfig *config,
                        bool overcast);
RenderConfig renderer_defaults (void);
const char *renderer_view_name (RenderView view);
void renderer_cycle_view (Renderer *renderer);
void renderer_toggle_ao (Renderer *renderer);
void renderer_profile (Renderer *renderer);

/* Requires a current OpenGL 3.3 core context. Destroy
 * before the context. */
Renderer *renderer_create (const Scene *scene,
                           RenderConfig config);
void renderer_destroy (Renderer *renderer);
bool renderer_resize (Renderer *renderer,
                      int width,
                      int height);
bool renderer_draw (Renderer *renderer,
                    const Scene *scene,
                    CameraView view,
                    bool diagnostic);
bool renderer_capture (const Renderer *renderer,
                       const char *path);
void renderer_size (const Renderer *renderer,
                    int *width,
                    int *height);

#endif
