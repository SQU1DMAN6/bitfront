#define GL_GLEXT_PROTOTYPES
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include "../../include/log.h"
#include "../../include/renderer.h"
#include "material_texture.h"
#include "shaders.inc"

#include <limits.h>
#include <math.h>
#include <stdlib.h>

typedef struct
{
    GLuint vao, vertices, indices;
    GLsizei count;
} GpuMesh;

typedef struct
{
    GLuint target, colour, depth;
    int width, height;
} Framebuffer;

struct Renderer
{
    GLuint program, sky, materials, shadow;
    Mat4 light_projection;
    Vec3 light_direction;
    GpuMesh meshes[MESH_COUNT];
    Framebuffer frame;
    GLint model, view_projection, material, eye, colour,
        diagnostic;
    GLint forward, right, up, sky_scale;
};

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
    glGenVertexArrays(1, &gpu->vao);
    glGenBuffers(1, &gpu->vertices);
    glGenBuffers(1, &gpu->indices);
    glBindVertexArray(gpu->vao);
    glBindBuffer(GL_ARRAY_BUFFER, gpu->vertices);
    glBufferData(GL_ARRAY_BUFFER,
                 (GLsizeiptr)(mesh->vertex_count *
                              sizeof(Vertex)),
                 mesh->vertices,
                 GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu->indices);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 (GLsizeiptr)(mesh->index_count *
                              sizeof(uint32_t)),
                 mesh->indices,
                 GL_STATIC_DRAW);
    const size_t offsets[] = {offsetof(Vertex, position),
                              offsetof(Vertex, normal),
                              offsetof(Vertex, u),
                              offsetof(Vertex, tint)};
    const int sizes[] = {3, 3, 2, 3};
    for (GLuint i = 0; i < 4; i++)
    {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i,
                              sizes[i],
                              GL_FLOAT,
                              GL_FALSE,
                              sizeof(Vertex),
                              (const void *)offsets[i]);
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

static void framebuffer_destroy (
    Framebuffer *frame
)
{
    glDeleteRenderbuffers(1, &frame->depth);
    glDeleteTextures(1, &frame->colour);
    glDeleteFramebuffers(1, &frame->target);
    *frame = (Framebuffer){0};
}

static bool bake_shadows (
    Renderer *r, const Scene *scene
)
{
    enum
    {
        SHADOW_SIZE = 2048
    };
    const float radius = 48, near = 4, far = 158;
    Vec3 direction = r->light_direction;
    Mat4 light_view = mat_view(vscale(direction, 80),
                               vscale(direction, -1),
                               V3(0, 1, 0));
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
                 SHADOW_SIZE,
                 SHADOW_SIZE,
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
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_COMPARE_MODE,
                    GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D,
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
    if (status == GL_FRAMEBUFFER_COMPLETE)
    {
        glViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.45f, 2);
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
            const GpuMesh *mesh = &r->meshes[object->mesh];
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
           "Static sun shadows %dx%d depth=24",
           SHADOW_SIZE,
           SHADOW_SIZE);
    return true;
}

Renderer *renderer_create (
    const Scene *scene
)
{
    Renderer *r = calloc(1, sizeof(*r));
    if (r == NULL)
    {
        return NULL;
    }
    bf_log("renderer",
           "OpenGL %s | %s | %s | GLSL %s",
           glGetString(GL_VERSION),
           glGetString(GL_VENDOR),
           glGetString(GL_RENDERER),
           glGetString(GL_SHADING_LANGUAGE_VERSION));
    r->program = program_create(SOURCE(basic_vert),
                                SOURCE(basic_frag));
    if (!r->program)
    {
        renderer_destroy(r);
        return NULL;
    }
    r->model = glGetUniformLocation(r->program, "model");
    r->view_projection =
        glGetUniformLocation(r->program, "view_projection");
    r->material =
        glGetUniformLocation(r->program, "material");
    r->eye = glGetUniformLocation(r->program, "eye");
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
    for (size_t i = 0; i < MESH_COUNT; i++)
    {
        if (scene->meshes[i].index_count &&
            !upload(&r->meshes[i], &scene->meshes[i]))
        {
            renderer_destroy(r);
            return NULL;
        }
    }
    glDepthFunc(GL_LESS);
    r->light_direction = vnormal(V3(-.57f, .66f, -.48f));
    bool lit = false;
    for (size_t i = 0; i < scene->count; i++)
    {
        lit |= scene->objects[i].material != MAT_DIAGNOSTIC;
    }
    if (lit)
    {
        r->materials = material_texture_create();
        if (!r->materials || !bake_shadows(r, scene))
        {
            renderer_destroy(r);
            return NULL;
        }
    }
    glUseProgram(r->program);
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
    glDeleteTextures(1, &r->shadow);
    glDeleteTextures(1, &r->materials);
    for (size_t i = 0; i < MESH_COUNT; i++)
    {
        glDeleteBuffers(1, &r->meshes[i].indices);
        glDeleteBuffers(1, &r->meshes[i].vertices);
        glDeleteVertexArrays(1, &r->meshes[i].vao);
    }
    glDeleteVertexArrays(1, &r->sky);
    glDeleteProgram(r->program);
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
    Framebuffer next = {.width = width, .height = height};
    glGenFramebuffers(1, &next.target);
    glBindFramebuffer(GL_FRAMEBUFFER, next.target);
    glGenTextures(1, &next.colour);
    glBindTexture(GL_TEXTURE_2D, next.colour);
    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 GL_RGBA8,
                 width,
                 height,
                 0,
                 GL_RGBA,
                 GL_UNSIGNED_BYTE,
                 NULL);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_MIN_FILTER,
                    GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_MAG_FILTER,
                    GL_NEAREST);
    glFramebufferTexture2D(GL_FRAMEBUFFER,
                           GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D,
                           next.colour,
                           0);
    glGenRenderbuffers(1, &next.depth);
    glBindRenderbuffer(GL_RENDERBUFFER, next.depth);
    glRenderbufferStorage(
        GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height
    );
    glFramebufferRenderbuffer(GL_FRAMEBUFFER,
                              GL_DEPTH_ATTACHMENT,
                              GL_RENDERBUFFER,
                              next.depth);
    GLenum status =
        glCheckFramebufferStatus(GL_FRAMEBUFFER);
    GLenum error = glGetError();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE ||
        error != GL_NO_ERROR)
    {
        bf_log("error",
               "Framebuffer %dx%d incomplete, status=%#x "
               "error=%#x",
               width,
               height,
               status,
               error);
        framebuffer_destroy(&next);
        return false;
    }
    framebuffer_destroy(&r->frame);
    r->frame = next;
    bf_log("resource",
           "Framebuffer %dx%d colour=RGBA8 depth=24",
           width,
           height);
    return true;
}

static void uniform_vec (
    GLint location, Vec3 vector
)
{
    glUniform3f(location, vector.x, vector.y, vector.z);
}

bool renderer_draw (
    const Renderer *r,
    const Scene *scene,
    CameraView view,
    bool diagnostic
)
{
    int width = r->frame.width, height = r->frame.height;
    float aspect = (float)width / (float)height;
    Vec3 forward = camera_forward(view.yaw, view.pitch);
    Vec3 up = camera_up(view);
    Vec3 right = vcross(forward, up);
    Mat4 projection =
        mat_perspective(view.fov, aspect, .055f, 160);
    Mat4 vp = mat_mul(projection,
                      mat_view(view.eye, forward, up));
    glBindFramebuffer(GL_FRAMEBUFFER, r->frame.target);
    glViewport(0, 0, width, height);
    glClear(GL_DEPTH_BUFFER_BIT);
    glUseProgram(r->program);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, r->shadow);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, r->materials);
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
    glUniform1i(r->diagnostic, diagnostic);
    glUniform1i(r->material, -1);
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(r->sky);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    for (size_t i = 0; i < scene->count; i++)
    {
        const Object *object = &scene->objects[i];
        const GpuMesh *mesh = &r->meshes[object->mesh];
        glUniformMatrix4fv(
            r->model, 1, GL_FALSE, object->model.m
        );
        uniform_vec(r->colour, object->colour);
        glUniform1i(r->material, object->material);
        glBindVertexArray(mesh->vao);
        glDrawElements(
            GL_TRIANGLES, mesh->count, GL_UNSIGNED_INT, NULL
        );
    }
    glDisable(GL_CULL_FACE);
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
    glBindFramebuffer(GL_READ_FRAMEBUFFER, r->frame.target);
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
