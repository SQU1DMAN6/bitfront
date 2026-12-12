#define GL_GLEXT_PROTOTYPES
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include "../../include/log.h"
#include "../../include/renderer.h"
#include "framebuffer.h"
#include "indirect.h"
#include "material.h"
#include "material_texture.h"
#include "profile.h"
#include "shaders.inc"

#include <limits.h>
#include <math.h>
#include <stdlib.h>

typedef struct
{
    GLuint vao, vertices, indices, skin;
    GLsizei count;
    Bounds bounds;
} GpuMesh;

typedef struct
{
    Mat4 model;
    Vec3 colour;
    unsigned material, mesh, blades;
} Instance;

struct Renderer
{
    GLuint program, post, sky, materials, shadow;
    GLuint shadow_sampler, raw_sampler;
    GLuint optical_sampler, instances;
    Instance *visible_objects;
    MaterialTextures maps;
    IndirectField indirect;
    RenderConfig config;
    RenderProfile profile;
    Mat4 light_projection;
    Vec3 light_direction;
    GpuMesh meshes[MESH_COUNT];
    Framebuffer frame;
    GLint model, normal_model, model_handedness,
        view_projection, material, eye, colour, diagnostic;
    GLint forward, right, up, sky_scale, view_mode;
    GLint scatter_fade, vertex_indirect, earth_cut, skinned,
        bones, instanced, contact, contact_active;
    GLint post_view, post_ao, post_scale;
    GLint post_camera, post_turn, post_travel;
    CameraView previous_view;
    bool optics_tracking;
};

void renderer_lighting (
    RenderConfig *c, bool overcast
)
{
    c->sun_direction = V3(-.57f, .66f, -.48f);
    c->sun_colour =
        overcast ? V3(.95f, .97f, 1) : V3(1, .89f, .74f);
    c->sun_intensity = overcast ? .98f : 3.05f;
    c->ambient = overcast ? .64f : .34f;
    c->cloud_cover = overcast ? .84f : .25f;
    c->shadow_filter = overcast ? 1.85f : .82f;
    c->fog_colour = overcast ? V3(.34f, .385f, .406f)
                             : V3(.41f, .46f, .49f);
    c->fog_density = overcast ? .014f : .008f;
}

RenderConfig renderer_defaults (
    void
)
{
    RenderConfig c = {.exposure = 1,
                      .shadow_distance = 48,
                      .shadow_bias = .000075f,
                      .shadow_size = 2048,
                      .ao_radius = .42f,
                      .ao_strength = .62f,
                      .anisotropy = 1,
                      .indirect = true,
                      .scatter = true,
                      .optics = {.lens = -.024f,
                                 .vignette = .115f,
                                 .grain = .009f}};
    renderer_lighting(&c, true);
    return c;
}

const char *renderer_view_name (
    RenderView view
)
{
    const char *const names[] = {"final",
                                 "albedo",
                                 "normals",
                                 "roughness",
                                 "metallic",
                                 "depth",
                                 "shadow",
                                 "ao",
                                 "indirect",
                                 "detail"};
    return names[view];
}

void renderer_cycle_view (
    Renderer *r
)
{
    r->config.view = (r->config.view + 1) % VIEW_COUNT;
    bf_log("renderer",
           "View=%s",
           renderer_view_name(r->config.view));
}

void renderer_toggle_ao (
    Renderer *r
)
{
    r->config.ao = !r->config.ao;
    bf_log("renderer",
           "SSAO=%s",
           r->config.ao ? "on" : "off");
}

void renderer_profile (
    Renderer *r
)
{
    profile_log(&r->profile);
}

typedef struct
{
    const char *const *lines;
    GLsizei count;
} ShaderSource;

#define SOURCE(lines)                                      \
    ((ShaderSource){lines,                                 \
                    sizeof(lines) / sizeof((lines)[0])})

static GLuint shader (
    GLenum kind, ShaderSource source
)
{
    GLuint id = glCreateShader(kind);
    if (id == 0)
    {
        bf_log("error", "Unable to allocate OpenGL shader");
        return 0;
    }
    glShaderSource(id, source.count, source.lines, NULL);
    glCompileShader(id);
    GLint compiled;
    glGetShaderiv(id, GL_COMPILE_STATUS, &compiled);
    if (!compiled)
    {
        char message[2048];
        glGetShaderInfoLog(
            id, sizeof(message), NULL, message
        );
        bf_log("error",
               "%s shader: %s",
               kind == GL_VERTEX_SHADER ? "Vertex"
                                        : "Fragment",
               message);
        glDeleteShader(id);
        return 0;
    }
    return id;
}

static GLuint program_create (
    ShaderSource vertex_source, ShaderSource fragment_source
)
{
    GLuint vertex = shader(GL_VERTEX_SHADER, vertex_source);
    GLuint fragment =
        shader(GL_FRAGMENT_SHADER, fragment_source);
    GLuint program = 0;
    if (vertex && fragment)
    {
        program = glCreateProgram();
        glAttachShader(program, vertex);
        glAttachShader(program, fragment);
        glLinkProgram(program);
        GLint linked;
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (!linked)
        {
            char message[2048];
            glGetProgramInfoLog(
                program, sizeof(message), NULL, message
            );
            bf_log("error", "Shader program: %s", message);
            glDeleteProgram(program);
            program = 0;
        }
    }
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    return program;
}

static bool upload (
    GpuMesh *gpu, const Mesh *mesh
)
{
    if (mesh->index_count > INT_MAX)
    {
        return false;
    }
    Vertex *vertices =
        malloc(mesh->vertex_count * sizeof(*vertices));
    if (vertices == NULL || !mesh_tangents(mesh, vertices))
    {
        free(vertices);
        return false;
    }
    gpu->bounds = bounds_empty();
    for (size_t i = 0; i < mesh->vertex_count; i++)
    {
        gpu->bounds = bounds_include(gpu->bounds,
                                     vertices[i].position);
    }
    glGenVertexArrays(1, &gpu->vao);
    glGenBuffers(1, &gpu->vertices);
    glGenBuffers(1, &gpu->indices);
    glBindVertexArray(gpu->vao);
    glBindBuffer(GL_ARRAY_BUFFER, gpu->vertices);
    glBufferData(GL_ARRAY_BUFFER,
                 (GLsizeiptr)(mesh->vertex_count *
                              sizeof(Vertex)),
                 vertices,
                 GL_STATIC_DRAW);
    free(vertices);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->indices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 (GLsizeiptr)(mesh->index_count *
                              sizeof(uint32_t)),
                 mesh->indices,
                 GL_STATIC_DRAW);
    const size_t offsets[] = {offsetof(Vertex, position),
                              offsetof(Vertex, normal),
                              offsetof(Vertex, u),
                              offsetof(Vertex, tint),
                              offsetof(Vertex, tangent)};
    const int sizes[] = {3, 3, 2, 3, 4};
    for (GLuint i = 0; i < sizeof(sizes) / sizeof(sizes[0]);
         i++)
    {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i,
                              sizes[i],
                              GL_FLOAT,
                              GL_FALSE,
                              sizeof(Vertex),
                              (const void *)offsets[i]);
    }
    if (mesh->skin)
    {
        glGenBuffers(1, &gpu->skin);
        glBindBuffer(GL_ARRAY_BUFFER, gpu->skin);
        glBufferData(GL_ARRAY_BUFFER,
                     (GLsizeiptr)(mesh->vertex_count *
                                  sizeof(SkinWeight)),
                     mesh->skin,
                     GL_STATIC_DRAW);
        glEnableVertexAttribArray(5);
        glVertexAttribIPointer(
            5, 2, GL_UNSIGNED_BYTE, sizeof(SkinWeight), NULL
        );
        glEnableVertexAttribArray(6);
        glVertexAttribPointer(
            6,
            1,
            GL_FLOAT,
            GL_FALSE,
            sizeof(SkinWeight),
            (const void *)offsetof(SkinWeight, blend)
        );
    }
    gpu->count = (GLsizei)mesh->index_count;
    GLenum error = glGetError();
    if (error != GL_NO_ERROR)
    {
        bf_log("error",
               "Mesh upload failed with OpenGL error %#x",
               error);
        return false;
    }
    bf_log("resource",
           "Mesh uploaded vertices=%zu triangles=%zu",
           mesh->vertex_count,
           mesh->index_count / 3);
    return true;
}

static bool scatter_mesh (
    MeshKind kind
)
{
    return kind >= MESH_SCATTER && kind < MESH_SCATTER_END;
}

static bool battlefield_tile (
    MeshKind kind
)
{
    return kind >= MESH_BATTLEFIELD_TILE &&
           kind < MESH_BATTLEFIELD_TILE_END;
}

static bool hidden_mesh (
    const Scene *scene, MeshKind kind
)
{
    return scene->battlefield && kind == MESH_TERRAIN;
}

static bool bake_shadows (
    Renderer *r, const Scene *scene
)
{
    Uint64 start = SDL_GetTicksNS();
    const int size = r->config.shadow_size;
    const float radius = scene->battlefield
                             ? 130.f
                             : r->config.shadow_distance,
                near = 4, far = 2 * radius + 62;
    Vec3 direction = r->light_direction;
    Mat4 light_view =
        mat_view(vscale(direction, radius + 32),
                 vscale(direction, -1),
                 fabsf(direction.y) > .98f ? V3(0, 0, 1)
                                           : V3(0, 1, 0));
    Mat4 ortho = {{1 / radius,
                   0,
                   0,
                   0,
                   0,
                   1 / radius,
                   0,
                   0,
                   0,
                   0,
                   -2 / (far - near),
                   0,
                   0,
                   0,
                   -(far + near) / (far - near),
                   1}};
    r->light_projection = mat_mul(ortho, light_view);
    GLuint program = program_create(SOURCE(shadow_vert),
                                    SOURCE(shadow_frag));
    if (program == 0)
    {
        return false;
    }
    glGenTextures(1, &r->shadow);
    glBindTexture(GL_TEXTURE_2D, r->shadow);
    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 GL_DEPTH_COMPONENT24,
                 size,
                 size,
                 0,
                 GL_DEPTH_COMPONENT,
                 GL_UNSIGNED_INT,
                 NULL);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_MIN_FILTER,
                    GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_MAG_FILTER,
                    GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_WRAP_S,
                    GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_WRAP_T,
                    GL_CLAMP_TO_BORDER);
    const GLfloat clear[] = {1, 1, 1, 1};
    glTexParameterfv(GL_TEXTURE_2D,
                     GL_TEXTURE_BORDER_COLOR,
                     clear);
    glGenSamplers(1, &r->raw_sampler);
    glSamplerParameteri(r->raw_sampler,
                        GL_TEXTURE_MIN_FILTER,
                        GL_NEAREST);
    glSamplerParameteri(r->raw_sampler,
                        GL_TEXTURE_MAG_FILTER,
                        GL_NEAREST);
    glGenSamplers(1, &r->shadow_sampler);
    glSamplerParameteri(r->shadow_sampler,
                        GL_TEXTURE_MIN_FILTER,
                        GL_LINEAR);
    glSamplerParameteri(r->shadow_sampler,
                        GL_TEXTURE_MAG_FILTER,
                        GL_LINEAR);
    glSamplerParameteri(r->shadow_sampler,
                        GL_TEXTURE_WRAP_S,
                        GL_CLAMP_TO_BORDER);
    glSamplerParameteri(r->shadow_sampler,
                        GL_TEXTURE_WRAP_T,
                        GL_CLAMP_TO_BORDER);
    glSamplerParameterfv(r->shadow_sampler,
                         GL_TEXTURE_BORDER_COLOR,
                         clear);
    glSamplerParameteri(r->shadow_sampler,
                        GL_TEXTURE_COMPARE_MODE,
                        GL_COMPARE_REF_TO_TEXTURE);
    glSamplerParameteri(r->shadow_sampler,
                        GL_TEXTURE_COMPARE_FUNC,
                        GL_LEQUAL);
    GLuint target = 0;
    glGenFramebuffers(1, &target);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glFramebufferTexture2D(GL_FRAMEBUFFER,
                           GL_DEPTH_ATTACHMENT,
                           GL_TEXTURE_2D,
                           r->shadow,
                           0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    GLenum status =
        glCheckFramebufferStatus(GL_FRAMEBUFFER);
    GLuint timers[2] = {0};
    GLint bits = 0;
    if (r->config.profile)
    {
        glGetQueryiv(GL_TIMESTAMP,
                     GL_QUERY_COUNTER_BITS,
                     &bits);
    }
    if (status == GL_FRAMEBUFFER_COMPLETE)
    {
        if (bits > 0)
        {
            glGenQueries(2, timers);
            glQueryCounter(timers[0], GL_TIMESTAMP);
        }
        glViewport(0, 0, size, size);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.f, 1);
        glClear(GL_DEPTH_BUFFER_BIT);
        glUseProgram(program);
        GLint model =
            glGetUniformLocation(program, "model");
        GLint projection =
            glGetUniformLocation(program,
                                 "light_projection");
        glUniformMatrix4fv(
            projection, 1, GL_FALSE, r->light_projection.m
        );
        for (size_t i = 0; i < scene->count; i++)
        {
            const Object *object = &scene->objects[i];
            MeshKind kind =
                scene_render_mesh(scene, object);
            if (hidden_mesh(scene, kind) ||
                (scatter_mesh(kind) &&
                 !r->config.scatter) ||
                (scene->battlefield && kind == MESH_GRASS))
            {
                continue;
            }
            const GpuMesh *mesh = &r->meshes[kind];
            glUniformMatrix4fv(
                model, 1, GL_FALSE, object->model.m
            );
            glBindVertexArray(mesh->vao);
            glDrawElements(GL_TRIANGLES,
                           mesh->count,
                           GL_UNSIGNED_INT,
                           NULL);
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
        if (timers[1])
        {
            glQueryCounter(timers[1], GL_TIMESTAMP);
        }
    }
    double submitted = (SDL_GetTicksNS() - start) * 1e-6;
    if (timers[1])
    {
        GLuint64 first, last;
        glGetQueryObjectui64v(timers[0],
                              GL_QUERY_RESULT,
                              &first);
        glGetQueryObjectui64v(timers[1],
                              GL_QUERY_RESULT,
                              &last);
        glDeleteQueries(2, timers);
        if (last >= first)
        {
            bf_log("profile",
                   "Static shadow bake GPU_ms=%.3f",
                   (last - first) * 1e-6);
        }
    }
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &target);
    glDeleteProgram(program);
    GLenum error = glGetError();
    if (status != GL_FRAMEBUFFER_COMPLETE ||
        error != GL_NO_ERROR)
    {
        bf_log("error",
               "Shadow framebuffer status=%#x OpenGL "
               "error=%#x",
               status,
               error);
        return false;
    }
    bf_log("resource",
           "Static sun shadows %dx%d depth=24 "
           "distance=%.1f bias=%.6f submit_ms=%.3f",
           size,
           size,
           radius,
           r->config.shadow_bias,
           submitted);
    return true;
}

static void material_filter (
    const Renderer *r, float requested
)
{
    bool supported = SDL_GL_ExtensionSupported(
                         "GL_EXT_texture_filter_anisotropic"
                     ) ||
                     SDL_GL_ExtensionSupported(
                         "GL_ARB_texture_filter_anisotropic"
                     );
    float amount = 1;
    if (requested > 1 && supported)
    {
        float limit;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &limit);
        amount = fminf(requested, limit);
        glBindTexture(GL_TEXTURE_2D_ARRAY, r->materials);
        glTexParameterf(GL_TEXTURE_2D_ARRAY,
                        GL_TEXTURE_MAX_ANISOTROPY,
                        amount);
        glBindTexture(GL_TEXTURE_2D, r->maps.normal);
        glTexParameterf(GL_TEXTURE_2D,
                        GL_TEXTURE_MAX_ANISOTROPY,
                        amount);
        for (size_t i = 0; i < r->maps.count; i++)
        {
            if (r->maps.cache[i].texture)
            {
                glBindTexture(GL_TEXTURE_2D,
                              r->maps.cache[i].texture);
                glTexParameterf(GL_TEXTURE_2D,
                                GL_TEXTURE_MAX_ANISOTROPY,
                                amount);
            }
        }
    }
    bf_log(
        "texture",
        "Anisotropy %.1fx (requested %.1fx, supported=%d)",
        amount,
        requested,
        supported
    );
}

Renderer *renderer_create (
    const Scene *scene,
    const CollisionWorld *world,
    RenderConfig config
)
{
    Renderer *r = calloc(1, sizeof(*r));
    if (r == NULL)
    {
        return NULL;
    }
    r->config = config;
    bf_log("renderer",
           "OpenGL %s | %s | %s | GLSL %s",
           glGetString(GL_VERSION),
           glGetString(GL_VENDOR),
           glGetString(GL_RENDERER),
           glGetString(GL_SHADING_LANGUAGE_VERSION));
    r->program = program_create(SOURCE(basic_vert),
                                SOURCE(basic_frag));
    r->post = program_create(SOURCE(post_vert),
                             SOURCE(post_frag));
    if (!r->program || !r->post)
    {
        renderer_destroy(r);
        return NULL;
    }
    r->view_mode =
        glGetUniformLocation(r->program, "render_view");
    r->model = glGetUniformLocation(r->program, "model");
    r->normal_model =
        glGetUniformLocation(r->program, "normal_model");
    r->model_handedness =
        glGetUniformLocation(r->program,
                             "model_handedness");
    r->view_projection =
        glGetUniformLocation(r->program, "view_projection");
    r->material =
        glGetUniformLocation(r->program, "material");
    r->eye = glGetUniformLocation(r->program, "eye");
    r->scatter_fade =
        glGetUniformLocation(r->program, "scatter_fade");
    r->earth_cut =
        glGetUniformLocation(r->program, "earth_cut");
    r->vertex_indirect =
        glGetUniformLocation(r->program, "vertex_indirect");
    r->colour =
        glGetUniformLocation(r->program, "base_colour");
    r->diagnostic =
        glGetUniformLocation(r->program, "diagnostic");
    r->forward =
        glGetUniformLocation(r->program, "view_forward");
    r->right =
        glGetUniformLocation(r->program, "view_right");
    r->up = glGetUniformLocation(r->program, "view_up");
    r->sky_scale =
        glGetUniformLocation(r->program, "sky_scale");
    glGenVertexArrays(1, &r->sky);
    r->skinned =
        glGetUniformLocation(r->program, "skinned");
    r->bones = glGetUniformLocation(r->program, "bones[0]");
    r->instanced =
        glGetUniformLocation(r->program, "instanced");
    if (scene->battlefield)
    {
        r->visible_objects =
            malloc(scene->count *
                   sizeof *r->visible_objects);
        if (!r->visible_objects)
        {
            renderer_destroy(r);
            return NULL;
        }
        glGenBuffers(1, &r->instances);
    }
    r->contact =
        glGetUniformLocation(r->program,
                             "character_contact[0]");
    r->contact_active =
        glGetUniformLocation(r->program, "contact_active");
    _Static_assert(
        CHARACTER_BONES == 16,
        "Character uniform palette must match the shader"
    );
    bool used[MESH_COUNT] = {[MESH_CUBE] = true};
    for (MeshKind kind = MESH_CHARACTER; kind < MESH_COUNT;
         kind++)
    {
        used[kind] = scene->meshes[kind].index_count > 0;
    }
    for (size_t i = 0; i < scene->count; i++)
    {
        MeshKind kind =
            scene_render_mesh(scene, &scene->objects[i]);
        if (!hidden_mesh(scene, kind))
        {
            used[kind] = true;
        }
    }
    size_t mesh_bytes = 0;
    for (size_t i = 0; i < MESH_COUNT; i++)
    {
        if (!used[i])
        {
            continue;
        }
        const Mesh *mesh = &scene->meshes[i];
        if (mesh->index_count &&
            !upload(&r->meshes[i], mesh))
        {
            renderer_destroy(r);
            return NULL;
        }
        mesh_bytes += mesh->vertex_count * sizeof(Vertex) +
                      mesh->index_count * sizeof(uint32_t);
    }
    bf_log("resource",
           "Indexed meshes estimated_bytes=%zu",
           mesh_bytes);
    glDepthFunc(GL_LESS);
    r->light_direction = vnormal(config.sun_direction);
    bool lit = false;
    for (size_t i = 0; i < scene->count; i++)
    {
        lit |= scene->objects[i].material != MAT_DIAGNOSTIC;
    }
    if (lit)
    {
        r->materials = material_texture_create();
        if (!r->materials ||
            !material_maps_create(&r->maps, &config) ||
            !bake_shadows(r, scene))
        {
            renderer_destroy(r);
            return NULL;
        }
        material_filter(r, config.anisotropy);
        if (config.indirect)
        {
            r->indirect =
                indirect_create(world, scene->battlefield);
            if (!r->indirect.texture)
            {
                bf_log("warning",
                       "Indirect field unavailable, using "
                       "hemisphere lighting");
            }
        }
    }
    glUseProgram(r->program);
    glUniform1i(
        glGetUniformLocation(r->program, "ambient_field"), 9
    );
    glUniform1i(glGetUniformLocation(r->program,
                                     "indirect_enabled"),
                r->indirect.texture != 0);
    glUniform3f(glGetUniformLocation(r->program,
                                     "field_origin"),
                r->indirect.origin.x,
                r->indirect.origin.y,
                r->indirect.origin.z);
    glUniform3f(glGetUniformLocation(
                    r->program, "field_inverse_extent"
                ),
                r->indirect.inverse_extent.x,
                r->indirect.inverse_extent.y,
                r->indirect.inverse_extent.z);
    glUniform1i(glGetUniformLocation(r->program,
                                     "material_atlas"),
                0);
    glUniform1i(
        glGetUniformLocation(r->program, "sun_depth"), 1
    );
    glUniformMatrix4fv(glGetUniformLocation(
                           r->program, "light_projection"
                       ),
                       1,
                       GL_FALSE,
                       r->light_projection.m);
    glUniform3f(glGetUniformLocation(r->program, "sun"),
                r->light_direction.x,
                r->light_direction.y,
                r->light_direction.z);
    glUniform3f(glGetUniformLocation(r->program, "haze"),
                config.fog_colour.x,
                config.fog_colour.y,
                config.fog_colour.z);
    glUniform1f(glGetUniformLocation(r->program,
                                     "fog_density"),
                config.fog_density);
    glUniform1f(glGetUniformLocation(r->program,
                                     "cloud_cover"),
                config.cloud_cover);
    glUniform1f(glGetUniformLocation(r->program,
                                     "shadow_filter"),
                config.shadow_filter);
    bf_log("light",
           "cloud_cover=%.2f filter=%.2f fog_density=%.4f "
           "fog_linear=(%.3f,%.3f,%.3f)",
           config.cloud_cover,
           config.shadow_filter,
           config.fog_density,
           config.fog_colour.x,
           config.fog_colour.y,
           config.fog_colour.z);
    float surfaces[MAT_COUNT][4];
    const Surface *presets = material_presets();
    for (int i = 0; i < MAT_COUNT; i++)
    {
        surfaces[i][0] = presets[i].roughness;
        surfaces[i][1] = presets[i].metallic;
        surfaces[i][2] = presets[i].ao;
        surfaces[i][3] = presets[i].relief;
    }
    glUniform4fv(glGetUniformLocation(r->program,
                                      "surfaces[0]"),
                 MAT_COUNT,
                 surfaces[0]);
    glUniform3f(glGetUniformLocation(r->program,
                                     "sun_colour"),
                config.sun_colour.x,
                config.sun_colour.y,
                config.sun_colour.z);
    glUniform1f(glGetUniformLocation(r->program,
                                     "sun_power"),
                config.sun_intensity);
    glUniform1f(glGetUniformLocation(r->program,
                                     "ambient_power"),
                config.ambient);
    glUniform1f(
        glGetUniformLocation(r->program,
                             "local_shadow_distance"),
        scene->battlefield ? config.shadow_distance : 0
    );
    glUniform1f(glGetUniformLocation(r->program,
                                     "shadow_bias"),
                config.shadow_bias);
    glUniform1i(glGetUniformLocation(r->program,
                                     "concrete_normal"),
                2);
    const char *const names[MAP_COUNT] = {"albedo_map",
                                          "normal_map",
                                          "rough_map",
                                          "metal_map",
                                          "ao_map",
                                          "height_map"};
    int mask = 0;
    for (int i = 0; i < MAP_COUNT; i++)
    {
        glUniform1i(glGetUniformLocation(r->program,
                                         names[i]),
                    3 + i);
        if (r->maps.maps[i])
        {
            mask |= 1 << i;
        }
    }
    glUniform1i(
        glGetUniformLocation(r->program, "map_mask"), mask
    );
    glUseProgram(r->post);
    glUniform1i(glGetUniformLocation(r->post, "hdr"), 0);
    glUniform1i(glGetUniformLocation(r->post, "depth_map"),
                1);
    glUniform1i(glGetUniformLocation(r->post, "shadow_map"),
                2);
    glUniform1f(glGetUniformLocation(r->post, "exposure"),
                config.exposure);
    glUniform1f(glGetUniformLocation(r->post,
                                     "ao_strength"),
                config.ao_strength);
    glUniform1f(glGetUniformLocation(r->post, "ao_radius"),
                config.ao_radius);
    r->post_view =
        glGetUniformLocation(r->post, "render_view");
    r->post_ao =
        glGetUniformLocation(r->post, "ao_enabled");
    r->post_scale =
        glGetUniformLocation(r->post, "projection_scale");
    r->post_camera =
        glGetUniformLocation(r->post, "camera_enabled");
    r->post_turn =
        glGetUniformLocation(r->post, "shutter_turn");
    r->post_travel =
        glGetUniformLocation(r->post, "shutter_travel");
    if (config.optics.enabled)
    {
        GLint optics =
            glGetUniformLocation(r->post,
                                 "optical_response");
        glUniform4f(optics,
                    config.optics.lens,
                    config.optics.vignette,
                    config.optics.grain,
                    config.optics.aberration);
        glGenSamplers(1, &r->optical_sampler);
        glSamplerParameteri(r->optical_sampler,
                            GL_TEXTURE_MIN_FILTER,
                            GL_LINEAR);
        glSamplerParameteri(r->optical_sampler,
                            GL_TEXTURE_MAG_FILTER,
                            GL_LINEAR);
        glSamplerParameteri(r->optical_sampler,
                            GL_TEXTURE_WRAP_S,
                            GL_CLAMP_TO_EDGE);
        glSamplerParameteri(r->optical_sampler,
                            GL_TEXTURE_WRAP_T,
                            GL_CLAMP_TO_EDGE);
    }
    bf_log("camera",
           "Effects=%s lens=%.3f vignette=%.3f grain=%.3f "
           "aberration=%.3f motion=%.3f",
           config.optics.enabled ? "on" : "off",
           config.optics.lens,
           config.optics.vignette,
           config.optics.grain,
           config.optics.aberration,
           config.optics.motion_blur);
    if (config.profile)
    {
        profile_create(&r->profile);
    }
    bf_log("renderer",
           "Metallic-roughness GGX HDR exposure=%.2f "
           "sun=%.2f ambient=%.2f view=%s SSAO=%d",
           config.exposure,
           config.sun_intensity,
           config.ambient,
           renderer_view_name(config.view),
           config.ao);
    bf_log("resource",
           "Texture estimated_bytes=%zu "
           "shadow_estimated_bytes=%zu",
           (r->materials
                ? (size_t)1024 * 1024 * 5 * 2 * 4 / 3
                : 0) +
               r->maps.bytes,
           r->shadow ? (size_t)config.shadow_size *
                           config.shadow_size * 4
                     : 0);
    return r;
}

void renderer_destroy (
    Renderer *r
)
{
    if (r == NULL)
    {
        return;
    }
    framebuffer_destroy(&r->frame);
    indirect_destroy(&r->indirect);
    material_maps_destroy(&r->maps);
    profile_destroy(&r->profile);
    glDeleteSamplers(1, &r->raw_sampler);
    glDeleteSamplers(1, &r->shadow_sampler);
    glDeleteSamplers(1, &r->optical_sampler);
    glDeleteTextures(1, &r->shadow);
    glDeleteTextures(1, &r->materials);
    for (size_t i = 0; i < MESH_COUNT; i++)
    {
        glDeleteBuffers(1, &r->meshes[i].indices);
        glDeleteBuffers(1, &r->meshes[i].vertices);
        glDeleteBuffers(1, &r->meshes[i].skin);
        glDeleteVertexArrays(1, &r->meshes[i].vao);
    }
    glDeleteVertexArrays(1, &r->sky);
    glDeleteBuffers(1, &r->instances);
    free(r->visible_objects);
    glDeleteProgram(r->program);
    glDeleteProgram(r->post);
    free(r);
}

bool renderer_resize (
    Renderer *r, int width, int height
)
{
    if (width <= 0 || height <= 0 ||
        (r->frame.width == width &&
         r->frame.height == height))
    {
        return true;
    }
    Framebuffer next;
    if (!framebuffer_create(&next, width, height))
    {
        return false;
    }
    framebuffer_destroy(&r->frame);
    r->frame = next;
    r->optics_tracking = false;
    return true;
}

static void uniform_vec (
    GLint location, Vec3 vector
)
{
    glUniform3f(location, vector.x, vector.y, vector.z);
}

static void object_transform (
    const Renderer *r, Mat4 model
)
{
    Vec3 a = V3(model.m[0], model.m[1], model.m[2]);
    Vec3 b = V3(model.m[4], model.m[5], model.m[6]);
    Vec3 c = V3(model.m[8], model.m[9], model.m[10]);
    Vec3 x = vcross(b, c), y = vcross(c, a),
         z = vcross(a, b);
    float determinant = vdot(a, x);
    float inverse =
        fabsf(determinant) > 1e-12f ? 1 / determinant : 1;
    const float normals[] = {x.x * inverse,
                             x.y * inverse,
                             x.z * inverse,
                             y.x * inverse,
                             y.y * inverse,
                             y.z * inverse,
                             z.x * inverse,
                             z.y * inverse,
                             z.z * inverse};
    glUniformMatrix4fv(r->model, 1, GL_FALSE, model.m);
    glUniformMatrix3fv(
        r->normal_model, 1, GL_FALSE, normals
    );
    glUniform1f(r->model_handedness,
                determinant < 0 ? -1.f : 1.f);
}

/* Transform the six clip planes into local mesh space,
 * then reject boxes outside any plane. */
static bool visible (
    Bounds bounds, Mat4 clip
)
{
    for (int axis = 0; axis < 3; axis++)
    {
        for (int sign = -1; sign <= 1; sign += 2)
        {
            Vec3 n =
                V3(clip.m[3] + sign * clip.m[axis],
                   clip.m[7] + sign * clip.m[4 + axis],
                   clip.m[11] + sign * clip.m[8 + axis]);
            Vec3 extreme =
                V3(n.x >= 0 ? bounds.max.x : bounds.min.x,
                   n.y >= 0 ? bounds.max.y : bounds.min.y,
                   n.z >= 0 ? bounds.max.z : bounds.min.z);
            if (vdot(n, extreme) + clip.m[15] +
                    sign * clip.m[12 + axis] <
                0)
            {
                return false;
            }
        }
    }
    return true;
}

static void bind (
    GLuint unit, GLenum type, GLuint id, GLuint sampler
)
{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(type, id);
    glBindSampler(unit, sampler);
}

/* Image formation observes successive presented poses. It
 * has no feedback into mouse-look, character motion or rig
 * stabilisation. */
static bool optical_motion (
    Renderer *r,
    CameraView view,
    float dt,
    bool active,
    Vec3 forward,
    Vec3 right,
    Vec3 up
)
{
    Vec3 turn = {0}, travel = {0};
    if (active && r->optics_tracking &&
        r->config.optics.motion_blur > 0 && dt > .0001f &&
        dt < .1f)
    {
        CameraView previous = r->previous_view;
        Vec3 direction =
            camera_forward(previous.yaw, previous.pitch);
        Vec3 delta = vsub(previous.eye, view.eye);
        if (vdot(direction, forward) > .94f &&
            vlength(delta) < .5f)
        {
            float shutter = fminf(1, (1.f / 120.f) / dt) *
                            r->config.optics.motion_blur;
            turn =
                vscale(V3(vdot(direction, right),
                          vdot(direction, up),
                          vdot(camera_up(previous), right)),
                       shutter);
            travel = vscale(V3(vdot(delta, right),
                               vdot(delta, up),
                               vdot(delta, forward)),
                            shutter);
        }
    }
    bool moving = vdot(turn, turn) > .0003f * .0003f ||
                  vdot(travel, travel) > .00065f * .00065f;
    if (!moving)
    {
        turn = travel = V3(0, 0, 0);
    }
    uniform_vec(r->post_turn, turn);
    uniform_vec(r->post_travel, travel);
    r->previous_view = view;
    r->optics_tracking = active;
    return moving;
}

static int instance_order (
    const void *a, const void *b
)
{
    const Instance *first = a, *second = b;
    if (first->mesh != second->mesh)
    {
        return (int)first->mesh - (int)second->mesh;
    }
    if (first->material != second->material)
    {
        return (int)first->material - (int)second->material;
    }
    return (int)first->blades - (int)second->blades;
}

static void draw_instances (
    Renderer *r, const Scene *scene, Mat4 vp, Vec3 eye
)
{
    size_t count = 0;
    for (size_t i = 0; i < scene->count; i++)
    {
        const Object *object = &scene->objects[i];
        MeshKind kind = scene_render_mesh(scene, object);
        if (battlefield_tile(kind) ||
            hidden_mesh(scene, kind))
        {
            continue;
        }
        Vec3 centre = mat_point(object->model, V3(0, 0, 0));
        float distance2 =
            vdot(vsub(centre, eye), vsub(centre, eye));
        bool grass = kind == MESH_GRASS;
        if ((grass &&
             (!r->config.scatter || distance2 > 33 * 33)) ||
            (!grass && object->mesh == MESH_WORN_STONE &&
             distance2 > 45 * 45) ||
            !visible(r->meshes[kind].bounds,
                     mat_mul(vp, object->model)))
        {
            r->profile.culled++;
            continue;
        }
        if (object->mesh == MESH_CUBE &&
            distance2 > 38 * 38)
        {
            kind = MESH_CUBE;
        }
        r->visible_objects[count++] =
            (Instance){object->model,
                       object->colour,
                       object->material,
                       kind,
                       grass ? (distance2 < 8 * 8     ? 24
                                : distance2 < 16 * 16 ? 12
                                                      : 5)
                             : 0};
    }
    if (count == 0)
    {
        return;
    }
    qsort(r->visible_objects,
          count,
          sizeof *r->visible_objects,
          instance_order);
    glBindBuffer(GL_ARRAY_BUFFER, r->instances);
    glBufferData(GL_ARRAY_BUFFER,
                 (GLsizeiptr)(count * sizeof(Instance)),
                 r->visible_objects,
                 GL_STREAM_DRAW);
    glUniform1i(r->instanced, 1);
    glUniform1i(r->vertex_indirect, 0);
    glUniform1i(r->earth_cut, 0);
    glUniform2f(r->scatter_fade, 0, 0);
    for (size_t start = 0; start < count;)
    {
        const Instance *instance =
            &r->visible_objects[start];
        const GpuMesh *mesh = &r->meshes[instance->mesh];
        size_t end = start + 1;
        while (end < count &&
               instance_order(instance,
                              &r->visible_objects[end]) ==
                   0)
        {
            end++;
        }
        glBindVertexArray(mesh->vao);
        size_t offset = start * sizeof(Instance);
        for (unsigned col = 0; col < 4; col++)
        {
            GLuint attribute = 7 + col;
            glEnableVertexAttribArray(attribute);
            glVertexAttribPointer(
                attribute,
                4,
                GL_FLOAT,
                GL_FALSE,
                sizeof(Instance),
                (const void *)(offset +
                               col * 4 * sizeof(float))
            );
            glVertexAttribDivisor(attribute, 1);
        }
        glEnableVertexAttribArray(11);
        glVertexAttribPointer(
            11,
            3,
            GL_FLOAT,
            GL_FALSE,
            sizeof(Instance),
            (const void *)(offset +
                           offsetof(Instance, colour))
        );
        glVertexAttribDivisor(11, 1);
        glUniform1i(r->material, instance->material);
        GLsizei indices =
            instance->blades ? mesh->count / GRASS_BLADES *
                                   (GLsizei)instance->blades
                             : mesh->count;
        glDrawElementsInstanced(GL_TRIANGLES,
                                indices,
                                GL_UNSIGNED_INT,
                                NULL,
                                (GLsizei)(end - start));
        r->profile.draws++;
        start = end;
    }
    glUniform1i(r->instanced, 0);
}

static void draw_character (
    Renderer *r, const CharacterPose *pose
)
{
    glUniformMatrix4fv(
        r->bones, CHARACTER_BONES, GL_FALSE, pose->bone[0].m
    );
    glUniform2f(r->scatter_fade, 0, 0);
    glUniform1i(r->vertex_indirect, 0);
    glUniform1i(r->earth_cut, 0);
    uniform_vec(r->colour, V3(1, 1, 1));
    object_transform(r, mat_identity());
    glUniform1i(r->skinned, 1);
    for (MeshKind kind = MESH_CHARACTER; kind < MESH_COUNT;
         kind++)
    {
        if (pose->first_person &&
            kind < MESH_PROP_POLYMER &&
            kind != MESH_SLEEVES && kind != MESH_GLOVES)
        {
            continue;
        }
        if (kind == MESH_PROP_POLYMER)
        {
            object_transform(r, pose->prop);
            glUniform1i(r->skinned, 0);
        }
        const GpuMesh *mesh = &r->meshes[kind];
        glUniform1i(r->material, character_material(kind));
        glBindVertexArray(mesh->vao);
        glDrawElements(
            GL_TRIANGLES, mesh->count, GL_UNSIGNED_INT, NULL
        );
        r->profile.draws++;
    }
}

bool renderer_draw (
    Renderer *r,
    const Scene *scene,
    CameraView view,
    float present_seconds,
    bool diagnostic,
    bool rig_view,
    const CharacterPose *character
)
{
    int width = r->frame.width, height = r->frame.height;
    float aspect = (float)width / (float)height;
    Vec3 forward = camera_forward(view.yaw, view.pitch);
    Vec3 up = camera_up(view);
    Vec3 right = vcross(forward, up);
    Mat4 projection =
        mat_perspective(view.fov,
                        aspect,
                        .055f,
                        scene->battlefield ? 245 : 160);
    Mat4 vp = mat_mul(projection,
                      mat_view(view.eye, forward, up));
    Uint64 started = SDL_GetTicksNS();
    RenderProfile *profile = &r->profile;
    profile_begin(profile, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, r->frame.target);
    glViewport(0, 0, width, height);
    glClear(GL_DEPTH_BUFFER_BIT);
    glUseProgram(r->program);
    glUniform1i(r->view_mode, r->config.view);
    bind(0, GL_TEXTURE_2D_ARRAY, r->materials, 0);
    bind(1, GL_TEXTURE_2D, r->shadow, r->shadow_sampler);
    bind(2, GL_TEXTURE_2D, r->maps.normal, 0);
    bind(9, GL_TEXTURE_3D, r->indirect.texture, 0);
    for (int i = 0; i < MAP_COUNT; i++)
    {
        if (r->maps.maps[i])
        {
            bind(3 + i, GL_TEXTURE_2D, r->maps.maps[i], 0);
        }
    }
    uniform_vec(r->eye, view.eye);
    uniform_vec(r->forward, forward);
    uniform_vec(r->up, up);
    uniform_vec(r->right, right);
    glUniform2f(r->sky_scale,
                aspect * tanf(view.fov * .5f),
                tanf(view.fov * .5f));
    glUniformMatrix4fv(
        r->view_projection, 1, GL_FALSE, vp.m
    );
    bool shade_contact =
        character != NULL && !character->first_person;
    glUniform1i(r->contact_active, shade_contact);
    if (shade_contact)
    {
        glUniform3fv(r->contact,
                     3,
                     &character->contact[0].x);
    }
    glUniform1i(r->diagnostic, diagnostic);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    /* Opaque hands and skin populate depth before the
       terrain and sky shade the rest of the frame. */
    if (character != NULL)
    {
        if (character->first_person)
        {
            Mat4 projection_viewmodel = projection;
            projection_viewmodel.m[0] *= .88f;
            projection_viewmodel.m[5] *= .88f;
            Mat4 vm =
                mat_mul(projection_viewmodel,
                        mat_view(view.eye, forward, up));
            glUniformMatrix4fv(
                r->view_projection, 1, GL_FALSE, vm.m
            );
        }
        draw_character(r, character);
        if (character->first_person)
        {
            glUniformMatrix4fv(
                r->view_projection, 1, GL_FALSE, vp.m
            );
        }
    }
    if (scene->battlefield && !rig_view)
    {
        draw_instances(r, scene, vp, view.eye);
    }
    GLuint vao = 0;
    int material = -1;
    float fade_distance = 0;
    bool vertex_probe = false, cut_earth = false;
    /* The large ground and sky surfaces fill depth left by
     * nearer props. */
    for (unsigned pass =
             scene->battlefield && !rig_view ? 1 : 0;
         pass < 2;
         pass++)
    {
        for (size_t i = 0; i < scene->count; i++)
        {
            const Object *object = &scene->objects[i];
            MeshKind kind =
                scene_render_mesh(scene, object);
            bool terrain = kind == MESH_TERRAIN ||
                           battlefield_tile(kind) ||
                           (kind >= MESH_BANK_DISPLAY &&
                            kind < MESH_SCATTER) ||
                           kind == MESH_PLANE;
            if (terrain != (pass == 1) ||
                hidden_mesh(scene, kind) ||
                ((scatter_mesh(kind) ||
                  (scene->battlefield &&
                   kind == MESH_GRASS)) &&
                 !r->config.scatter))
            {
                continue;
            }
            const GpuMesh *mesh = &r->meshes[kind];
            float fade = !scatter_mesh(kind) ? 0
                         : object->material == MAT_FOLIAGE
                             ? 22
                             : 17;
            GLsizei indices = mesh->count;
            if (fade > 0)
            {
                float dx =
                    fmaxf(mesh->bounds.min.x - view.eye.x,
                          view.eye.x - mesh->bounds.max.x);
                float dz =
                    fmaxf(mesh->bounds.min.z - view.eye.z,
                          view.eye.z - mesh->bounds.max.z);
                float distance =
                    hypotf(fmaxf(dx, 0), fmaxf(dz, 0));
                if (distance >= fade)
                {
                    profile->culled++;
                    continue;
                }
                if (object->material == MAT_FOLIAGE)
                {
                    float layers = (1 - distance / fade) *
                                   (SCATTER_BLADES - 1) /
                                   SCATTER_TAPER;
                    indices =
                        (mesh->count / SCATTER_BLADES) *
                        (int)fminf(SCATTER_BLADES,
                                   1.f + floorf(layers));
                }
            }
            if (!visible(mesh->bounds,
                         mat_mul(vp, object->model)))
            {
                profile->culled++;
                continue;
            }
            if (fade != fade_distance || vao == 0)
            {
                glUniform2f(r->scatter_fade,
                            fade * SCATTER_TAPER,
                            fade);
                fade_distance = fade;
            }
            bool probe = kind == MESH_TERRAIN ||
                         battlefield_tile(kind) ||
                         (kind >= MESH_BANK_DISPLAY &&
                          kind < MESH_SCATTER) ||
                         scatter_mesh(kind);
            if (probe != vertex_probe || vao == 0)
            {
                glUniform1i(r->vertex_indirect, probe);
                vertex_probe = probe;
            }
            float tile_z = .5f * (mesh->bounds.min.z +
                                  mesh->bounds.max.z);
            bool cut =
                (kind >= MESH_TRENCH_DISPLAY &&
                 kind < MESH_SCATTER) ||
                (battlefield_tile(kind) &&
                 fabsf(tile_z) > 62 && fabsf(tile_z) < 91);
            if (cut != cut_earth || vao == 0)
            {
                glUniform1i(r->earth_cut, cut);
                cut_earth = cut;
            }
            object_transform(r, object->model);
            uniform_vec(r->colour, object->colour);
            if (material != (int)object->material)
            {
                material = object->material;
                glUniform1i(r->material, material);
            }
            if (vao != mesh->vao)
            {
                vao = mesh->vao;
                glBindVertexArray(vao);
            }
            if (kind == MESH_GRASS)
            {
                Vec3 centre = V3(object->model.m[12],
                                 object->model.m[13],
                                 object->model.m[14]);
                float distance =
                    fmaxf(.1f,
                          vdot(vsub(centre, view.eye),
                               forward));
                float pixels =
                    .5f * height * projection.m[5] *
                    fabsf(object->model.m[5]) / distance;
                int blades = (int)clampf(
                    ceilf(.43f * pixels), 4, GRASS_BLADES
                );
                indices =
                    blades * (mesh->count / GRASS_BLADES);
            }
            glDrawElements(
                GL_TRIANGLES, indices, GL_UNSIGNED_INT, NULL
            );
            profile->draws++;
        }
    }
    /* Shade the sky only at pixels still at the far depth.
     */
    glDisable(GL_CULL_FACE);
    glDepthFunc(GL_LEQUAL);
    glUniform1i(r->material, -1);
    glBindVertexArray(r->sky);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDepthFunc(GL_LESS);
    glDisable(GL_DEPTH_TEST);
    profile_end(profile);
    Uint64 submitted = SDL_GetTicksNS();
    profile_begin(profile, 1);
    glBindFramebuffer(GL_FRAMEBUFFER, r->frame.output);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glUseProgram(r->post);
    glUniform1i(r->post_view, r->config.view);
    glUniform1i(r->post_ao, r->config.ao);
    bool optics = r->config.optics.enabled && !diagnostic &&
                  !rig_view && r->config.view == VIEW_FINAL;
    glUniform1i(r->post_camera, optics);
    bool blur = optical_motion(
        r, view, present_seconds, optics, forward, right, up
    );
    glUniform2f(r->post_scale,
                projection.m[0],
                projection.m[5]);
    bool resample =
        optics &&
        (r->config.optics.lens != 0 ||
         r->config.optics.aberration != 0 || blur);
    bind(0,
         GL_TEXTURE_2D,
         r->frame.colour,
         resample ? r->optical_sampler : 0);
    bind(1, GL_TEXTURE_2D, r->frame.depth, 0);
    bind(2, GL_TEXTURE_2D, r->shadow, r->raw_sampler);
    glBindVertexArray(r->sky);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0,
                      0,
                      width,
                      height,
                      0,
                      0,
                      width,
                      height,
                      GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    profile_end(profile);
    profile_frame(profile);
    profile->frames++;
    profile->cpu[0] += submitted - started;
    profile->cpu[1] += SDL_GetTicksNS() - submitted;
    if (r->config.wait_for_gpu)
    {
        glFinish();
    }
    GLenum error = glGetError();
    if (error != GL_NO_ERROR)
    {
        bf_log("error",
               "Rendering frame: OpenGL error %#x",
               error);
        return false;
    }
    return true;
}

bool renderer_capture (
    const Renderer *r, const char *path
)
{
    int width = r->frame.width, height = r->frame.height;
    SDL_Surface *image = SDL_CreateSurface(
        width, height, SDL_PIXELFORMAT_RGBA32
    );
    if (image == NULL)
    {
        bf_log("error",
               "Screenshot allocation: %s",
               SDL_GetError());
        return false;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, r->frame.output);
    glPixelStorei(GL_PACK_ROW_LENGTH, image->pitch / 4);
    glReadPixels(0,
                 0,
                 width,
                 height,
                 GL_RGBA,
                 GL_UNSIGNED_BYTE,
                 image->pixels);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    GLenum error = glGetError();
    bool saved =
        error == GL_NO_ERROR &&
        SDL_FlipSurface(image, SDL_FLIP_VERTICAL) &&
        SDL_SavePNG(image, path);
    if (!saved)
    {
        bf_log("error",
               "Capture %s: OpenGL error=%#x SDL=%s",
               path,
               error,
               SDL_GetError());
    }
    SDL_DestroySurface(image);
    return saved;
}

void renderer_size (
    const Renderer *r, int *width, int *height
)
{
    *width = r->frame.width;
    *height = r->frame.height;
}
