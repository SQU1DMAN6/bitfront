#define GL_GLEXT_PROTOTYPES
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include "../../include/log.h"
#include "material.h"

#include <setjmp.h>
#include <stdio.h>

#include <jpeglib.h>
#include <stdlib.h>

typedef struct
{
    struct jpeg_error_mgr base;
    jmp_buf failure;
    struct jpeg_decompress_struct decoder;
    SDL_Surface *surface;
} JpegImage;

static void jpeg_failed (
    j_common_ptr decoder
)
{
    JpegImage *image = (JpegImage *)decoder->err;
    longjmp(image->failure, 1);
}

static SDL_Surface *load_jpeg (
    const char *path, int limit
)
{
    FILE *file = fopen(path, "rb");
    JpegImage *image = calloc(1, sizeof(*image));
    SDL_Surface *result = NULL;
    if (image != NULL && file != NULL)
    {
        struct jpeg_decompress_struct *decoder =
            &image->decoder;
        decoder->err = jpeg_std_error(&image->base);
        image->base.error_exit = jpeg_failed;
        if (setjmp(image->failure) == 0)
        {
            jpeg_create_decompress(decoder);
            jpeg_stdio_src(decoder, file);
            jpeg_read_header(decoder, TRUE);
            if (decoder->image_width <= (unsigned)limit &&
                decoder->image_height <= (unsigned)limit)
            {
                decoder->out_color_space = JCS_RGB;
                jpeg_start_decompress(decoder);
                image->surface = SDL_CreateSurface(
                    (int)decoder->output_width,
                    (int)decoder->output_height,
                    SDL_PIXELFORMAT_RGB24
                );
                if (image->surface != NULL)
                {
                    while (decoder->output_scanline <
                           decoder->output_height)
                    {
                        JSAMPROW row =
                            (uint8_t *)
                                image->surface->pixels +
                            decoder->output_scanline *
                                (size_t)
                                    image->surface->pitch;
                        jpeg_read_scanlines(decoder,
                                            &row,
                                            1);
                    }
                    jpeg_finish_decompress(decoder);
                    result = image->surface;
                    image->surface = NULL;
                }
            }
        }
        jpeg_destroy_decompress(decoder);
    }
    if (image != NULL)
    {
        SDL_DestroySurface(image->surface);
        free(image);
    }
    if (file != NULL)
    {
        fclose(file);
    }
    return result;
}

static GLuint upload_texture (
    GLint format,
    int width,
    int height,
    const void *pixels,
    int row_length
)
{
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, row_length);
    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 format,
                 width,
                 height,
                 0,
                 GL_RGBA,
                 GL_UNSIGNED_BYTE,
                 pixels);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_MIN_FILTER,
                    GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_MAG_FILTER,
                    GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_WRAP_S,
                    GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,
                    GL_TEXTURE_WRAP_T,
                    GL_REPEAT);
    glGenerateMipmap(GL_TEXTURE_2D);
    if (glGetError() != GL_NO_ERROR)
    {
        glDeleteTextures(1, &id);
        return 0;
    }
    return id;
}

static GLuint cached_texture (
    MaterialTextures *textures, const char *path, bool srgb
)
{
    for (size_t i = 0; i < textures->count; i++)
    {
        const CachedTexture *entry = &textures->cache[i];
        if (entry->srgb == srgb &&
            SDL_strcmp(entry->path, path) == 0)
        {
            bf_log("texture", "Cache hit %s", path);
            return entry->texture;
        }
    }
    GLint limit;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    limit = limit < 4096 ? limit : 4096;
    const char *extension = SDL_strrchr(path, '.');
    SDL_Surface *source = NULL;
    if (extension != NULL &&
        SDL_strcasecmp(extension, ".png") == 0)
    {
        source = SDL_LoadPNG(path);
    }
    else if (extension != NULL &&
             (SDL_strcasecmp(extension, ".jpg") == 0 ||
              SDL_strcasecmp(extension, ".jpeg") == 0))
    {
        source = load_jpeg(path, limit);
    }
    SDL_Surface *image = NULL;
    if (source != NULL && source->w <= limit &&
        source->h <= limit)
    {
        image = SDL_ConvertSurface(source,
                                   SDL_PIXELFORMAT_RGBA32);
    }
    SDL_DestroySurface(source);
    GLuint id = 0;
    if (image != NULL &&
        SDL_FlipSurface(image, SDL_FLIP_VERTICAL))
    {
        id = upload_texture(srgb ? GL_SRGB8_ALPHA8
                                 : GL_RGBA8,
                            image->w,
                            image->h,
                            image->pixels,
                            image->pitch / 4);
        if (id)
        {
            textures->bytes +=
                (size_t)image->w * image->h * 4 * 4 / 3;
            bf_log("texture",
                   "Loaded %s %dx%d encoding=%s mipmaps=on",
                   path,
                   image->w,
                   image->h,
                   srgb ? "sRGB" : "linear");
        }
    }
    SDL_DestroySurface(image);
    if (!id)
    {
        bf_log("warning",
               "Texture %s unavailable or invalid, using "
               "material default",
               path);
    }
    textures->cache[textures->count++] =
        (CachedTexture){id, path, srgb};
    return id;
}

enum
{
    NORMAL_SIDE = 128
};

static float grain (
    int x, int y, unsigned seed
)
{
    unsigned u = (unsigned)x & (NORMAL_SIDE - 1);
    unsigned v = (unsigned)y & (NORMAL_SIDE - 1);
    unsigned hash = u * 31337u + v * 6971u + seed * 1013u;
    hash ^= hash >> 16;
    hash *= 0x7feb352du;
    hash ^= hash >> 15;
    return (hash & 65535u) / 65535.f;
}

static float concrete_height (
    int x, int y
)
{
    return .48f * grain(x, y, 3) +
           .13f * (grain(x - 1, y, 3) + grain(x + 1, y, 3) +
                   grain(x, y - 1, 3) + grain(x, y + 1, 3));
}

static GLuint concrete_normal (
    void
)
{
    uint8_t pixels[NORMAL_SIDE][NORMAL_SIDE][4];
    for (int y = 0; y < NORMAL_SIDE; y++)
    {
        for (int x = 0; x < NORMAL_SIDE; x++)
        {
            float dx = concrete_height(x + 1, y) -
                       concrete_height(x - 1, y);
            float dy = concrete_height(x, y + 1) -
                       concrete_height(x, y - 1);
            Vec3 normal =
                vnormal(V3(-.58f * dx, -.58f * dy, 1));
            pixels[y][x][0] =
                (uint8_t)(127.5f * (1 + normal.x));
            pixels[y][x][1] =
                (uint8_t)(127.5f * (1 + normal.y));
            pixels[y][x][2] =
                (uint8_t)(127.5f * (1 + normal.z));
            pixels[y][x][3] = 255;
        }
    }
    return upload_texture(
        GL_RGBA8, NORMAL_SIDE, NORMAL_SIDE, pixels, 0
    );
}

const Surface *material_presets (
    void
)
{
    static const Surface presets[MAT_COUNT] = {
        [MAT_DIAGNOSTIC] = {.63f, 0, 1, 0},
        [MAT_EARTH] = {.87f, 0, .94f, .013f},
        [MAT_TIMBER] = {.79f, 0, .94f, .008f},
        [MAT_CANVAS] = {.94f, 0, .94f, .003f},
        [MAT_FOLIAGE] = {.89f, 0, .95f, .004f},
        [MAT_STONE] = {.91f, 0, .96f, .005f},
        [MAT_MUD] = {.52f, 0, .93f, .016f},
        [MAT_METAL] = {.44f, .95f, .96f, .002f},
        [MAT_UNIFORM] = {.92f, 0, .93f, .0021f},
        [MAT_WEBBING] = {.88f, 0, .91f, .0017f},
        [MAT_POLYMER] = {.73f, 0, .96f, .0011f},
        [MAT_SKIN] = {.68f, 0, .98f, .0006f},
        [MAT_COATED_METAL] = {.49f, .44f, .96f, .0008f},
    };
    return presets;
}

bool material_maps_create (
    MaterialTextures *textures, const RenderConfig *config
)
{
    textures->normal = concrete_normal();
    if (!textures->normal)
    {
        return false;
    }
    textures->bytes =
        NORMAL_SIDE * NORMAL_SIDE * 4u * 4 / 3;
    for (int i = 0; i < MAP_COUNT; i++)
    {
        if (config->maps[i] != NULL)
        {
            textures->maps[i] = cached_texture(
                textures, config->maps[i], i == MAP_ALBEDO
            );
        }
    }
    return true;
}

void material_maps_destroy (
    MaterialTextures *textures
)
{
    glDeleteTextures(1, &textures->normal);
    for (size_t i = 0; i < textures->count; i++)
    {
        glDeleteTextures(1, &textures->cache[i].texture);
    }
}
