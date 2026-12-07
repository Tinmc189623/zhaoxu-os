/*
 * Zhaoxu OS - OpenGL 1.1 immediate-mode software renderer.
 *
 * The implementation keeps the OpenGL conventions that matter for classic
 * demos: column-major matrices, a bottom-left window origin, perspective
 * divide, Gouraud colours, a depth buffer and CCW front faces.  It is a
 * subset, not a full GL implementation.
 */
#include "GL/gl.h"

#include <stdlib.h>
#include <string.h>

#define GL_MAX_STACK 32
#define GL_MAX_BATCH 4096

struct gl_vertex {
    float clip[4];
    float color[4];
    float texcoord[2];
    float invw;
};

#define GL_MAX_TEXTURES 32
#define GL_MAX_TEXTURE_DIM 512
#define GL_MAX_LIGHT_COUNT 8

struct gl_texture {
    int used;
    int width;
    int height;
    unsigned int *pixels;
    GLenum min_filter;
    GLenum mag_filter;
    GLenum wrap_s;
    GLenum wrap_t;
};

struct gl_light {
    int enabled;
    float position[4];
    float ambient[4];
    float diffuse[4];
    float specular[4];
};

static unsigned int *g_pixels;
static unsigned short *g_depth;
static int g_width;
static int g_height;
static GLenum g_error;

static GLfloat g_clear[4];
static GLfloat g_color[4] = {1, 1, 1, 1};
static int g_depth_test;
static int g_cull;
static GLenum g_depth_func = GL_LESS;
static GLenum g_front_face = GL_CCW;
static GLenum g_shade = GL_SMOOTH;
static GLenum g_cull_face = GL_BACK;
static GLint g_vp_x;
static GLint g_vp_y;
static GLsizei g_vp_w;
static GLsizei g_vp_h;

static GLfloat g_modelview[GL_MAX_STACK][16];
static GLfloat g_projection[GL_MAX_STACK][16];
static int g_mv_top;
static int g_proj_top;
static GLenum g_matrix_mode = GL_MODELVIEW;

static struct gl_texture g_textures[GL_MAX_TEXTURES];
static GLuint g_next_texture = 1;
static GLuint g_bound_texture;
static int g_texture_2d;
static GLenum g_texenv = GL_MODULATE;
static GLfloat g_texcoord[2];
static GLfloat g_normal[3] = {0, 0, 1};

static struct gl_light g_lights[GL_MAX_LIGHT_COUNT];
static GLfloat g_light_model_ambient[4] = {0.2f, 0.2f, 0.2f, 1.0f};
static GLfloat g_material_ambient[4] = {0.2f, 0.2f, 0.2f, 1.0f};
static GLfloat g_material_diffuse[4] = {0.8f, 0.8f, 0.8f, 1.0f};
static GLfloat g_material_specular[4] = {0, 0, 0, 1};
static GLfloat g_material_emission[4] = {0, 0, 0, 1};
static GLfloat g_material_shininess;
static int g_lighting;

static int g_blend;
static GLenum g_blend_src = GL_ONE;
static GLenum g_blend_dst = GL_ZERO;
static int g_alpha_test;
static GLenum g_alpha_func = GL_ALWAYS;
static GLfloat g_alpha_reference;
static int g_scissor_test;
static GLint g_scissor_x;
static GLint g_scissor_y;
static GLsizei g_scissor_w;
static GLsizei g_scissor_h;

/* Raster state that the classic fixed-function pipeline exposes. */
static int g_depth_mask = 1;
static int g_color_mask[4] = {1, 1, 1, 1};
static GLfloat g_clear_depth = 1.0f;
static GLfloat g_depth_near;
static GLfloat g_depth_far = 1.0f;
static GLenum g_polygon_mode = GL_FILL;
static GLfloat g_polygon_factor;
static GLfloat g_polygon_units;
static GLfloat g_line_width = 1.0f;
static GLfloat g_point_size = 1.0f;
static GLint g_unpack_alignment = 4;
static GLint g_pack_alignment = 4;

/* Fog: per-vertex distance blend before rasterization. */
static int g_fog;
static GLenum g_fog_mode = GL_LINEAR;
static GLfloat g_fog_color[4] = {0, 0, 0, 1};
static GLfloat g_fog_start;
static GLfloat g_fog_end = 1;
static GLfloat g_fog_density = 1;

/* Client-side vertex arrays (GL_FLOAT storage). */
#define GL_MAX_CLIENT_ARRAYS 4
static int g_client_vertex_array;
static int g_client_color_array;
static int g_client_normal_array;
static int g_client_texcoord_array;
static const void *g_vertex_pointer;
static const void *g_color_pointer;
static const void *g_normal_pointer;
static const void *g_texcoord_pointer;
static GLint g_vertex_stride;
static GLint g_color_stride;
static GLint g_normal_stride;
static GLint g_texcoord_stride;
static GLint g_vertex_size = 3;
static GLint g_color_size = 4;
static GLint g_texcoord_size = 2;

/* Display lists: a compact bytecode of the immediate-mode calls. */
#define GL_MAX_LISTS 64

static struct {
    int used;
    unsigned char *data;
    unsigned long length;
    unsigned long capacity;
} g_lists[GL_MAX_LISTS];
static int g_list_compile;          /* 0 none, 1 compile, 2 compile+execute */
static int g_list_target;
static int g_list_replaying;

enum {
    LIST_BEGIN = 1,
    LIST_END,
    LIST_VERTEX,
    LIST_COLOR,
    LIST_NORMAL,
    LIST_TEXCOORD,
    LIST_MATRIX_MODE,
    LIST_LOAD_IDENTITY,
    LIST_PUSH,
    LIST_POP,
    LIST_TRANSLATE,
    LIST_ROTATE,
    LIST_SCALE,
    LIST_ENABLE,
    LIST_DISABLE,
    LIST_BIND_TEXTURE,
    LIST_CALL
};

static int list_append(unsigned op, const void *payload, unsigned long bytes)
{
    if (!g_list_compile || g_list_replaying)
        return 0;
    if (g_list_target < 0 || g_list_target >= GL_MAX_LISTS)
        return 0;
    typeof(g_lists[0]) *list = &g_lists[g_list_target];
    unsigned long needed = list->length + 8 + bytes;
    if (needed > list->capacity) {
        unsigned long capacity = list->capacity ? list->capacity * 2 : 256;
        while (capacity < needed)
            capacity *= 2;
        unsigned char *grown = malloc(capacity);
        if (!grown)
            return 0;
        if (list->length)
            memcpy(grown, list->data, list->length);
        if (list->data)
            free(list->data);
        list->data = grown;
        list->capacity = capacity;
    }
    memcpy(list->data + list->length, &op, 4);
    memcpy(list->data + list->length + 4, &bytes, 4);
    if (bytes)
        memcpy(list->data + list->length + 8, payload, bytes);
    list->length = needed;
    return g_list_compile == 1;
}

static int list_put_floats(unsigned op, const float *values, int count)
{
    return list_append(op, values, (unsigned long)count * sizeof(float));
}

static int list_put_u32(unsigned op, unsigned int value)
{
    return list_append(op, &value, sizeof(value));
}

static GLenum g_begin_mode;
static int g_begin_active;
static struct gl_vertex g_batch[GL_MAX_BATCH];
static int g_batch_count;

/* Square root by Newton iteration; user code is freestanding and has no libm. */
static float gl_sqrt(float value)
{
    if (value <= 0)
        return 0;
    float result = value > 1 ? value : 1;
    for (int i = 0; i < 16; i++)
        result = (result + value / result) * 0.5f;
    return result;
}

/* Small-angle Taylor sine, enough for glRotatef angles. */
static float gl_sin(float x)
{
    const float pi = 3.14159265358979323846f;
    while (x > pi)
        x -= 2 * pi;
    while (x < -pi)
        x += 2 * pi;
    float x2 = x * x;
    return x * (1 - x2 / 6 + x2 * x2 / 120 - x2 * x2 * x2 / 5040 +
                x2 * x2 * x2 * x2 / 362880);
}

static float gl_cos(float x)
{
    return gl_sin(x + 1.57079632679489661923f);
}

/* Floor for texture wrapping without libm. */
static float gl_floor(float x)
{
    int truncated = (int)x;
    if ((float)truncated > x)
        truncated--;
    return (float)truncated;
}

/* Integer-power helper for the specular exponent. */
static float gl_pow(float base, float exponent)
{
    int count = (int)exponent;
    float result = 1;
    while (count-- > 0)
        result *= base;
    return result;
}

/* e^x by Taylor series around zero; fog densities stay small. */
static float gl_exp(float x)
{
    if (x > 20)
        return 1e9f;
    if (x < -20)
        return 0;
    float term = 1;
    float sum = 1;
    for (int i = 1; i < 20; i++) {
        term *= x / (float)i;
        sum += term;
    }
    return sum;
}

/* Normalise a three-component vector in place. */
static void normalize3(float v[3])
{
    float length = gl_sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (length == 0)
        return;
    v[0] /= length;
    v[1] /= length;
    v[2] /= length;
}

/* Find a texture object by name, or NULL for 0/missing names. */
static struct gl_texture *texture_lookup(GLuint name)
{
    if (name == 0 || name > GL_MAX_TEXTURES)
        return 0;
    struct gl_texture *texture = &g_textures[name - 1];
    return texture->used ? texture : 0;
}

/* Wrap a texture coordinate and map it to an integer texel index. */
static int wrap_index(float coordinate, int size, GLenum wrap)
{
    if (wrap == GL_REPEAT) {
        coordinate -= gl_floor(coordinate);
    } else {
        if (coordinate < 0)
            coordinate = 0;
        if (coordinate > 0.999999f)
            coordinate = 0.999999f;
    }
    int index = (int)(coordinate * (float)size);
    if (index < 0)
        index = 0;
    if (index >= size)
        index = size - 1;
    return index;
}

/* Fetch one texel as floating RGBA. */
static void texture_texel(const struct gl_texture *texture, int x, int y,
                          float out[4])
{
    unsigned int color = texture->pixels[y * texture->width + x];
    out[0] = (float)((color >> 16) & 0xFF) / 255.0f;
    out[1] = (float)((color >> 8) & 0xFF) / 255.0f;
    out[2] = (float)(color & 0xFF) / 255.0f;
    out[3] = (float)((color >> 24) & 0xFF) / 255.0f;
}

/* Sample the bound 2D texture with nearest or bilinear filtering. */
static void sample_texture(float s, float t, float out[4])
{
    out[0] = out[1] = out[2] = out[3] = 1;
    struct gl_texture *texture = texture_lookup(g_bound_texture);
    if (!g_texture_2d || !texture || !texture->pixels)
        return;

    if (texture->mag_filter != GL_LINEAR) {
        int x = wrap_index(s, texture->width, texture->wrap_s);
        int y = wrap_index(t, texture->height, texture->wrap_t);
        texture_texel(texture, x, y, out);
        return;
    }

    float u = s * (float)texture->width - 0.5f;
    float v = t * (float)texture->height - 0.5f;
    int x0 = (int)gl_floor(u);
    int y0 = (int)gl_floor(v);
    float fx = u - (float)x0;
    float fy = v - (float)y0;
    int x1 = x0 + 1;
    int y1 = y0 + 1;
    if (texture->wrap_s == GL_REPEAT) {
        x0 = ((x0 % texture->width) + texture->width) % texture->width;
        x1 = ((x1 % texture->width) + texture->width) % texture->width;
    } else {
        if (x0 < 0) x0 = 0;
        if (x1 >= texture->width) x1 = texture->width - 1;
    }
    if (texture->wrap_t == GL_REPEAT) {
        y0 = ((y0 % texture->height) + texture->height) % texture->height;
        y1 = ((y1 % texture->height) + texture->height) % texture->height;
    } else {
        if (y0 < 0) y0 = 0;
        if (y1 >= texture->height) y1 = texture->height - 1;
    }
    float c00[4], c10[4], c01[4], c11[4];
    texture_texel(texture, x0, y0, c00);
    texture_texel(texture, x1, y0, c10);
    texture_texel(texture, x0, y1, c01);
    texture_texel(texture, x1, y1, c11);
    for (int i = 0; i < 4; i++) {
        float top = c00[i] + (c10[i] - c00[i]) * fx;
        float bottom = c01[i] + (c11[i] - c01[i]) * fx;
        out[i] = top + (bottom - top) * fy;
    }
}

/* Evaluate the fixed-function lighting equation for one vertex. */
static void shade_vertex(const GLfloat eye[4], const GLfloat normal_object[3],
                         float out[4])
{
    GLfloat *mv = g_modelview[g_mv_top];
    float normal[3];
    normal[0] = mv[0] * normal_object[0] + mv[4] * normal_object[1] +
                mv[8] * normal_object[2];
    normal[1] = mv[1] * normal_object[0] + mv[5] * normal_object[1] +
                mv[9] * normal_object[2];
    normal[2] = mv[2] * normal_object[0] + mv[6] * normal_object[1] +
                mv[10] * normal_object[2];
    normalize3(normal);

    float view[3] = {-eye[0], -eye[1], -eye[2]};
    normalize3(view);

    float result[4];
    for (int i = 0; i < 4; i++)
        result[i] = g_material_emission[i] +
                    g_material_ambient[i] * g_light_model_ambient[i];

    for (int i = 0; i < GL_MAX_LIGHT_COUNT; i++) {
        if (!g_lights[i].enabled)
            continue;
        float direction[3];
        if (g_lights[i].position[3] != 0) {
            direction[0] = g_lights[i].position[0] - eye[0];
            direction[1] = g_lights[i].position[1] - eye[1];
            direction[2] = g_lights[i].position[2] - eye[2];
        } else {
            direction[0] = g_lights[i].position[0];
            direction[1] = g_lights[i].position[1];
            direction[2] = g_lights[i].position[2];
        }
        normalize3(direction);
        float diffuse = normal[0] * direction[0] + normal[1] * direction[1] +
                        normal[2] * direction[2];
        if (diffuse < 0)
            diffuse = 0;

        float half[3] = {direction[0] + view[0], direction[1] + view[1],
                         direction[2] + view[2]};
        normalize3(half);
        float specular = normal[0] * half[0] + normal[1] * half[1] +
                         normal[2] * half[2];
        if (specular < 0)
            specular = 0;
        if (diffuse <= 0)
            specular = 0;
        else
            specular = gl_pow(specular, g_material_shininess);

        for (int c = 0; c < 4; c++) {
            result[c] += g_material_ambient[c] * g_lights[i].ambient[c] +
                         g_material_diffuse[c] * g_lights[i].diffuse[c] *
                             diffuse +
                         g_material_specular[c] * g_lights[i].specular[c] *
                             specular;
        }
    }

    for (int i = 0; i < 4; i++) {
        if (result[i] < 0)
            result[i] = 0;
        if (result[i] > 1)
            result[i] = 1;
        out[i] = result[i];
    }
}

/* Record the first error until glGetError clears it. */
static void set_error(GLenum error)
{
    if (!g_error)
        g_error = error;
}

/* Fill a column-major 4x4 matrix with the identity. */
static void identity(GLfloat *m)
{
    memset(m, 0, 16 * sizeof(GLfloat));
    m[0] = m[5] = m[10] = m[15] = 1;
}

/* Select the top of the stack for the active matrix mode. */
static GLfloat *current_matrix(void)
{
    if (g_matrix_mode == GL_PROJECTION)
        return g_projection[g_proj_top];
    return g_modelview[g_mv_top];
}

/* out = a * b for column-major matrices; out may alias a. */
static void multiply(GLfloat *out, const GLfloat *a, const GLfloat *b)
{
    GLfloat result[16];
    for (int column = 0; column < 4; column++) {
        for (int row = 0; row < 4; row++) {
            float sum = 0;
            for (int k = 0; k < 4; k++)
                sum += a[k * 4 + row] * b[column * 4 + k];
            result[column * 4 + row] = sum;
        }
    }
    memcpy(out, result, sizeof(result));
}

/* Convert clamped floating RGBA to the framebuffer's 0xAARRGGBB word. */
static unsigned int pack_color(const float color[4])
{
    int r = (int)(color[0] * 255.0f + 0.5f);
    int g = (int)(color[1] * 255.0f + 0.5f);
    int b = (int)(color[2] * 255.0f + 0.5f);
    if (r < 0)
        r = 0;
    if (r > 255)
        r = 255;
    if (g < 0)
        g = 0;
    if (g > 255)
        g = 255;
    if (b < 0)
        b = 0;
    if (b > 255)
        b = 255;
    return 0xFF000000u | ((unsigned)r << 16) | ((unsigned)g << 8) |
           (unsigned)b;
}

/* Bind a framebuffer and allocate its 16-bit depth buffer; reset all state. */
void zosgl_attach(unsigned int *pixels, int width, int height)
{
    if (!pixels || width <= 0 || height <= 0) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    free(g_depth);
    g_depth = malloc((unsigned long)width * (unsigned long)height *
                     sizeof(unsigned short));
    if (!g_depth) {
        g_pixels = 0;
        g_width = g_height = 0;
        set_error(GL_INVALID_OPERATION);
        return;
    }
    g_pixels = pixels;
    g_width = width;
    g_height = height;
    g_vp_x = 0;
    g_vp_y = 0;
    g_vp_w = width;
    g_vp_h = height;
    g_clear[0] = g_clear[1] = g_clear[2] = 0;
    g_clear[3] = 1;
    g_color[0] = g_color[1] = g_color[2] = g_color[3] = 1;
    g_depth_test = 0;
    g_cull = 0;
    g_depth_func = GL_LESS;
    g_front_face = GL_CCW;
    g_shade = GL_SMOOTH;
    g_cull_face = GL_BACK;
    g_mv_top = g_proj_top = 0;
    g_matrix_mode = GL_MODELVIEW;
    g_begin_active = 0;
    g_batch_count = 0;
    identity(g_modelview[0]);
    identity(g_projection[0]);

    g_texture_2d = 0;
    g_bound_texture = 0;
    g_texenv = GL_MODULATE;
    g_texcoord[0] = g_texcoord[1] = 0;
    g_normal[0] = g_normal[1] = 0;
    g_normal[2] = 1;
    g_lighting = 0;
    memset(g_lights, 0, sizeof(g_lights));
    g_lights[0].diffuse[0] = g_lights[0].diffuse[1] = 1;
    g_lights[0].diffuse[2] = 1;
    g_lights[0].diffuse[3] = 1;
    g_lights[0].specular[0] = g_lights[0].specular[1] = 1;
    g_lights[0].specular[2] = 1;
    g_lights[0].specular[3] = 1;
    g_lights[0].position[2] = 1;
    g_light_model_ambient[0] = 0.2f;
    g_light_model_ambient[1] = 0.2f;
    g_light_model_ambient[2] = 0.2f;
    g_light_model_ambient[3] = 1.0f;
    g_material_ambient[0] = g_material_ambient[1] = 0.2f;
    g_material_ambient[2] = 0.2f;
    g_material_ambient[3] = 1.0f;
    g_material_diffuse[0] = g_material_diffuse[1] = 0.8f;
    g_material_diffuse[2] = 0.8f;
    g_material_diffuse[3] = 1.0f;
    g_material_specular[0] = g_material_specular[1] = 0;
    g_material_specular[2] = 0;
    g_material_specular[3] = 1.0f;
    g_material_emission[0] = g_material_emission[1] = 0;
    g_material_emission[2] = 0;
    g_material_emission[3] = 1.0f;
    g_material_shininess = 0;
    g_blend = 0;
    g_blend_src = GL_ONE;
    g_blend_dst = GL_ZERO;
    g_alpha_test = 0;
    g_alpha_func = GL_ALWAYS;
    g_alpha_reference = 0;
    g_scissor_test = 0;
    g_scissor_x = 0;
    g_scissor_y = 0;
    g_scissor_w = width;
    g_scissor_h = height;
}

/* Release the depth buffer and stop drawing. */
/* Release the depth buffer and every uploaded texture. */
void zosgl_detach(void)
{
    free(g_depth);
    g_depth = 0;
    for (int i = 0; i < GL_MAX_TEXTURES; i++) {
        free(g_textures[i].pixels);
        memset(&g_textures[i], 0, sizeof(g_textures[i]));
    }
    g_pixels = 0;
    g_width = g_height = 0;
}

/* Set the colour used by glClear(GL_COLOR_BUFFER_BIT). */
void glClearColor(GLclampf red, GLclampf green, GLclampf blue,
                  GLclampf alpha)
{
    g_clear[0] = red;
    g_clear[1] = green;
    g_clear[2] = blue;
    g_clear[3] = alpha;
}

/* Clear the requested colour and/or depth buffers. */
void glClear(GLbitfield mask)
{
    if (!g_pixels)
        return;
    int min_x = 0, min_y = 0, max_x = g_width, max_y = g_height;
    if (g_scissor_test) {
        min_x = g_scissor_x;
        min_y = g_scissor_y;
        max_x = g_scissor_x + g_scissor_w;
        max_y = g_scissor_y + g_scissor_h;
        if (min_x < 0) min_x = 0;
        if (min_y < 0) min_y = 0;
        if (max_x > g_width) max_x = g_width;
        if (max_y > g_height) max_y = g_height;
    }
    unsigned int color = pack_color(g_clear);
    unsigned short clear_depth = (unsigned short)(g_clear_depth * 65535.0f);
    for (int y = min_y; y < max_y; y++) {
        for (int x = min_x; x < max_x; x++) {
            if (mask & GL_COLOR_BUFFER_BIT)
                g_pixels[y * g_width + x] = color;
            if ((mask & GL_DEPTH_BUFFER_BIT) && g_depth)
                g_depth[y * g_width + x] = clear_depth;
        }
    }
}

/* Map normalised device coordinates onto a pixel rectangle. */
void glViewport(GLint x, GLint y, GLsizei width, GLsizei height)
{
    if (width < 0 || height < 0) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    g_vp_x = x;
    g_vp_y = y;
    g_vp_w = width;
    g_vp_h = height;
}

/* Enable one fixed-function capability, including lights 0..7. */
void glEnable(GLenum capability)
{
    if (list_put_u32(LIST_ENABLE, (unsigned int)capability))
        return;
    if (capability == GL_DEPTH_TEST)
        g_depth_test = 1;
    else if (capability == GL_CULL_FACE)
        g_cull = 1;
    else if (capability == GL_TEXTURE_2D)
        g_texture_2d = 1;
    else if (capability == GL_LIGHTING)
        g_lighting = 1;
    else if (capability == GL_BLEND)
        g_blend = 1;
    else if (capability == GL_ALPHA_TEST)
        g_alpha_test = 1;
    else if (capability == GL_SCISSOR_TEST)
        g_scissor_test = 1;
    else if (capability == GL_FOG)
        g_fog = 1;
    else if (capability >= GL_LIGHT0 && capability <= GL_LIGHT7)
        g_lights[capability - GL_LIGHT0].enabled = 1;
    else if (capability == GL_POLYGON_OFFSET_FILL ||
             capability == GL_POLYGON_OFFSET_LINE ||
             capability == GL_POLYGON_OFFSET_POINT ||
             capability == GL_NORMALIZE)
        ; /* tracked implicitly; the raster path always normalises */
    else
        set_error(GL_INVALID_ENUM);
}

/* Disable one fixed-function capability. */
void glDisable(GLenum capability)
{
    if (list_put_u32(LIST_DISABLE, (unsigned int)capability))
        return;
    if (capability == GL_DEPTH_TEST)
        g_depth_test = 0;
    else if (capability == GL_CULL_FACE)
        g_cull = 0;
    else if (capability == GL_TEXTURE_2D)
        g_texture_2d = 0;
    else if (capability == GL_LIGHTING)
        g_lighting = 0;
    else if (capability == GL_BLEND)
        g_blend = 0;
    else if (capability == GL_ALPHA_TEST)
        g_alpha_test = 0;
    else if (capability == GL_SCISSOR_TEST)
        g_scissor_test = 0;
    else if (capability == GL_FOG)
        g_fog = 0;
    else if (capability >= GL_LIGHT0 && capability <= GL_LIGHT7)
        g_lights[capability - GL_LIGHT0].enabled = 0;
    else if (capability == GL_POLYGON_OFFSET_FILL ||
             capability == GL_POLYGON_OFFSET_LINE ||
             capability == GL_POLYGON_OFFSET_POINT ||
             capability == GL_NORMALIZE)
        ;
    else
        set_error(GL_INVALID_ENUM);
}

/* Select the depth comparison function (NEVER/LESS/LEQUAL/ALWAYS). */
void glDepthFunc(GLenum function) { g_depth_func = function; }
/* Select which face (BACK/FRONT/FRONT_AND_BACK) culling removes. */
void glCullFace(GLenum mode) { g_cull_face = mode; }
/* Select the winding that counts as a front face (CCW/CW). */
void glFrontFace(GLenum mode) { g_front_face = mode; }
/* Select smooth (Gouraud) or flat colour interpolation. */
void glShadeModel(GLenum mode) { g_shade = mode; }

/* Select the modelview or projection stack for the matrix calls below. */
void glMatrixMode(GLenum mode)
{
    if (list_put_u32(LIST_MATRIX_MODE, (unsigned int)mode))
        return;
    if (mode != GL_MODELVIEW && mode != GL_PROJECTION && mode != GL_TEXTURE) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    g_matrix_mode = mode;
}

/* Replace the active matrix with the identity. */
void glLoadIdentity(void)
{
    if (list_append(LIST_LOAD_IDENTITY, 0, 0))
        return;
    identity(current_matrix());
}

/* Duplicate the active matrix onto the next stack slot. */
void glPushMatrix(void)
{
    if (list_append(LIST_PUSH, 0, 0))
        return;
    if (g_matrix_mode == GL_PROJECTION) {
        if (g_proj_top + 1 >= GL_MAX_STACK) {
            set_error(GL_INVALID_OPERATION);
            return;
        }
        memcpy(g_projection[g_proj_top + 1], g_projection[g_proj_top],
               sizeof(GLfloat) * 16);
        g_proj_top++;
    } else {
        if (g_mv_top + 1 >= GL_MAX_STACK) {
            set_error(GL_INVALID_OPERATION);
            return;
        }
        memcpy(g_modelview[g_mv_top + 1], g_modelview[g_mv_top],
               sizeof(GLfloat) * 16);
        g_mv_top++;
    }
}

/* Restore the matrix saved by the matching glPushMatrix. */
void glPopMatrix(void)
{
    if (list_append(LIST_POP, 0, 0))
        return;
    if (g_matrix_mode == GL_PROJECTION) {
        if (g_proj_top > 0)
            g_proj_top--;
        else
            set_error(GL_INVALID_OPERATION);
    } else {
        if (g_mv_top > 0)
            g_mv_top--;
        else
            set_error(GL_INVALID_OPERATION);
    }
}

/* Replace the active matrix with a caller-supplied column-major matrix. */
void glLoadMatrixf(const GLfloat *matrix)
{
    if (matrix)
        memcpy(current_matrix(), matrix, sizeof(GLfloat) * 16);
}

/* Post-multiply the active matrix by a column-major matrix. */
void glMultMatrixf(const GLfloat *matrix)
{
    if (matrix)
        multiply(current_matrix(), current_matrix(), matrix);
}

/* Append a translation to the active matrix. */
void glTranslatef(GLfloat x, GLfloat y, GLfloat z)
{
    GLfloat values[3] = {x, y, z};
    if (list_put_floats(LIST_TRANSLATE, values, 3))
        return;
    GLfloat m[16];
    identity(m);
    m[12] = x;
    m[13] = y;
    m[14] = z;
    multiply(current_matrix(), current_matrix(), m);
}

/* Append a non-uniform scale to the active matrix. */
void glScalef(GLfloat x, GLfloat y, GLfloat z)
{
    GLfloat values[3] = {x, y, z};
    if (list_put_floats(LIST_SCALE, values, 3))
        return;
    GLfloat m[16];
    identity(m);
    m[0] = x;
    m[5] = y;
    m[10] = z;
    multiply(current_matrix(), current_matrix(), m);
}

/* Append a rotation of `angle` degrees around the given axis. */
void glRotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z)
{
    GLfloat values[4] = {angle, x, y, z};
    if (list_put_floats(LIST_ROTATE, values, 4))
        return;
    float length = gl_sqrt(x * x + y * y + z * z);
    if (length == 0) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    x /= length;
    y /= length;
    z /= length;
    float radians = angle * 3.14159265358979323846f / 180.0f;
    float c = gl_cos(radians);
    float s = gl_sin(radians);
    float t = 1 - c;
    GLfloat m[16];
    m[0] = x * x * t + c;
    m[1] = y * x * t + z * s;
    m[2] = x * z * t - y * s;
    m[3] = 0;
    m[4] = x * y * t - z * s;
    m[5] = y * y * t + c;
    m[6] = y * z * t + x * s;
    m[7] = 0;
    m[8] = x * z * t + y * s;
    m[9] = y * z * t - x * s;
    m[10] = z * z * t + c;
    m[11] = 0;
    m[12] = m[13] = m[14] = 0;
    m[15] = 1;
    multiply(current_matrix(), current_matrix(), m);
}

/* Append the standard perspective frustum matrix. */
void glFrustum(GLfloat left, GLfloat right, GLfloat bottom, GLfloat top,
               GLfloat near_plane, GLfloat far_plane)
{
    if (near_plane <= 0 || far_plane <= near_plane) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    GLfloat m[16];
    memset(m, 0, sizeof(m));
    m[0] = 2 * near_plane / (right - left);
    m[5] = 2 * near_plane / (top - bottom);
    m[8] = (right + left) / (right - left);
    m[9] = (top + bottom) / (top - bottom);
    m[10] = -(far_plane + near_plane) / (far_plane - near_plane);
    m[11] = -1;
    m[14] = -(2 * far_plane * near_plane) / (far_plane - near_plane);
    multiply(current_matrix(), current_matrix(), m);
}

/* Append the standard orthographic projection matrix. */
void glOrtho(GLfloat left, GLfloat right, GLfloat bottom, GLfloat top,
             GLfloat near_plane, GLfloat far_plane)
{
    GLfloat m[16];
    identity(m);
    m[0] = 2 / (right - left);
    m[5] = 2 / (top - bottom);
    m[10] = -2 / (far_plane - near_plane);
    m[12] = -(right + left) / (right - left);
    m[13] = -(top + bottom) / (top - bottom);
    m[14] = -(far_plane + near_plane) / (far_plane - near_plane);
    multiply(current_matrix(), current_matrix(), m);
}

/* Set the current vertex colour, which is captured at glVertex time. */
void glColor4f(GLfloat red, GLfloat green, GLfloat blue, GLfloat alpha)
{
    GLfloat values[4] = {red, green, blue, alpha};
    if (list_put_floats(LIST_COLOR, values, 4))
        return;
    g_color[0] = red;
    g_color[1] = green;
    g_color[2] = blue;
    g_color[3] = alpha;
}

/* Set the current colour with an opaque alpha. */
void glColor3f(GLfloat red, GLfloat green, GLfloat blue)
{
    glColor4f(red, green, blue, 1);
}

/* Allocate texture names and mark their objects usable. */
void glGenTextures(GLsizei count, GLuint *textures)
{
    if (!textures || count < 0) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    for (GLsizei i = 0; i < count; i++) {
        while (g_next_texture <= GL_MAX_TEXTURES &&
               g_textures[g_next_texture - 1].used)
            g_next_texture++;
        if (g_next_texture > GL_MAX_TEXTURES) {
            textures[i] = 0;
            continue;
        }
        struct gl_texture *texture = &g_textures[g_next_texture - 1];
        memset(texture, 0, sizeof(*texture));
        texture->used = 1;
        texture->min_filter = GL_NEAREST;
        texture->mag_filter = GL_NEAREST;
        texture->wrap_s = GL_REPEAT;
        texture->wrap_t = GL_REPEAT;
        textures[i] = g_next_texture++;
    }
}

/* Bind a texture name to the 2D target; 0 restores the untextured state. */
void glBindTexture(GLenum target, GLuint texture)
{
    if (list_put_u32(LIST_BIND_TEXTURE, texture))
        return;
    if (target != GL_TEXTURE_2D) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    if (texture > GL_MAX_TEXTURES) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    if (texture != 0) {
        struct gl_texture *object = &g_textures[texture - 1];
        if (!object->used) {
            memset(object, 0, sizeof(*object));
            object->used = 1;
            object->min_filter = GL_NEAREST;
            object->mag_filter = GL_NEAREST;
            object->wrap_s = GL_REPEAT;
            object->wrap_t = GL_REPEAT;
        }
    }
    g_bound_texture = texture;
}

/* Free texture objects and their image storage. */
void glDeleteTextures(GLsizei count, const GLuint *textures)
{
    if (!textures || count < 0) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    for (GLsizei i = 0; i < count; i++) {
        GLuint name = textures[i];
        if (name == 0 || name > GL_MAX_TEXTURES)
            continue;
        struct gl_texture *texture = &g_textures[name - 1];
        free(texture->pixels);
        memset(texture, 0, sizeof(*texture));
        if (g_bound_texture == name)
            g_bound_texture = 0;
    }
}

/* Upload an RGBA/RGB unsigned-byte image into the bound texture. */
void glTexImage2D(GLenum target, GLint level, GLint internal_format,
                  GLsizei width, GLsizei height, GLint border, GLenum format,
                  GLenum type, const void *pixels)
{
    if (target != GL_TEXTURE_2D || level != 0 || border != 0) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    if (width <= 0 || height <= 0 || width > GL_MAX_TEXTURE_DIM ||
        height > GL_MAX_TEXTURE_DIM) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    if ((format != GL_RGBA && format != GL_RGB) ||
        (internal_format != GL_RGBA && internal_format != GL_RGB) ||
        type != GL_UNSIGNED_BYTE) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    struct gl_texture *texture = texture_lookup(g_bound_texture);
    if (!texture) {
        set_error(GL_INVALID_OPERATION);
        return;
    }
    unsigned long count = (unsigned long)width * (unsigned long)height;
    unsigned int *image = malloc(count * sizeof(unsigned int));
    if (!image) {
        set_error(GL_OUT_OF_MEMORY);
        return;
    }
    const unsigned char *source = pixels;
    for (unsigned long i = 0; i < count; i++) {
        unsigned int red = 0, green = 0, blue = 0, alpha = 255;
        if (source) {
            if (format == GL_RGBA) {
                red = source[i * 4 + 0];
                green = source[i * 4 + 1];
                blue = source[i * 4 + 2];
                alpha = source[i * 4 + 3];
            } else {
                red = source[i * 3 + 0];
                green = source[i * 3 + 1];
                blue = source[i * 3 + 2];
            }
        }
        image[i] = (alpha << 24) | (red << 16) | (green << 8) | blue;
    }
    free(texture->pixels);
    texture->pixels = image;
    texture->width = width;
    texture->height = height;
}

/* Set the filter or wrap mode of the bound texture. */
void glTexParameteri(GLenum target, GLenum name, GLint value)
{
    if (target != GL_TEXTURE_2D) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    struct gl_texture *texture = texture_lookup(g_bound_texture);
    if (!texture) {
        set_error(GL_INVALID_OPERATION);
        return;
    }
    if (name == GL_TEXTURE_MIN_FILTER || name == GL_TEXTURE_MAG_FILTER) {
        if (value != GL_NEAREST && value != GL_LINEAR) {
            set_error(GL_INVALID_ENUM);
            return;
        }
        if (name == GL_TEXTURE_MIN_FILTER)
            texture->min_filter = (GLenum)value;
        else
            texture->mag_filter = (GLenum)value;
    } else if (name == GL_TEXTURE_WRAP_S || name == GL_TEXTURE_WRAP_T) {
        if (value != GL_REPEAT && value != GL_CLAMP) {
            set_error(GL_INVALID_ENUM);
            return;
        }
        if (name == GL_TEXTURE_WRAP_S)
            texture->wrap_s = (GLenum)value;
        else
            texture->wrap_t = (GLenum)value;
    } else {
        set_error(GL_INVALID_ENUM);
    }
}

/* Select how texture colour combines with the vertex colour. */
void glTexEnvi(GLenum target, GLenum name, GLint value)
{
    if (target != GL_TEXTURE_ENV || name != GL_TEXTURE_ENV_MODE ||
        (value != GL_MODULATE && value != GL_DECAL && value != GL_REPLACE &&
         value != GL_BLEND)) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    g_texenv = (GLenum)value;
}

/* Set the texture coordinate used by the next vertex. */
void glTexCoord2f(GLfloat s, GLfloat t)
{
    GLfloat values[2] = {s, t};
    if (list_put_floats(LIST_TEXCOORD, values, 2))
        return;
    g_texcoord[0] = s;
    g_texcoord[1] = t;
}

/* Set the normal used by the next lit vertex. */
void glNormal3f(GLfloat x, GLfloat y, GLfloat z)
{
    GLfloat values[3] = {x, y, z};
    if (list_put_floats(LIST_NORMAL, values, 3))
        return;
    g_normal[0] = x;
    g_normal[1] = y;
    g_normal[2] = z;
}

/* Set one light parameter; GL_POSITION is transformed into eye space. */
void glLightfv(GLenum light, GLenum name, const GLfloat *params)
{
    if (light < GL_LIGHT0 || light > GL_LIGHT7 || !params) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    struct gl_light *object = &g_lights[light - GL_LIGHT0];
    if (name == GL_POSITION) {
        GLfloat *mv = g_modelview[g_mv_top];
        for (int row = 0; row < 4; row++)
            object->position[row] =
                mv[0 * 4 + row] * params[0] + mv[1 * 4 + row] * params[1] +
                mv[2 * 4 + row] * params[2] + mv[3 * 4 + row] * params[3];
    } else if (name == GL_AMBIENT) {
        for (int i = 0; i < 4; i++)
            object->ambient[i] = params[i];
    } else if (name == GL_DIFFUSE) {
        for (int i = 0; i < 4; i++)
            object->diffuse[i] = params[i];
    } else if (name == GL_SPECULAR) {
        for (int i = 0; i < 4; i++)
            object->specular[i] = params[i];
    } else {
        set_error(GL_INVALID_ENUM);
    }
}

/* Set the global ambient term used by lighting. */
void glLightModelfv(GLenum name, const GLfloat *params)
{
    if (name != GL_LIGHT_MODEL_AMBIENT || !params) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    for (int i = 0; i < 4; i++)
        g_light_model_ambient[i] = params[i];
}

/* Set front/back material properties; both faces share one material. */
void glMaterialfv(GLenum face, GLenum name, const GLfloat *params)
{
    (void)face;
    if (!params) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    if (name == GL_AMBIENT || name == GL_AMBIENT_AND_DIFFUSE) {
        for (int i = 0; i < 4; i++)
            g_material_ambient[i] = params[i];
    }
    if (name == GL_DIFFUSE || name == GL_AMBIENT_AND_DIFFUSE) {
        for (int i = 0; i < 4; i++)
            g_material_diffuse[i] = params[i];
    } else if (name == GL_SPECULAR) {
        for (int i = 0; i < 4; i++)
            g_material_specular[i] = params[i];
    } else if (name == GL_EMISSION) {
        for (int i = 0; i < 4; i++)
            g_material_emission[i] = params[i];
    } else if (name == GL_SHININESS) {
        g_material_shininess = params[0];
        if (g_material_shininess < 0)
            g_material_shininess = 0;
        if (g_material_shininess > 128)
            g_material_shininess = 128;
    } else if (name != GL_AMBIENT && name != GL_AMBIENT_AND_DIFFUSE &&
               name != GL_DIFFUSE) {
        set_error(GL_INVALID_ENUM);
    }
}

/* Select source and destination alpha-blend factors. */
void glBlendFunc(GLenum source, GLenum destination)
{
    GLenum accepted[4] = {GL_ZERO, GL_ONE, GL_SRC_ALPHA,
                          GL_ONE_MINUS_SRC_ALPHA};
    int source_ok = 0, destination_ok = 0;
    for (int i = 0; i < 4; i++) {
        if (source == accepted[i])
            source_ok = 1;
        if (destination == accepted[i])
            destination_ok = 1;
    }
    if (!source_ok || !destination_ok) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    g_blend_src = source;
    g_blend_dst = destination;
}

/* Set the alpha-test comparison used before writing a fragment. */
void glAlphaFunc(GLenum function, GLclampf reference)
{
    if (function != GL_NEVER && function != GL_LESS &&
        function != GL_GREATER && function != GL_GEQUAL &&
        function != GL_ALWAYS) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    g_alpha_func = function;
    g_alpha_reference = reference;
}

/* Set the scissor rectangle in window coordinates. */
void glScissor(GLint x, GLint y, GLsizei width, GLsizei height)
{
    if (width < 0 || height < 0) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    g_scissor_x = x;
    /* OpenGL scissor Y is measured from the bottom; put_pixel is top-down. */
    g_scissor_y = g_height - (y + height);
    g_scissor_w = width;
    g_scissor_h = height;
}

/* Blend the fog colour into a vertex colour using its eye-space distance. */
static void apply_fog(const GLfloat eye[4], GLfloat color[4])
{
    if (!g_fog)
        return;
    float distance =
        gl_sqrt(eye[0] * eye[0] + eye[1] * eye[1] + eye[2] * eye[2]);
    float factor;
    if (g_fog_mode == GL_EXP) {
        factor = gl_exp(-g_fog_density * distance);
    } else if (g_fog_mode == GL_EXP2) {
        float d = g_fog_density * distance;
        factor = gl_exp(-d * d);
    } else {
        float span = g_fog_end - g_fog_start;
        factor = span > 0 ? (g_fog_end - distance) / span : 0;
    }
    if (factor < 0)
        factor = 0;
    if (factor > 1)
        factor = 1;
    for (int i = 0; i < 3; i++)
        color[i] = color[i] * factor + g_fog_color[i] * (1 - factor);
}

/* Transform and record one vertex; the colour is copied from current state. */
void glVertex4f(GLfloat x, GLfloat y, GLfloat z, GLfloat w)
{
    GLfloat values[4] = {x, y, z, w};
    if (list_put_floats(LIST_VERTEX, values, 4))
        return;
    if (!g_begin_active) {
        set_error(GL_INVALID_OPERATION);
        return;
    }
    if (g_batch_count >= GL_MAX_BATCH) {
        set_error(GL_INVALID_OPERATION);
        return;
    }
    GLfloat in[4] = {x, y, z, w};
    GLfloat eye[4];
    GLfloat *mv = g_modelview[g_mv_top];
    GLfloat *proj = g_projection[g_proj_top];
    for (int row = 0; row < 4; row++)
        eye[row] = mv[0 * 4 + row] * in[0] + mv[1 * 4 + row] * in[1] +
                   mv[2 * 4 + row] * in[2] + mv[3 * 4 + row] * in[3];
    struct gl_vertex *vertex = &g_batch[g_batch_count++];
    for (int row = 0; row < 4; row++)
        vertex->clip[row] = proj[0 * 4 + row] * eye[0] +
                            proj[1 * 4 + row] * eye[1] +
                            proj[2 * 4 + row] * eye[2] +
                            proj[3 * 4 + row] * eye[3];
    if (g_lighting)
        shade_vertex(eye, g_normal, vertex->color);
    else {
        vertex->color[0] = g_color[0];
        vertex->color[1] = g_color[1];
        vertex->color[2] = g_color[2];
        vertex->color[3] = g_color[3];
    }
    apply_fog(eye, vertex->color);
    vertex->texcoord[0] = g_texcoord[0];
    vertex->texcoord[1] = g_texcoord[1];
    vertex->invw = vertex->clip[3] != 0 ? 1.0f / vertex->clip[3] : 1.0f;
}

/* Record a vertex with w = 1. */
void glVertex3f(GLfloat x, GLfloat y, GLfloat z)
{
    glVertex4f(x, y, z, 1);
}

/* Record a z = 0, w = 1 vertex. */
void glVertex2f(GLfloat x, GLfloat y)
{
    glVertex4f(x, y, 0, 1);
}

/* Start a primitive batch; the mode is one of the GL_POINTS..GL_QUADS set. */
void glBegin(GLenum mode)
{
    if (list_put_u32(LIST_BEGIN, (unsigned int)mode))
        return;
    if (g_begin_active) {
        set_error(GL_INVALID_OPERATION);
        return;
    }
    g_begin_mode = mode;
    g_begin_active = 1;
    g_batch_count = 0;
}

/* Blend factor lookup for the two supported source/destination modes. */
static float blend_factor(GLenum factor, float alpha)
{
    if (factor == GL_SRC_ALPHA)
        return alpha;
    if (factor == GL_ONE_MINUS_SRC_ALPHA)
        return 1 - alpha;
    if (factor == GL_ONE)
        return 1;
    return 0;
}

/* Depth test, scissor, alpha test, blending and the final colour write. */
static void put_pixel(int x, int y, unsigned short depth, const float rgba[4])
{
    if (x < 0 || y < 0 || x >= g_width || y >= g_height)
        return;
    if (g_scissor_test &&
        (x < g_scissor_x || y < g_scissor_y ||
         x >= g_scissor_x + g_scissor_w || y >= g_scissor_y + g_scissor_h))
        return;

    int index = y * g_width + x;
    if (g_polygon_units || g_polygon_factor) {
        int bias = (int)(g_polygon_units * 65535.0f);
        int adjusted = (int)depth + bias;
        if (adjusted < 0)
            adjusted = 0;
        if (adjusted > 65535)
            adjusted = 65535;
        depth = (unsigned short)adjusted;
    }
    if (g_depth_test && g_depth) {
        unsigned short old = g_depth[index];
        int keep;
        switch (g_depth_func) {
        case GL_NEVER:
            return;
        case GL_LEQUAL:
            keep = depth <= old;
            break;
        case GL_ALWAYS:
            keep = 1;
            break;
        case GL_LESS:
        default:
            keep = depth < old;
            break;
        }
        if (!keep)
            return;
        if (g_depth_mask)
            g_depth[index] = depth;
    }

    float source[4] = {rgba[0], rgba[1], rgba[2], rgba[3]};
    if (g_alpha_test) {
        int pass;
        switch (g_alpha_func) {
        case GL_NEVER:
            pass = 0;
            break;
        case GL_LESS:
            pass = source[3] < g_alpha_reference;
            break;
        case GL_GREATER:
            pass = source[3] > g_alpha_reference;
            break;
        case GL_GEQUAL:
            pass = source[3] >= g_alpha_reference;
            break;
        case GL_ALWAYS:
        default:
            pass = 1;
            break;
        }
        if (!pass)
            return;
    }

    if (g_blend) {
        unsigned int destination = g_pixels[index];
        float dst[4];
        dst[0] = (float)((destination >> 16) & 0xFF) / 255.0f;
        dst[1] = (float)((destination >> 8) & 0xFF) / 255.0f;
        dst[2] = (float)(destination & 0xFF) / 255.0f;
        dst[3] = (float)((destination >> 24) & 0xFF) / 255.0f;
        float src_factor = blend_factor(g_blend_src, source[3]);
        float dst_factor = blend_factor(g_blend_dst, source[3]);
        for (int i = 0; i < 3; i++)
            source[i] = source[i] * src_factor + dst[i] * dst_factor;
        source[3] = source[3] + dst[3] * (1 - source[3]);
    }

    unsigned int packed = pack_color(source);
    unsigned int mask = (g_color_mask[0] ? 0x00FF0000u : 0) |
                        (g_color_mask[1] ? 0x0000FF00u : 0) |
                        (g_color_mask[2] ? 0x000000FFu : 0) |
                        (g_color_mask[3] ? 0xFF000000u : 0);
    g_pixels[index] = (packed & mask) | (g_pixels[index] & ~mask);
}

/* Window-space depth including the glDepthRange mapping. */
static unsigned short depth_value(float z)
{
    float window = (z + 1) * 0.5f;
    float mapped = g_depth_near + window * (g_depth_far - g_depth_near);
    if (mapped < 0)
        mapped = 0;
    if (mapped > 1)
        mapped = 1;
    return (unsigned short)(mapped * 65535.0f);
}

static void draw_point(const struct gl_vertex *vertex)
{
    if (vertex->clip[3] <= 0)
        return;
    float inv = 1.0f / vertex->clip[3];
    float x = vertex->clip[0] * inv;
    float y = vertex->clip[1] * inv;
    float z = vertex->clip[2] * inv;
    int sx = g_vp_x + (int)((x + 1) * 0.5f * g_vp_w);
    int sy = g_vp_y + (int)((1 - y) * 0.5f * g_vp_h);
    int size = (int)(g_point_size + 0.5f);
    if (size < 1)
        size = 1;
    int origin = (size - 1) / 2;
    for (int dy = 0; dy < size; dy++)
        for (int dx = 0; dx < size; dx++)
            put_pixel(sx - origin + dx, sy - origin + dy, depth_value(z),
                      vertex->color);
}

static void draw_line_offset(const struct gl_vertex *a,
                             const struct gl_vertex *b, int offset)
{
    float ax = a->clip[0] / a->clip[3];
    float ay = a->clip[1] / a->clip[3];
    float az = a->clip[2] / a->clip[3];
    float bx = b->clip[0] / b->clip[3];
    float by = b->clip[1] / b->clip[3];
    float bz = b->clip[2] / b->clip[3];
    int x0 = g_vp_x + (int)((ax + 1) * 0.5f * g_vp_w);
    int y0 = g_vp_y + (int)((1 - ay) * 0.5f * g_vp_h) + offset;
    int x1 = g_vp_x + (int)((bx + 1) * 0.5f * g_vp_w);
    int y1 = g_vp_y + (int)((1 - by) * 0.5f * g_vp_h) + offset;
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int steps = dx > dy ? dx : dy;
    if (steps == 0) {
        put_pixel(x0, y0, depth_value(az), a->color);
        return;
    }
    for (int i = 0; i <= steps; i++) {
        int x = x0 + (x1 - x0) * i / steps;
        int y = y0 + (y1 - y0) * i / steps;
        float t = (float)i / (float)steps;
        float z = az + (bz - az) * t;
        float color[4];
        for (int k = 0; k < 4; k++)
            color[k] = a->color[k] + (b->color[k] - a->color[k]) * t;
        put_pixel(x, y, depth_value(z), color);
    }
}

static void draw_line(const struct gl_vertex *a, const struct gl_vertex *b)
{
    if (a->clip[3] <= 0 || b->clip[3] <= 0)
        return;
    int width = (int)(g_line_width + 0.5f);
    if (width < 1)
        width = 1;
    int start = -(width - 1) / 2;
    for (int i = 0; i < width; i++)
        draw_line_offset(a, b, start + i);
}

static float edge(float ax, float ay, float bx, float by, float px, float py)
{
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

static void draw_triangle(const struct gl_vertex *va, const struct gl_vertex *vb,
                          const struct gl_vertex *vc)
{
    if (g_polygon_mode == GL_LINE) {
        draw_line(va, vb);
        draw_line(vb, vc);
        draw_line(vc, va);
        return;
    }
    if (g_polygon_mode == GL_POINT) {
        draw_point(va);
        draw_point(vb);
        draw_point(vc);
        return;
    }
    const struct gl_vertex *input[4] = {va, vb, vc, 0};
    int count = 0;

    /* Clip against the near plane z >= -w. */
    struct gl_vertex clipped[8];
    for (int i = 0; i < 3; i++) {
        const struct gl_vertex *a = input[i];
        const struct gl_vertex *b = input[(i + 1) % 3];
        float da = a->clip[2] + a->clip[3];
        float db = b->clip[2] + b->clip[3];
        if (da >= 0) {
            clipped[count++] = *a;
            if (db < 0) {
                float t = da / (da - db);
                struct gl_vertex *out = &clipped[count++];
                for (int k = 0; k < 4; k++)
                    out->clip[k] = a->clip[k] + (b->clip[k] - a->clip[k]) * t;
                for (int k = 0; k < 4; k++)
                    out->color[k] =
                        a->color[k] + (b->color[k] - a->color[k]) * t;
                for (int k = 0; k < 2; k++)
                    out->texcoord[k] = a->texcoord[k] +
                                       (b->texcoord[k] - a->texcoord[k]) * t;
                out->invw = out->clip[3] != 0 ? 1.0f / out->clip[3] : 1.0f;
            }
        } else if (db >= 0) {
            float t = da / (da - db);
            struct gl_vertex *out = &clipped[count++];
            for (int k = 0; k < 4; k++)
                out->clip[k] = a->clip[k] + (b->clip[k] - a->clip[k]) * t;
            for (int k = 0; k < 4; k++)
                out->color[k] = a->color[k] + (b->color[k] - a->color[k]) * t;
            for (int k = 0; k < 2; k++)
                out->texcoord[k] =
                    a->texcoord[k] + (b->texcoord[k] - a->texcoord[k]) * t;
            out->invw = out->clip[3] != 0 ? 1.0f / out->clip[3] : 1.0f;
        }
    }
    if (count < 3)
        return;
    int triangles = count - 2;

    for (int t = 0; t < triangles; t++) {
        const struct gl_vertex *a = &clipped[0];
        const struct gl_vertex *b = &clipped[t + 1];
        const struct gl_vertex *c = &clipped[t + 2];
        float ax = a->clip[0] / a->clip[3];
        float ay = a->clip[1] / a->clip[3];
        float az = a->clip[2] / a->clip[3];
        float bx = b->clip[0] / b->clip[3];
        float by = b->clip[1] / b->clip[3];
        float bz = b->clip[2] / b->clip[3];
        float cx = c->clip[0] / c->clip[3];
        float cy = c->clip[1] / c->clip[3];
        float cz = c->clip[2] / c->clip[3];

        int x0 = g_vp_x + (int)((ax + 1) * 0.5f * g_vp_w);
        int y0 = g_vp_y + (int)((1 - ay) * 0.5f * g_vp_h);
        int x1 = g_vp_x + (int)((bx + 1) * 0.5f * g_vp_w);
        int y1 = g_vp_y + (int)((1 - by) * 0.5f * g_vp_h);
        int x2 = g_vp_x + (int)((cx + 1) * 0.5f * g_vp_w);
        int y2 = g_vp_y + (int)((1 - cy) * 0.5f * g_vp_h);

        /* Work in window coordinates throughout.  The viewport Y flip turns a
         * CCW (OpenGL front) triangle into a positive-area one here. */
        float area = edge((float)x0, (float)y0, (float)x1, (float)y1,
                          (float)x2, (float)y2);
        if (area == 0)
            continue;
        if (g_cull && ((area > 0) != (g_front_face == GL_CCW)))
            continue;

        int minx = x0 < x1 ? (x0 < x2 ? x0 : x2) : (x1 < x2 ? x1 : x2);
        int maxx = x0 > x1 ? (x0 > x2 ? x0 : x2) : (x1 > x2 ? x1 : x2);
        int miny = y0 < y1 ? (y0 < y2 ? y0 : y2) : (y1 < y2 ? y1 : y2);
        int maxy = y0 > y1 ? (y0 > y2 ? y0 : y2) : (y1 > y2 ? y1 : y2);
        if (minx < 0) minx = 0;
        if (miny < 0) miny = 0;
        if (maxx >= g_width) maxx = g_width - 1;
        if (maxy >= g_height) maxy = g_height - 1;

        for (int y = miny; y <= maxy; y++) {
            for (int x = minx; x <= maxx; x++) {
                float px = x + 0.5f;
                float py = y + 0.5f;
                float w0 = edge((float)x1, (float)y1, (float)x2, (float)y2,
                                px, py);
                float w1 = edge((float)x2, (float)y2, (float)x0, (float)y0,
                                px, py);
                float w2 = edge((float)x0, (float)y0, (float)x1, (float)y1,
                                px, py);
                if (area > 0) {
                    if (w0 < 0 || w1 < 0 || w2 < 0)
                        continue;
                } else {
                    if (w0 > 0 || w1 > 0 || w2 > 0)
                        continue;
                }
                w0 /= area;
                w1 /= area;
                w2 /= area;
                float z = w0 * az + w1 * bz + w2 * cz;
                float color[4];
                if (g_shade == GL_FLAT) {
                    for (int k = 0; k < 4; k++)
                        color[k] = a->color[k];
                } else {
                    for (int k = 0; k < 4; k++)
                        color[k] = w0 * a->color[k] + w1 * b->color[k] +
                                   w2 * c->color[k];
                }

                if (g_texture_2d) {
                    float invw = w0 * a->invw + w1 * b->invw + w2 * c->invw;
                    if (invw == 0)
                        invw = 1;
                    float u = (w0 * a->texcoord[0] * a->invw +
                               w1 * b->texcoord[0] * b->invw +
                               w2 * c->texcoord[0] * c->invw) /
                              invw;
                    float v = (w0 * a->texcoord[1] * a->invw +
                               w1 * b->texcoord[1] * b->invw +
                               w2 * c->texcoord[1] * c->invw) /
                              invw;
                    float texel[4];
                    sample_texture(u, v, texel);
                    if (g_texenv == GL_REPLACE) {
                        for (int k = 0; k < 4; k++)
                            color[k] = texel[k];
                    } else if (g_texenv == GL_DECAL) {
                        for (int k = 0; k < 3; k++)
                            color[k] = color[k] * (1 - texel[3]) +
                                       texel[k] * texel[3];
                    } else {
                        for (int k = 0; k < 4; k++)
                            color[k] *= texel[k];
                    }
                }
                put_pixel(x, y, depth_value(z), color);
            }
        }
    }
}

/* Rasterize the recorded batch according to the glBegin mode. */
void glEnd(void)
{
    if (list_append(LIST_END, 0, 0))
        return;
    if (!g_begin_active) {
        set_error(GL_INVALID_OPERATION);
        return;
    }
    g_begin_active = 0;
    int count = g_batch_count;
    switch (g_begin_mode) {
    case GL_POINTS:
        for (int i = 0; i < count; i++)
            draw_point(&g_batch[i]);
        break;
    case GL_LINES:
        for (int i = 0; i + 1 < count; i += 2)
            draw_line(&g_batch[i], &g_batch[i + 1]);
        break;
    case GL_LINE_STRIP:
        for (int i = 0; i + 1 < count; i++)
            draw_line(&g_batch[i], &g_batch[i + 1]);
        break;
    case GL_LINE_LOOP:
        for (int i = 0; i + 1 < count; i++)
            draw_line(&g_batch[i], &g_batch[i + 1]);
        if (count > 2)
            draw_line(&g_batch[count - 1], &g_batch[0]);
        break;
    case GL_TRIANGLES:
        for (int i = 0; i + 2 < count; i += 3)
            draw_triangle(&g_batch[i], &g_batch[i + 1], &g_batch[i + 2]);
        break;
    case GL_TRIANGLE_STRIP:
        for (int i = 0; i + 2 < count; i++) {
            if (i & 1)
                draw_triangle(&g_batch[i + 1], &g_batch[i], &g_batch[i + 2]);
            else
                draw_triangle(&g_batch[i], &g_batch[i + 1], &g_batch[i + 2]);
        }
        break;
    case GL_TRIANGLE_FAN:
        for (int i = 1; i + 1 < count; i++)
            draw_triangle(&g_batch[0], &g_batch[i], &g_batch[i + 1]);
        break;
    case GL_QUADS:
        for (int i = 0; i + 3 < count; i += 4) {
            draw_triangle(&g_batch[i], &g_batch[i + 1], &g_batch[i + 2]);
            draw_triangle(&g_batch[i], &g_batch[i + 2], &g_batch[i + 3]);
        }
        break;
    default:
        set_error(GL_INVALID_ENUM);
        break;
    }
    g_batch_count = 0;
}

/* No queued commands exist, so finishing and flushing are no-ops. */
void glFinish(void) {}
void glFlush(void) {}

/* Return and clear the first error recorded since the last call. */
GLenum glGetError(void)
{
    GLenum error = g_error;
    g_error = GL_NO_ERROR;
    return error;
}

/* Read back RGBA bytes with the OpenGL bottom-left origin. */
void glReadPixels(GLint x, GLint y, GLsizei width, GLsizei height,
                  GLenum format, GLenum type, void *pixels)
{
    if (!g_pixels || format != GL_RGBA || type != GL_UNSIGNED_BYTE) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    GLubyte *out = pixels;
    for (int row = 0; row < height; row++) {
        int source_y = g_height - 1 - (y + row);
        for (int column = 0; column < width; column++) {
            int source_x = x + column;
            unsigned int color = 0;
            if (source_x >= 0 && source_x < g_width && source_y >= 0 &&
                source_y < g_height)
                color = g_pixels[source_y * g_width + source_x];
            out[(row * width + column) * 4 + 0] =
                (GLubyte)((color >> 16) & 0xFF);
            out[(row * width + column) * 4 + 1] =
                (GLubyte)((color >> 8) & 0xFF);
            out[(row * width + column) * 4 + 2] = (GLubyte)(color & 0xFF);
            out[(row * width + column) * 4 + 3] = 0xFF;
        }
    }
}

/* ------------------------------------------------------------------ *
 * Query surface                                                       *
 * ------------------------------------------------------------------ */

const GLubyte *glGetString(GLenum name)
{
    if (name == GL_VENDOR)
        return (const GLubyte *)"Zhaoxu OS";
    if (name == GL_RENDERER)
        return (const GLubyte *)"ZOS software rasterizer";
    if (name == GL_VERSION)
        return (const GLubyte *)"1.1 Zhaoxu";
    if (name == GL_EXTENSIONS)
        return (const GLubyte *)"";
    set_error(GL_INVALID_ENUM);
    return 0;
}

void glGetIntegerv(GLenum pname, GLint *params)
{
    if (!params)
        return;
    switch (pname) {
    case GL_MAX_TEXTURE_SIZE:
        params[0] = GL_MAX_TEXTURE_DIM;
        break;
    case GL_MAX_LIGHTS:
        params[0] = GL_MAX_LIGHT_COUNT;
        break;
    case GL_MAX_MODELVIEW_STACK_DEPTH:
        params[0] = GL_MAX_STACK;
        break;
    case GL_MAX_PROJECTION_STACK_DEPTH:
        params[0] = GL_MAX_STACK;
        break;
    case GL_MATRIX_MODE:
        params[0] = (GLint)g_matrix_mode;
        break;
    case GL_DEPTH_FUNC:
        params[0] = (GLint)g_depth_func;
        break;
    case GL_CULL_FACE_MODE:
        params[0] = (GLint)g_cull_face;
        break;
    case GL_FRONT_FACE:
        params[0] = (GLint)g_front_face;
        break;
    case GL_SHADE_MODEL:
        params[0] = (GLint)g_shade;
        break;
    case GL_POLYGON_MODE:
        params[0] = (GLint)g_polygon_mode;
        params[1] = (GLint)g_polygon_mode;
        break;
    case GL_UNPACK_ALIGNMENT:
        params[0] = g_unpack_alignment;
        break;
    case GL_PACK_ALIGNMENT:
        params[0] = g_pack_alignment;
        break;
    case GL_VIEWPORT:
        params[0] = g_vp_x;
        params[1] = g_vp_y;
        params[2] = g_vp_w;
        params[3] = g_vp_h;
        break;
    case GL_SCISSOR_BOX:
        params[0] = g_scissor_x;
        params[1] = g_scissor_y;
        params[2] = g_scissor_w;
        params[3] = g_scissor_h;
        break;
    default:
        set_error(GL_INVALID_ENUM);
        break;
    }
}

void glGetFloatv(GLenum pname, GLfloat *params)
{
    if (!params)
        return;
    switch (pname) {
    case GL_CURRENT_COLOR:
        params[0] = g_color[0];
        params[1] = g_color[1];
        params[2] = g_color[2];
        params[3] = g_color[3];
        break;
    case GL_FOG_COLOR:
        for (int i = 0; i < 4; i++)
            params[i] = g_fog_color[i];
        break;
    case GL_FOG_START:
        params[0] = g_fog_start;
        break;
    case GL_FOG_END:
        params[0] = g_fog_end;
        break;
    case GL_FOG_DENSITY:
        params[0] = g_fog_density;
        break;
    case GL_LINE_WIDTH:
        params[0] = g_line_width;
        break;
    case GL_POINT_SIZE:
        params[0] = g_point_size;
        break;
    case GL_DEPTH_CLEAR_VALUE:
        params[0] = g_clear_depth;
        break;
    case GL_DEPTH_RANGE:
        params[0] = g_depth_near;
        params[1] = g_depth_far;
        break;
    case GL_POLYGON_OFFSET_FACTOR:
        params[0] = g_polygon_factor;
        break;
    case GL_POLYGON_OFFSET_UNITS:
        params[0] = g_polygon_units;
        break;
    default: {
        GLint values[8];
        glGetIntegerv(pname, values);
        params[0] = (GLfloat)values[0];
        break;
    }
    }
}

void glGetBooleanv(GLenum pname, GLboolean *params)
{
    if (!params)
        return;
    GLint value = 0;
    switch (pname) {
    case GL_DEPTH_TEST:
        value = g_depth_test;
        break;
    case GL_CULL_FACE:
        value = g_cull;
        break;
    case GL_LIGHTING:
        value = g_lighting;
        break;
    case GL_BLEND:
        value = g_blend;
        break;
    case GL_ALPHA_TEST:
        value = g_alpha_test;
        break;
    case GL_SCISSOR_TEST:
        value = g_scissor_test;
        break;
    case GL_TEXTURE_2D:
        value = g_texture_2d;
        break;
    case GL_FOG:
        value = g_fog;
        break;
    case GL_DEPTH_WRITEMASK:
        value = g_depth_mask;
        break;
    case GL_COLOR_WRITEMASK:
        params[0] = (GLboolean)g_color_mask[0];
        params[1] = (GLboolean)g_color_mask[1];
        params[2] = (GLboolean)g_color_mask[2];
        params[3] = (GLboolean)g_color_mask[3];
        return;
    default:
        glGetIntegerv(pname, &value);
        break;
    }
    params[0] = value ? GL_TRUE : GL_FALSE;
}

GLboolean glIsEnabled(GLenum capability)
{
    switch (capability) {
    case GL_DEPTH_TEST:
        return g_depth_test ? GL_TRUE : GL_FALSE;
    case GL_CULL_FACE:
        return g_cull ? GL_TRUE : GL_FALSE;
    case GL_LIGHTING:
        return g_lighting ? GL_TRUE : GL_FALSE;
    case GL_BLEND:
        return g_blend ? GL_TRUE : GL_FALSE;
    case GL_ALPHA_TEST:
        return g_alpha_test ? GL_TRUE : GL_FALSE;
    case GL_SCISSOR_TEST:
        return g_scissor_test ? GL_TRUE : GL_FALSE;
    case GL_TEXTURE_2D:
        return g_texture_2d ? GL_TRUE : GL_FALSE;
    case GL_FOG:
        return g_fog ? GL_TRUE : GL_FALSE;
    case GL_VERTEX_ARRAY:
        return g_client_vertex_array ? GL_TRUE : GL_FALSE;
    case GL_COLOR_ARRAY:
        return g_client_color_array ? GL_TRUE : GL_FALSE;
    case GL_NORMAL_ARRAY:
        return g_client_normal_array ? GL_TRUE : GL_FALSE;
    case GL_TEXTURE_COORD_ARRAY:
        return g_client_texcoord_array ? GL_TRUE : GL_FALSE;
    default:
        if (capability >= GL_LIGHT0 && capability <= GL_LIGHT7)
            return g_lights[capability - GL_LIGHT0].enabled ? GL_TRUE
                                                             : GL_FALSE;
        set_error(GL_INVALID_ENUM);
        return GL_FALSE;
    }
}

GLboolean glIsTexture(GLuint texture)
{
    if (texture == 0 || texture >= GL_MAX_TEXTURES)
        return GL_FALSE;
    return g_textures[texture].used ? GL_TRUE : GL_FALSE;
}

void glGetTexParameteriv(GLenum target, GLenum pname, GLint *params)
{
    (void)target;
    if (!params)
        return;
    struct gl_texture *texture = texture_lookup(g_bound_texture);
    switch (pname) {
    case GL_TEXTURE_MIN_FILTER:
        params[0] = texture ? (GLint)texture->min_filter : GL_NEAREST;
        break;
    case GL_TEXTURE_MAG_FILTER:
        params[0] = texture ? (GLint)texture->mag_filter : GL_NEAREST;
        break;
    case GL_TEXTURE_WRAP_S:
        params[0] = texture ? (GLint)texture->wrap_s : GL_REPEAT;
        break;
    case GL_TEXTURE_WRAP_T:
        params[0] = texture ? (GLint)texture->wrap_t : GL_REPEAT;
        break;
    default:
        set_error(GL_INVALID_ENUM);
        break;
    }
}

/* ------------------------------------------------------------------ *
 * Raster state                                                        *
 * ------------------------------------------------------------------ */

void glDepthMask(GLboolean flag) { g_depth_mask = flag ? 1 : 0; }

void glColorMask(GLboolean red, GLboolean green, GLboolean blue,
                 GLboolean alpha)
{
    g_color_mask[0] = red ? 1 : 0;
    g_color_mask[1] = green ? 1 : 0;
    g_color_mask[2] = blue ? 1 : 0;
    g_color_mask[3] = alpha ? 1 : 0;
}

void glClearDepth(GLclampf depth)
{
    if (depth < 0)
        depth = 0;
    if (depth > 1)
        depth = 1;
    g_clear_depth = depth;
}

void glDepthRange(GLclampf near_value, GLclampf far_value)
{
    if (near_value < 0)
        near_value = 0;
    if (near_value > 1)
        near_value = 1;
    if (far_value < 0)
        far_value = 0;
    if (far_value > 1)
        far_value = 1;
    g_depth_near = near_value;
    g_depth_far = far_value;
}

void glPolygonMode(GLenum face, GLenum mode)
{
    (void)face;
    if (mode != GL_FILL && mode != GL_LINE && mode != GL_POINT) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    g_polygon_mode = mode;
}

void glPolygonOffset(GLfloat factor, GLfloat units)
{
    g_polygon_factor = factor;
    g_polygon_units = units;
}

void glLineWidth(GLfloat width)
{
    if (width <= 0) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    g_line_width = width;
}

void glPointSize(GLfloat size)
{
    if (size <= 0) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    g_point_size = size;
}

void glPixelStorei(GLenum pname, GLint value)
{
    if (pname == GL_UNPACK_ALIGNMENT)
        g_unpack_alignment = value == 1 || value == 2 || value == 4 ||
                                     value == 8
                                 ? value
                                 : 4;
    else if (pname == GL_PACK_ALIGNMENT)
        g_pack_alignment = value == 1 || value == 2 || value == 4 ||
                                   value == 8
                               ? value
                               : 4;
    else
        set_error(GL_INVALID_ENUM);
}

/* ------------------------------------------------------------------ *
 * Fog                                                                 *
 * ------------------------------------------------------------------ */

void glFogi(GLenum pname, GLint value)
{
    if (pname == GL_FOG_MODE)
        g_fog_mode = (GLenum)value;
    else
        set_error(GL_INVALID_ENUM);
}

void glFogf(GLenum pname, GLfloat value)
{
    switch (pname) {
    case GL_FOG_START:
        g_fog_start = value;
        break;
    case GL_FOG_END:
        g_fog_end = value;
        break;
    case GL_FOG_DENSITY:
        g_fog_density = value;
        break;
    default:
        set_error(GL_INVALID_ENUM);
        break;
    }
}

void glFogfv(GLenum pname, const GLfloat *params)
{
    if (!params)
        return;
    if (pname == GL_FOG_COLOR) {
        for (int i = 0; i < 4; i++)
            g_fog_color[i] = params[i];
    } else {
        glFogf(pname, params[0]);
    }
}

/* ------------------------------------------------------------------ *
 * Vector and byte entry points                                        *
 * ------------------------------------------------------------------ */

void glColor4fv(const GLfloat *color)
{
    glColor4f(color[0], color[1], color[2], color[3]);
}

void glColor3fv(const GLfloat *color)
{
    glColor3f(color[0], color[1], color[2]);
}

void glColor3ub(GLubyte red, GLubyte green, GLubyte blue)
{
    glColor3f(red / 255.0f, green / 255.0f, blue / 255.0f);
}

void glColor4ub(GLubyte red, GLubyte green, GLubyte blue, GLubyte alpha)
{
    glColor4f(red / 255.0f, green / 255.0f, blue / 255.0f, alpha / 255.0f);
}

void glColor3ubv(const GLubyte *color)
{
    glColor3ub(color[0], color[1], color[2]);
}

void glColor4ubv(const GLubyte *color)
{
    glColor4ub(color[0], color[1], color[2], color[3]);
}

void glVertex2fv(const GLfloat *vertex)
{
    glVertex2f(vertex[0], vertex[1]);
}

void glVertex3fv(const GLfloat *vertex)
{
    glVertex3f(vertex[0], vertex[1], vertex[2]);
}

void glVertex4fv(const GLfloat *vertex)
{
    glVertex4f(vertex[0], vertex[1], vertex[2], vertex[3]);
}

void glNormal3fv(const GLfloat *normal)
{
    glNormal3f(normal[0], normal[1], normal[2]);
}

void glTexCoord2fv(const GLfloat *coord)
{
    glTexCoord2f(coord[0], coord[1]);
}

void glTexParameterf(GLenum target, GLenum name, GLfloat value)
{
    glTexParameteri(target, name, (GLint)value);
}

void glMaterialf(GLenum face, GLenum name, GLfloat value)
{
    (void)face;
    if (name == GL_SHININESS)
        g_material_shininess = value;
    else
        set_error(GL_INVALID_ENUM);
}

/* ------------------------------------------------------------------ *
 * Textures: sub-image update                                          *
 * ------------------------------------------------------------------ */

void glTexSubImage2D(GLenum target, GLint level, GLint xoffset,
                     GLint yoffset, GLsizei width, GLsizei height,
                     GLenum format, GLenum type, const void *pixels)
{
    if (target != GL_TEXTURE_2D || level != 0 || !pixels ||
        (format != GL_RGBA && format != GL_RGB) || type != GL_UNSIGNED_BYTE) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    struct gl_texture *texture = texture_lookup(g_bound_texture);
    if (!texture) {
        set_error(GL_INVALID_OPERATION);
        return;
    }
    const GLubyte *source = pixels;
    for (int y = 0; y < height; y++) {
        int destination_y = yoffset + y;
        if (destination_y < 0 || destination_y >= texture->height)
            continue;
        for (int x = 0; x < width; x++) {
            int destination_x = xoffset + x;
            if (destination_x < 0 || destination_x >= texture->width)
                continue;
            const GLubyte *texel =
                source + ((unsigned long)y * width + x) *
                             (format == GL_RGBA ? 4 : 3);
            unsigned int red = texel[0];
            unsigned int green = texel[1];
            unsigned int blue = texel[2];
            unsigned int alpha = format == GL_RGBA ? texel[3] : 255;
            texture->pixels[destination_y * texture->width + destination_x] =
                (alpha << 24) | (red << 16) | (green << 8) | blue;
        }
    }
}

/* ------------------------------------------------------------------ *
 * Client-side vertex arrays                                           *
 * ------------------------------------------------------------------ */

void glVertexPointer(GLint size, GLenum type, GLsizei stride,
                     const void *pointer)
{
    if (type != GL_FLOAT || size < 2 || size > 4) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    g_vertex_pointer = pointer;
    g_vertex_stride = stride;
    g_vertex_size = size;
}

void glColorPointer(GLint size, GLenum type, GLsizei stride,
                    const void *pointer)
{
    if (type != GL_FLOAT || size < 3 || size > 4) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    g_color_pointer = pointer;
    g_color_stride = stride;
    g_color_size = size;
}

void glNormalPointer(GLenum type, GLsizei stride, const void *pointer)
{
    if (type != GL_FLOAT) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    g_normal_pointer = pointer;
    g_normal_stride = stride;
}

void glTexCoordPointer(GLint size, GLenum type, GLsizei stride,
                       const void *pointer)
{
    if (type != GL_FLOAT || size < 2 || size > 4) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    g_texcoord_pointer = pointer;
    g_texcoord_stride = stride;
    g_texcoord_size = size;
}

void glEnableClientState(GLenum array)
{
    if (array == GL_VERTEX_ARRAY)
        g_client_vertex_array = 1;
    else if (array == GL_COLOR_ARRAY)
        g_client_color_array = 1;
    else if (array == GL_NORMAL_ARRAY)
        g_client_normal_array = 1;
    else if (array == GL_TEXTURE_COORD_ARRAY)
        g_client_texcoord_array = 1;
    else
        set_error(GL_INVALID_ENUM);
}

void glDisableClientState(GLenum array)
{
    if (array == GL_VERTEX_ARRAY)
        g_client_vertex_array = 0;
    else if (array == GL_COLOR_ARRAY)
        g_client_color_array = 0;
    else if (array == GL_NORMAL_ARRAY)
        g_client_normal_array = 0;
    else if (array == GL_TEXTURE_COORD_ARRAY)
        g_client_texcoord_array = 0;
    else
        set_error(GL_INVALID_ENUM);
}

void glArrayElement(GLint index)
{
    if (!g_client_vertex_array || !g_vertex_pointer) {
        set_error(GL_INVALID_OPERATION);
        return;
    }
    long vertex_stride = g_vertex_stride
                             ? g_vertex_stride
                             : (long)g_vertex_size * (long)sizeof(GLfloat);
    const GLfloat *vertex =
        (const GLfloat *)((const char *)g_vertex_pointer + index * vertex_stride);
    if (g_client_normal_array && g_normal_pointer) {
        long stride = g_normal_stride
                          ? g_normal_stride
                          : 3 * (long)sizeof(GLfloat);
        const GLfloat *normal =
            (const GLfloat *)((const char *)g_normal_pointer + index * stride);
        glNormal3f(normal[0], normal[1], normal[2]);
    }
    if (g_client_color_array && g_color_pointer) {
        long stride = g_color_stride
                          ? g_color_stride
                          : (long)g_color_size * (long)sizeof(GLfloat);
        const GLfloat *color =
            (const GLfloat *)((const char *)g_color_pointer + index * stride);
        glColor4f(color[0], color[1], color[2],
                  g_color_size >= 4 ? color[3] : 1.0f);
    }
    if (g_client_texcoord_array && g_texcoord_pointer) {
        long stride = g_texcoord_stride
                          ? g_texcoord_stride
                          : (long)g_texcoord_size * (long)sizeof(GLfloat);
        const GLfloat *coord =
            (const GLfloat *)((const char *)g_texcoord_pointer + index * stride);
        glTexCoord2f(coord[0], coord[1]);
    }
    glVertex3f(vertex[0], vertex[1],
               g_vertex_size >= 3 ? vertex[2] : 0.0f);
}

void glDrawArrays(GLenum mode, GLint first, GLsizei count)
{
    if (count < 0 || first < 0) {
        set_error(GL_INVALID_VALUE);
        return;
    }
    glBegin(mode);
    for (GLsizei i = 0; i < count; i++)
        glArrayElement(first + i);
    glEnd();
}

void glDrawElements(GLenum mode, GLsizei count, GLenum type,
                    const void *indices)
{
    if (count < 0 || (type != GL_UNSIGNED_INT && type != GL_UNSIGNED_SHORT)) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    glBegin(mode);
    for (GLsizei i = 0; i < count; i++) {
        GLint index = type == GL_UNSIGNED_INT
                          ? (GLint)((const GLuint *)indices)[i]
                          : (GLint)((const unsigned short *)indices)[i];
        glArrayElement(index);
    }
    glEnd();
}

/* ------------------------------------------------------------------ *
 * Display lists                                                       *
 * ------------------------------------------------------------------ */

static GLuint g_list_base;

static void list_execute(const unsigned char *data, unsigned long length)
{
    int was_replaying = g_list_replaying;
    g_list_replaying = 1;
    unsigned long at = 0;
    while (at + 8 <= length) {
        unsigned int op;
        unsigned int bytes;
        memcpy(&op, data + at, 4);
        memcpy(&bytes, data + at + 4, sizeof(bytes));
        if (at + 8 + bytes > length)
            break;
        const unsigned char *payload = data + at + 8;
        float values[4];
        unsigned int value = 0;
        if (bytes >= sizeof(values))
            memcpy(values, payload, sizeof(values));
        else if (bytes >= sizeof(value))
            memcpy(values, payload, bytes);
        if (bytes >= sizeof(value))
            memcpy(&value, payload, sizeof(value));
        switch (op) {
        case LIST_BEGIN:
            glBegin((GLenum)value);
            break;
        case LIST_END:
            glEnd();
            break;
        case LIST_VERTEX:
            glVertex4f(values[0], values[1], values[2], values[3]);
            break;
        case LIST_COLOR:
            glColor4f(values[0], values[1], values[2], values[3]);
            break;
        case LIST_NORMAL:
            glNormal3f(values[0], values[1], values[2]);
            break;
        case LIST_TEXCOORD:
            glTexCoord2f(values[0], values[1]);
            break;
        case LIST_MATRIX_MODE:
            glMatrixMode((GLenum)value);
            break;
        case LIST_LOAD_IDENTITY:
            glLoadIdentity();
            break;
        case LIST_PUSH:
            glPushMatrix();
            break;
        case LIST_POP:
            glPopMatrix();
            break;
        case LIST_TRANSLATE:
            glTranslatef(values[0], values[1], values[2]);
            break;
        case LIST_ROTATE:
            glRotatef(values[0], values[1], values[2], values[3]);
            break;
        case LIST_SCALE:
            glScalef(values[0], values[1], values[2]);
            break;
        case LIST_ENABLE:
            glEnable((GLenum)value);
            break;
        case LIST_DISABLE:
            glDisable((GLenum)value);
            break;
        case LIST_BIND_TEXTURE:
            glBindTexture(GL_TEXTURE_2D, value);
            break;
        case LIST_CALL:
            glCallList(value);
            break;
        default:
            break;
        }
        at += 8 + bytes;
    }
    g_list_replaying = was_replaying;
}

/* Reserve a contiguous run of display-list names starting at 1. */
GLuint glGenLists(GLsizei range)
{
    if (range <= 0)
        return 0;
    for (GLuint start = 0; (int)start + range <= GL_MAX_LISTS; start++) {
        int free_run = 1;
        for (GLsizei i = 0; i < range; i++)
            if (g_lists[start + i].used)
                free_run = 0;
        if (!free_run)
            continue;
        for (GLsizei i = 0; i < range; i++) {
            g_lists[start + i].used = 1;
            g_lists[start + i].length = 0;
        }
        return start + 1;
    }
    return 0;
}

void glNewList(GLuint list, GLenum mode)
{
    if (list == 0 || list > GL_MAX_LISTS || g_list_compile) {
        set_error(GL_INVALID_OPERATION);
        return;
    }
    if (mode != GL_COMPILE && mode != GL_COMPILE_AND_EXECUTE) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    typeof(g_lists[0]) *entry = &g_lists[list - 1];
    if (entry->data) {
        free(entry->data);
        entry->data = 0;
        entry->capacity = 0;
    }
    entry->used = 1;
    entry->length = 0;
    g_list_target = (int)list - 1;
    g_list_compile = mode == GL_COMPILE_AND_EXECUTE ? 2 : 1;
}

void glEndList(void)
{
    g_list_compile = 0;
    g_list_target = -1;
}

void glDeleteLists(GLuint list, GLsizei range)
{
    if (list == 0 || range < 0 || list > GL_MAX_LISTS)
        return;
    for (GLsizei i = 0; i < range && (GLuint)(list + i) <= GL_MAX_LISTS; i++) {
        typeof(g_lists[0]) *entry = &g_lists[list + i - 1];
        if (entry->data)
            free(entry->data);
        entry->data = 0;
        entry->length = 0;
        entry->capacity = 0;
        entry->used = 0;
    }
}

void glCallList(GLuint list)
{
    if (g_list_compile && !g_list_replaying) {
        list_put_u32(LIST_CALL, list);
        if (g_list_compile == 1)
            return;
    }
    if (list == 0 || list > GL_MAX_LISTS)
        return;
    typeof(g_lists[0]) *entry = &g_lists[list - 1];
    if (!entry->used || !entry->data || !entry->length)
        return;
    list_execute(entry->data, entry->length);
}

void glListBase(GLuint base)
{
    g_list_base = base;
}

void glCallLists(GLsizei count, GLenum type, const void *lists)
{
    if (count < 0 || (type != GL_UNSIGNED_BYTE && type != GL_UNSIGNED_SHORT &&
                      type != GL_UNSIGNED_INT)) {
        set_error(GL_INVALID_ENUM);
        return;
    }
    for (GLsizei i = 0; i < count; i++) {
        GLuint value;
        if (type == GL_UNSIGNED_BYTE)
            value = ((const GLubyte *)lists)[i];
        else if (type == GL_UNSIGNED_SHORT)
            value = ((const unsigned short *)lists)[i];
        else
            value = ((const GLuint *)lists)[i];
        glCallList(g_list_base + value);
    }
}
