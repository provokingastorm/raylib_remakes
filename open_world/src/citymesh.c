/*
 * citymesh.c
 * ----------------------------------------------------------------------------
 * Facade textures and static city geometry (see citymesh.h).
 * ----------------------------------------------------------------------------
 */

#include "citymesh.h"

#include <math.h>
#include <string.h>

#include "game.h"
#include "meshbuild.h"

#define TEXTURE_SIZE 256
#define CELL_PIXELS 32
#define CHUNK_COUNT (RENDER_CHUNKS * RENDER_CHUNKS)

/* ========================================================================== */
/* Textures                                                                   */
/* ========================================================================== */

static unsigned int texture_rng = 0x1234567u;

static float trand(void)
{
    texture_rng ^= texture_rng << 13;
    texture_rng ^= texture_rng >> 17;
    texture_rng ^= texture_rng << 5;
    return (float)(texture_rng & 0xffffu) / 65535.0f;
}

static Color rgb(const float r, const float g, const float b, const bool lit)
{
    const float cr = r < 0.0f ? 0.0f : (r > 1.0f ? 1.0f : r);
    const float cg = g < 0.0f ? 0.0f : (g > 1.0f ? 1.0f : g);
    const float cb = b < 0.0f ? 0.0f : (b > 1.0f ? 1.0f : b);
    return CLITERAL(Color)
    {
        (unsigned char)(cr * 255.0f), (unsigned char)(cg * 255.0f),
                            (unsigned char)(cb * 255.0f), lit ? 255 : 0
                            }
                            ;
}

static Texture2D finish_texture(Color *const pixels, const bool repeat)
{
    Image image;
    image.data = pixels;
    image.width = TEXTURE_SIZE;
    image.height = TEXTURE_SIZE;
    image.mipmaps = 1;
    image.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    Texture2D texture = LoadTextureFromImage(image);
    GenTextureMipmaps(&texture);
    SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(texture, repeat ? TEXTURE_WRAP_REPEAT : TEXTURE_WRAP_CLAMP);
    UnloadImage(image);
    return texture;
}

/* Office: tall glass panes between thin mullions, a spandrel band per floor. */
static Texture2D make_office(void)
{
    Color *const pixels = (Color *)MemAlloc(TEXTURE_SIZE * TEXTURE_SIZE * sizeof(Color));
    for (int cy = 0; cy < 8; ++cy)
    {
        for (int cx = 0; cx < 8; ++cx)
        {
            const bool lit = trand() < 0.32f;
            const float shade = 0.9f + trand() * 0.15f;
            for (int py = 0; py < CELL_PIXELS; ++py)
            {
                for (int px = 0; px < CELL_PIXELS; ++px)
                {
                    const int x = cx * CELL_PIXELS + px;
                    const int y = cy * CELL_PIXELS + py;
                    Color color;
                    const bool spandrel = py >= 26;
                    const bool mullion = px <= 1 || px == 16;
                    if (spandrel)
                    {
                        color = rgb(0.78f, 0.78f, 0.80f, false);
                    }
                    else if (mullion)
                    {
                        color = rgb(0.95f, 0.95f, 0.95f, false);
                    }
                    else
                    {
                        const float gradient = 0.08f * (float)py / 26.0f;
                        color = lit ? rgb(0.62f * shade, 0.62f * shade, 0.60f * shade, true)
                                    : rgb((0.36f + gradient) * shade, (0.46f + gradient) * shade,
                                          (0.58f + gradient) * shade, false);
                    }
                    pixels[y * TEXTURE_SIZE + x] = color;
                }
            }
        }
    }
    return finish_texture(pixels, true);
}

/* Apartments: punched windows with frames and sills, some curtained. */
static Texture2D make_apartment(void)
{
    Color *const pixels = (Color *)MemAlloc(TEXTURE_SIZE * TEXTURE_SIZE * sizeof(Color));
    for (int cy = 0; cy < 8; ++cy)
    {
        for (int cx = 0; cx < 8; ++cx)
        {
            const bool lit = trand() < 0.42f;
            const bool curtains = trand() < 0.35f;
            const float wall_noise = 0.95f + trand() * 0.06f;
            for (int py = 0; py < CELL_PIXELS; ++py)
            {
                for (int px = 0; px < CELL_PIXELS; ++px)
                {
                    const int x = cx * CELL_PIXELS + px;
                    const int y = cy * CELL_PIXELS + py;
                    Color color = rgb(wall_noise, wall_noise, wall_noise, false);
                    const bool in_frame = px >= 8 && px <= 23 && py >= 6 && py <= 23;
                    const bool in_glass = px >= 10 && px <= 21 && py >= 8 && py <= 21;
                    const bool sill = px >= 7 && px <= 24 && py >= 24 && py <= 25;
                    const bool lintel = px >= 8 && px <= 23 && py >= 4 && py <= 5;
                    if (sill || lintel)
                    {
                        color = rgb(0.78f, 0.76f, 0.72f, false);
                    }
                    else if (in_glass)
                    {
                        if (lit)
                        {
                            color = curtains ? rgb(0.75f, 0.55f, 0.38f, true)
                                             : rgb(0.70f, 0.66f, 0.58f, true);
                        }
                        else
                        {
                            color = curtains ? rgb(0.42f, 0.36f, 0.34f, false)
                                             : rgb(0.24f, 0.30f, 0.40f, false);
                        }
                        if (px == 15 || px == 16)
                        {
                            color = rgb(0.85f, 0.85f, 0.82f, false);
                        }
                    }
                    else if (in_frame)
                    {
                        color = rgb(0.88f, 0.88f, 0.86f, false);
                    }
                    pixels[y * TEXTURE_SIZE + x] = color;
                }
            }
        }
    }
    return finish_texture(pixels, true);
}

/* Industrial: corrugated panels, a strip of windows every third floor. */
static Texture2D make_industrial(void)
{
    Color *const pixels = (Color *)MemAlloc(TEXTURE_SIZE * TEXTURE_SIZE * sizeof(Color));
    for (int cy = 0; cy < 8; ++cy)
    {
        for (int cx = 0; cx < 8; ++cx)
        {
            const bool lit = trand() < 0.25f;
            const bool windows = cy % 3 == 1;
            const float stain = 0.92f + trand() * 0.08f;
            for (int py = 0; py < CELL_PIXELS; ++py)
            {
                for (int px = 0; px < CELL_PIXELS; ++px)
                {
                    const int x = cx * CELL_PIXELS + px;
                    const int y = cy * CELL_PIXELS + py;
                    const float ridge = (x % 4) < 2 ? 1.0f : 0.84f;
                    Color color = rgb(ridge * stain, ridge * stain, ridge * stain, false);
                    if (windows && py >= 8 && py <= 18)
                    {
                        const bool mullion = px % 8 == 0;
                        if (mullion)
                        {
                            color = rgb(0.6f, 0.6f, 0.6f, false);
                        }
                        else
                        {
                            color = lit ? rgb(0.66f, 0.64f, 0.52f, true)
                                        : rgb(0.30f, 0.36f, 0.42f, false);
                        }
                    }
                    if (py == 31)
                    {
                        color = rgb(0.6f, 0.6f, 0.6f, false);
                    }
                    pixels[y * TEXTURE_SIZE + x] = color;
                }
            }
        }
    }
    return finish_texture(pixels, true);
}

static Texture2D make_sprite(const bool puffy)
{
    const int size = 64;
    Color *const pixels = (Color *)MemAlloc((unsigned int)(size * size) * sizeof(Color));
    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            const float dx = ((float)x + 0.5f) / (float)size * 2.0f - 1.0f;
            const float dy = ((float)y + 0.5f) / (float)size * 2.0f - 1.0f;
            float r = sqrtf(dx * dx + dy * dy);
            if (puffy)
            {
                const float angle = atan2f(dy, dx);
                r *= 1.0f + 0.12f * sinf(angle * 5.0f) + 0.06f * sinf(angle * 11.0f + 1.0f);
            }
            float a = 1.0f - r;
            a = a < 0.0f ? 0.0f : a;
            a = puffy ? powf(a, 0.8f) : a * a;
            pixels[y * size + x] = CLITERAL(Color)
            {
                255, 255, 255, (unsigned char)(a * 255.0f)
            }
            ;
        }
    }
    Image image;
    image.data = pixels;
    image.width = size;
    image.height = size;
    image.mipmaps = 1;
    image.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    Texture2D texture = LoadTextureFromImage(image);
    GenTextureMipmaps(&texture);
    SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
    UnloadImage(image);
    return texture;
}

void citymesh_make_textures(render_state_t *const render)
{
    render->facades[RENDER_MATERIAL_PLAIN].id = 0;
    render->facades[RENDER_MATERIAL_OFFICE] = make_office();
    render->facades[RENDER_MATERIAL_APARTMENT] = make_apartment();
    render->facades[RENDER_MATERIAL_INDUSTRIAL] = make_industrial();
    render->glow = make_sprite(false);
    render->smoke = make_sprite(true);
}

/* ========================================================================== */
/* Chunk builders                                                             */
/* ========================================================================== */

static mesh_builder_t builders[CHUNK_COUNT][RENDER_MATERIAL_COUNT];

static int chunk_of(const float x, const float z)
{
    int cx = (int)floorf((x - RENDER_CHUNK_ORIGIN) / RENDER_CHUNK_SIZE);
    int cz = (int)floorf((z - RENDER_CHUNK_ORIGIN) / RENDER_CHUNK_SIZE);
    cx = cx < 0 ? 0 : (cx >= RENDER_CHUNKS ? RENDER_CHUNKS - 1 : cx);
    cz = cz < 0 ? 0 : (cz >= RENDER_CHUNKS ? RENDER_CHUNKS - 1 : cz);
    return cz * RENDER_CHUNKS + cx;
}

static mesh_builder_t *plain_at(const float x, const float z)
{
    return &builders[chunk_of(x, z)][RENDER_MATERIAL_PLAIN];
}

static Vector3 v3(const float x, const float y, const float z)
{
    return CLITERAL(Vector3)
    {
        x, y, z
    }
    ;
}

static Color shade(const Color color, const float factor)
{
    const float r = (float)color.r * factor;
    const float g = (float)color.g * factor;
    const float b = (float)color.b * factor;
    return CLITERAL(Color)
    {
        (unsigned char)(r > 255.0f ? 255.0f : r),
                            (unsigned char)(g > 255.0f ? 255.0f : g),
                            (unsigned char)(b > 255.0f ? 255.0f : b), color.a
                            }
                            ;
}

/* ========================================================================== */
/* Ground                                                                     */
/* ========================================================================== */

static const Color asphalt =
{
    54, 56, 60, 255
}
;
static const Color sidewalk =
{
    150, 147, 140, 255
}
;
static const Color curb =
{
    172, 170, 162, 255
}
;
static const Color lot_ground =
{
    122, 120, 114, 255
}
;
static const Color paint_white =
{
    214, 214, 206, 255
}
;
static const Color paint_yellow =
{
    214, 180, 60, 255
}
;

/* A raised slab: top at CURB_HEIGHT and curb faces on all four sides. */
static void raised_slab(const float x0, const float z0, const float x1, const float z1,
                        const Color top)
{
    const float cx = (x0 + x1) * 0.5f;
    const float cz = (z0 + z1) * 0.5f;
    mesh_builder_t *const builder = plain_at(cx, cz);
    mb_flat(builder, x0, z0, x1, z1, CURB_HEIGHT, MODE_LIT, top);
    const float y0 = 0.0f;
    const float y1 = CURB_HEIGHT;
    mb_quad_simple(builder, v3(x0, y0, z0), v3(x1, y0, z0), v3(x1, y1, z0), v3(x0, y1, z0),
                   v3(0.0f, 0.0f, -1.0f), MODE_LIT, curb);
    mb_quad_simple(builder, v3(x0, y0, z1), v3(x1, y0, z1), v3(x1, y1, z1), v3(x0, y1, z1),
                   v3(0.0f, 0.0f, 1.0f), MODE_LIT, curb);
    mb_quad_simple(builder, v3(x0, y0, z0), v3(x0, y0, z1), v3(x0, y1, z1), v3(x0, y1, z0),
                   v3(-1.0f, 0.0f, 0.0f), MODE_LIT, curb);
    mb_quad_simple(builder, v3(x1, y0, z0), v3(x1, y0, z1), v3(x1, y1, z1), v3(x1, y1, z0),
                   v3(1.0f, 0.0f, 0.0f), MODE_LIT, curb);
}

static void build_ground(const city_t *const city)
{
    /* Asphalt under everything, in tiles so it chunks. */
    const float tile = 32.0f;
    for (float z = LAND_MIN; z < LAND_MAX; z += tile)
    {
        for (float x = LAND_MIN; x < LAND_MAX; x += tile)
        {
            const float x1 = fminf(x + tile, LAND_MAX);
            const float z1 = fminf(z + tile, LAND_MAX);
            mb_flat(plain_at((x + x1) * 0.5f, (z + z1) * 0.5f), x, z, x1, z1, 0.0f, MODE_LIT,
                    asphalt);
        }
    }

    /* Blocks: sidewalks and lots. */
    for (int block_z = 0; block_z < CITY_BLOCKS; ++block_z)
    {
        for (int block_x = 0; block_x < CITY_BLOCKS; ++block_x)
        {
            const Rectangle rect = city_block_curb_rect(block_x, block_z);
            raised_slab(rect.x, rect.y, rect.x + rect.width, rect.y + rect.height, sidewalk);
            const Rectangle lot = city_block_lot_rect(block_x, block_z);
            mb_flat(plain_at(lot.x + lot.width * 0.5f, lot.y + lot.height * 0.5f), lot.x, lot.y,
                    lot.x + lot.width, lot.y + lot.height, CURB_HEIGHT + 0.015f, MODE_LIT,
                    lot_ground);
        }
    }

    /* Promenade strips beyond the ring road, in segments. */
    const float inner_lo = -ROAD_HALF_WIDTH;
    const float inner_hi = CITY_SIZE + ROAD_HALF_WIDTH;
    const Color promenade =
    {
        158, 150, 136, 255
    }
    ;
    for (float s = LAND_MIN; s < LAND_MAX; s += 64.0f)
    {
        const float e = fminf(s + 64.0f, LAND_MAX);
        raised_slab(s, LAND_MIN, e, inner_lo, promenade);
        raised_slab(s, inner_hi, e, LAND_MAX, promenade);
    }
    for (float s = inner_lo; s < inner_hi; s += 64.0f)
    {
        const float e = fminf(s + 64.0f, inner_hi);
        raised_slab(LAND_MIN, s, inner_lo, e, promenade);
        raised_slab(inner_hi, s, LAND_MAX, e, promenade);
    }

    /* The island's edge down to the water, and the sea wall on top. */
    const Color quay =
    {
        96, 92, 86, 255
    }
    ;
    const Color wall =
    {
        132, 126, 116, 255
    }
    ;
    const float bottom = WATER_LEVEL - 3.0f;
    for (float s = LAND_MIN; s < LAND_MAX; s += 32.0f)
    {
        const float e = fminf(s + 32.0f, LAND_MAX);
        mb_quad_simple(plain_at((s + e) * 0.5f, LAND_MIN), v3(s, bottom, LAND_MIN),
                       v3(e, bottom, LAND_MIN), v3(e, CURB_HEIGHT, LAND_MIN),
                       v3(s, CURB_HEIGHT, LAND_MIN), v3(0.0f, 0.0f, -1.0f), MODE_LIT, quay);
        mb_quad_simple(plain_at((s + e) * 0.5f, LAND_MAX), v3(s, bottom, LAND_MAX),
                       v3(e, bottom, LAND_MAX), v3(e, CURB_HEIGHT, LAND_MAX),
                       v3(s, CURB_HEIGHT, LAND_MAX), v3(0.0f, 0.0f, 1.0f), MODE_LIT, quay);
        mb_quad_simple(plain_at(LAND_MIN, (s + e) * 0.5f), v3(LAND_MIN, bottom, s),
                       v3(LAND_MIN, bottom, e), v3(LAND_MIN, CURB_HEIGHT, e),
                       v3(LAND_MIN, CURB_HEIGHT, s), v3(-1.0f, 0.0f, 0.0f), MODE_LIT, quay);
        mb_quad_simple(plain_at(LAND_MAX, (s + e) * 0.5f), v3(LAND_MAX, bottom, s),
                       v3(LAND_MAX, bottom, e), v3(LAND_MAX, CURB_HEIGHT, e),
                       v3(LAND_MAX, CURB_HEIGHT, s), v3(1.0f, 0.0f, 0.0f), MODE_LIT, quay);
        const float t = 0.5f;
        mb_box(plain_at((s + e) * 0.5f, LAND_MIN),
               v3((s + e) * 0.5f, CURB_HEIGHT, LAND_MIN + t * 0.5f), v3(e - s, SEAWALL_HEIGHT, t),
               0.0f, MODE_LIT, wall, true, false);
        mb_box(plain_at((s + e) * 0.5f, LAND_MAX),
               v3((s + e) * 0.5f, CURB_HEIGHT, LAND_MAX - t * 0.5f), v3(e - s, SEAWALL_HEIGHT, t),
               0.0f, MODE_LIT, wall, true, false);
        mb_box(plain_at(LAND_MIN, (s + e) * 0.5f),
               v3(LAND_MIN + t * 0.5f, CURB_HEIGHT, (s + e) * 0.5f), v3(t, SEAWALL_HEIGHT, e - s),
               0.0f, MODE_LIT, wall, true, false);
        mb_box(plain_at(LAND_MAX, (s + e) * 0.5f),
               v3(LAND_MAX - t * 0.5f, CURB_HEIGHT, (s + e) * 0.5f), v3(t, SEAWALL_HEIGHT, e - s),
               0.0f, MODE_LIT, wall, true, false);
    }

    /* Lane dashes: a yellow center line, broken. */
    const float paint_y = 0.03f;
    for (int line = 0; line <= CITY_BLOCKS; ++line)
    {
        const float fixed = (float)line * BLOCK_PITCH;
        for (int segment = 0; segment < CITY_BLOCKS; ++segment)
        {
            const float start = (float)segment * BLOCK_PITCH + ROAD_HALF_WIDTH + 4.0f;
            const float end = (float)(segment + 1) * BLOCK_PITCH - ROAD_HALF_WIDTH - 4.0f;
            for (float s = start; s + 3.0f <= end; s += 6.0f)
            {
                mb_flat(plain_at(s, fixed), s, fixed - 0.08f, s + 3.0f, fixed + 0.08f, paint_y,
                        MODE_LIT, paint_yellow);
                mb_flat(plain_at(fixed, s), fixed - 0.08f, s, fixed + 0.08f, s + 3.0f, paint_y,
                        MODE_LIT, paint_yellow);
            }
        }
    }

    /* Crosswalks on every arm of every crossing. */
    for (int j = 0; j < ROAD_NODES; ++j)
    {
        for (int i = 0; i < ROAD_NODES; ++i)
        {
            const float nx = (float)i * BLOCK_PITCH;
            const float nz = (float)j * BLOCK_PITCH;
            mesh_builder_t *const builder = plain_at(nx, nz);
            for (int arm = 0; arm < 4; ++arm)
            {
                const int di = arm == 0 ? 1 : (arm == 1 ? -1 : 0);
                const int dj = arm == 2 ? 1 : (arm == 3 ? -1 : 0);
                if (i + di < 0 || i + di > CITY_BLOCKS || j + dj < 0 || j + dj > CITY_BLOCKS)
                {
                    continue;
                }
                for (int stripe = 0; stripe < 9; ++stripe)
                {
                    const float across = -ROAD_HALF_WIDTH + 0.6f + (float)stripe * 1.25f;
                    const float near = ROAD_HALF_WIDTH + 0.8f;
                    const float far = near + 2.4f;
                    if (di != 0)
                    {
                        const float a = nx + (float)di * near;
                        const float b = nx + (float)di * far;
                        mb_flat(builder, fminf(a, b), nz + across, fmaxf(a, b), nz + across + 0.6f,
                                paint_y, MODE_LIT, paint_white);
                    }
                    else
                    {
                        const float a = nz + (float)dj * near;
                        const float b = nz + (float)dj * far;
                        mb_flat(builder, nx + across, fminf(a, b), nx + across + 0.6f, fmaxf(a, b),
                                paint_y, MODE_LIT, paint_white);
                    }
                }
            }
        }
    }
    (void)city;
}

/* ========================================================================== */
/* Buildings                                                                  */
/* ========================================================================== */

static const Color roof_tiles[4] =
{
    {
        124, 62, 50, 255
    }
    ,
    {
        78, 80, 88, 255
    }
    ,
    {
        104, 74, 56, 255
    }
    ,
    {
        62, 72, 84, 255
    }
    ,
}
;

static void build_pieces(const city_t *const city)
{
    for (int index = 0; index < city->piece_count; ++index)
    {
        const city_piece_t *const piece = &city->pieces[index];
        const float cx = (piece->min.x + piece->max.x) * 0.5f;
        const float cz = (piece->min.z + piece->max.z) * 0.5f;
        const int chunk = chunk_of(cx, cz);
        mesh_builder_t *const plain = &builders[chunk][RENDER_MATERIAL_PLAIN];
        const Color color = piece->color;
        if (piece->facade == FACADE_PLAIN)
        {
            mb_box(plain, v3(cx, piece->min.y, cz),
                   v3(piece->max.x - piece->min.x, piece->max.y - piece->min.y,
                      piece->max.z - piece->min.z),
                   0.0f, MODE_LIT, color, piece->roof == ROOF_FLAT, false);
        }
        else
        {
            const int material = piece->facade == FACADE_OFFICE      ? RENDER_MATERIAL_OFFICE
                                 : piece->facade == FACADE_APARTMENT ? RENDER_MATERIAL_APARTMENT
                                                                     : RENDER_MATERIAL_INDUSTRIAL;
            mb_facade_box(&builders[chunk][material], piece->min, piece->max,
                          (float)piece->uv_offset_u / 8.0f, (float)piece->uv_offset_v / 8.0f, color,
                          false);
            if (piece->roof == ROOF_FLAT)
            {
                const Color gravel =
                {
                    (unsigned char)(80 + color.r / 6),
                                       (unsigned char)(80 + color.g / 6),
                                       (unsigned char)(78 + color.b / 6), 255
                                       }
                                       ;
                mb_flat(plain, piece->min.x, piece->min.z, piece->max.x, piece->max.z, piece->max.y,
                        MODE_LIT, gravel);
            }
        }
        if (piece->roof != ROOF_FLAT)
        {
            const bool along_x = piece->roof == ROOF_GABLE_X;
            const float span =
                along_x ? (piece->max.z - piece->min.z) : (piece->max.x - piece->min.x);
            mb_gable(plain, piece->min, piece->max, span * 0.30f, along_x, roof_tiles[index % 4],
                     shade(color, 0.9f));
        }
        else if (piece->parapet)
        {
            const float t = 0.35f;
            const float h = 0.7f;
            const float y = piece->max.y;
            const float w = piece->max.x - piece->min.x;
            const float d = piece->max.z - piece->min.z;
            const Color rim = shade(color, 0.8f);
            mb_box(plain, v3(cx, y, piece->min.z + t * 0.5f), v3(w, h, t), 0.0f, MODE_LIT, rim,
                   true, false);
            mb_box(plain, v3(cx, y, piece->max.z - t * 0.5f), v3(w, h, t), 0.0f, MODE_LIT, rim,
                   true, false);
            mb_box(plain, v3(piece->min.x + t * 0.5f, y, cz), v3(t, h, d - 2.0f * t), 0.0f,
                   MODE_LIT, rim, true, false);
            mb_box(plain, v3(piece->max.x - t * 0.5f, y, cz), v3(t, h, d - 2.0f * t), 0.0f,
                   MODE_LIT, rim, true, false);
        }
    }
}

/* ========================================================================== */
/* Props                                                                      */
/* ========================================================================== */

static Vector3 offset(const Vector3 base, const float yaw, const float right, const float up,
                      const float forward)
{
    /* Local +x maps through the yaw rotation like mb_box's corners. */
    const float c = cosf(yaw);
    const float s = sinf(yaw);
    return v3(base.x + right * c + forward * s, base.y + up, base.z - right * s + forward * c);
}

int citymesh_breakable_parts(const city_breakable_t *const item, breakable_part_t *const parts)
{
    memset(parts, 0, sizeof(breakable_part_t) * 4);
    const Vector3 s = item->size;
    if (item->kind == BREAKABLE_LAMP)
    {
        const Color post = item->color;
        parts[0] = (breakable_part_t){ false, v3(0.18f, s.y, 0.18f), v3(0.0f, 0.0f, 0.0f), post,
                                       false };
        parts[1] = (breakable_part_t){ false, v3(0.12f, 0.12f, 1.1f), v3(0.0f, s.y - 0.15f, 0.55f),
                                       post, false };
        parts[2] = (breakable_part_t){ false, v3(0.42f, 0.16f, 0.3f), v3(0.0f, s.y - 0.32f, 1.1f),
                                       CLITERAL(Color){ 255, 236, 196, 255 }, true };
        return 3;
    }
    if (item->kind == BREAKABLE_TRAFFIC_LIGHT)
    {
        parts[0] = (breakable_part_t){ false, v3(0.16f, s.y, 0.16f), v3(0.0f, 0.0f, 0.0f),
                                       item->color, false };
        parts[1] = (breakable_part_t){ false, v3(0.55f, 1.35f, 0.38f), v3(0.0f, 4.65f, 0.0f),
                                       CLITERAL(Color){ 18, 20, 23, 255 }, false };
        return 2;
    }
    parts[0] = (breakable_part_t){ false, v3(0.32f, s.y * 0.5f, 0.32f), v3(0.0f, 0.0f, 0.0f),
                                   CLITERAL(Color){ 92, 66, 46, 255 }, false };
    parts[1] = (breakable_part_t){ true, v3(s.x, s.y * 0.42f, s.x), v3(0.0f, s.y * 0.32f, 0.0f),
                                   item->color, false };
    parts[2] = (breakable_part_t){ true, v3(s.x * 0.66f, s.y * 0.24f, s.x * 0.66f),
                                   v3(0.0f, s.y * 0.72f, 0.0f), shade(item->color, 1.12f), false };
    return 3;
}

void citymesh_build_breakables(game_t *const game, const int chunk)
{
    render_state_t *const render = &game->render;
    render_chunk_t *const target = &render->chunks[chunk];
    if (target->has_breakables)
    {
        UnloadMesh(target->breakables);
        target->has_breakables = false;
    }
    mesh_builder_t builder;
    mb_init(&builder);
    for (int index = 0; index < game->city.breakable_count; ++index)
    {
        const city_breakable_t *const item = &game->city.breakables[index];
        if (game->breakables.items[index].down || chunk_of(item->base.x, item->base.z) != chunk)
        {
            continue;
        }
        breakable_part_t parts[4];
        const int count = citymesh_breakable_parts(item, parts);
        for (int part = 0; part < count; ++part)
        {
            const breakable_part_t *const p = &parts[part];
            const Vector3 at = offset(item->base, item->yaw, p->offset.x, p->offset.y, p->offset.z);
            if (p->cylinder)
            {
                mb_cylinder(&builder, at, p->size.x * 0.5f, p->size.y, part == 1 ? 7 : 6, MODE_LIT,
                            p->color, true);
            }
            else
            {
                mb_box(&builder, at, p->size, item->yaw, p->glow ? MODE_GLOW : MODE_LIT, p->color,
                       true, part != 0);
            }
        }
    }
    if (builder.count > 0)
    {
        target->breakables = mb_upload(&builder);
        target->has_breakables = true;
    }
    mb_free(&builder);
}

static void build_prop(const city_prop_t *const prop)
{
    mesh_builder_t *const b = plain_at(prop->position.x, prop->position.z);
    const Vector3 p = prop->position;
    const Vector3 s = prop->size;
    const float yaw = prop->yaw;
    const Color color = prop->color;
    switch (prop->type)
    {
    case PROP_LAMP:
        break;   /* lamp posts and trees are drawn from city->breakables */
    case PROP_TREE:
    {
        mb_box(b, p, v3(0.32f, s.y * 0.5f, 0.32f), yaw, MODE_LIT,
               CLITERAL(Color)
               {
                   92, 66, 46, 255
               }
               , false, false);
        mb_cylinder(b, v3(p.x, p.y + s.y * 0.32f, p.z), s.x * 0.5f, s.y * 0.42f, 7, MODE_LIT, color,
                    true);
        mb_cylinder(b, v3(p.x, p.y + s.y * 0.72f, p.z), s.x * 0.33f, s.y * 0.24f, 6, MODE_LIT,
                    shade(color, 1.12f), true);
        break;
    }
    case PROP_BENCH:
    {
        mb_box(b, offset(p, yaw, 0.0f, 0.4f, 0.0f), v3(s.x, 0.08f, 0.45f), yaw, MODE_LIT, color,
               true, true);
        mb_box(b, offset(p, yaw, 0.0f, 0.48f, -0.22f), v3(s.x, 0.42f, 0.07f), yaw, MODE_LIT, color,
               true, false);
        mb_box(b, offset(p, yaw, -s.x * 0.4f, 0.0f, 0.0f), v3(0.08f, 0.4f, 0.4f), yaw, MODE_LIT,
               CLITERAL(Color)
               {
                   60, 60, 64, 255
               }
               , false, false);
        mb_box(b, offset(p, yaw, s.x * 0.4f, 0.0f, 0.0f), v3(0.08f, 0.4f, 0.4f), yaw, MODE_LIT,
               CLITERAL(Color)
               {
                   60, 60, 64, 255
               }
               , false, false);
        break;
    }
    case PROP_CRATE:
        mb_box(b, p, s, yaw, MODE_LIT, color, true, false);
        mb_box(b, offset(p, yaw, 0.0f, s.y * 0.45f, 0.0f), v3(s.x + 0.04f, 0.1f, s.z + 0.04f), yaw,
               MODE_LIT, shade(color, 0.7f), true, true);
        break;
    case PROP_BARRIER:
        mb_box(b, p, v3(s.x, s.y * 0.35f, s.z), yaw, MODE_LIT, color, true, false);
        mb_box(b, offset(p, yaw, 0.0f, s.y * 0.35f, 0.0f), v3(s.x, s.y * 0.65f, s.z * 0.45f), yaw,
               MODE_LIT, color, true, false);
        break;
    case PROP_BARREL:
        mb_cylinder(b, p, s.x * 0.5f, s.y, 10, MODE_LIT, color, true);
        mb_cylinder(b, v3(p.x, p.y + s.y * 0.3f, p.z), s.x * 0.52f, 0.06f, 10, MODE_LIT,
                    shade(color, 0.7f), false);
        mb_cylinder(b, v3(p.x, p.y + s.y * 0.7f, p.z), s.x * 0.52f, 0.06f, 10, MODE_LIT,
                    shade(color, 0.7f), false);
        break;
    case PROP_CONTAINER:
    {
        mb_box(b, p, s, yaw, MODE_LIT, color, true, false);
        /* Ribs along the sides and the doors at one end. */
        for (int rib = -2; rib <= 2; ++rib)
        {
            mb_box(b, offset(p, yaw, (float)rib * s.x * 0.2f, 0.05f, 0.0f),
                   v3(0.12f, s.y - 0.1f, s.z + 0.06f), yaw, MODE_LIT, shade(color, 0.82f), false,
                   false);
        }
        mb_box(b, offset(p, yaw, s.x * 0.5f, 0.1f, 0.0f), v3(0.06f, s.y - 0.2f, s.z - 0.2f), yaw,
               MODE_LIT, shade(color, 0.7f), false, false);
        break;
    }
    case PROP_CRANE:
    {
        const Color frame = color;
        const float hx = s.x * 0.5f - 0.5f;
        const float hz = s.z * 0.5f;
        for (int i = -1; i <= 1; i += 2)
        {
            for (int j = -1; j <= 1; j += 2)
            {
                mb_box(b, v3(p.x + hx * (float)i, p.y, p.z + hz * (float)j), v3(1.0f, s.y, 1.0f),
                       0.0f, MODE_LIT, frame, false, false);
            }
            mb_box(b, v3(p.x, p.y + s.y - 1.2f, p.z + hz * (float)i), v3(s.x, 1.2f, 1.0f), 0.0f,
                   MODE_LIT, frame, true, true);
            mb_box(b, v3(p.x + hx * (float)i, p.y + s.y - 1.2f, p.z), v3(1.0f, 1.2f, s.z), 0.0f,
                   MODE_LIT, frame, true, true);
        }
        mb_box(b, v3(p.x, p.y + s.y - 3.6f, p.z + hz * 0.3f), v3(3.0f, 2.4f, s.z * 0.2f), 0.0f,
               MODE_LIT, CLITERAL(Color)
               {
                   220, 220, 214, 255
               }
               , true, true);
        mb_box(b, v3(p.x - hx, p.y + s.y, p.z - hz), v3(0.3f, 0.3f, 0.3f), 0.0f, MODE_GLOW,
               CLITERAL(Color)
               {
                   255, 60, 40, 255
               }
               , true, false);
        break;
    }
    case PROP_STACK:
        mb_cylinder(b, p, s.x * 0.5f, s.y, 10, MODE_LIT, color, false);
        mb_cylinder(b, v3(p.x, p.y + s.y * 0.80f, p.z), s.x * 0.52f, 1.3f, 10, MODE_LIT,
                    CLITERAL(Color)
                    {
                        220, 220, 214, 255
                    }
                    , false);
        mb_cylinder(b, v3(p.x, p.y + s.y * 0.90f, p.z), s.x * 0.52f, 1.3f, 10, MODE_LIT,
                    CLITERAL(Color)
                    {
                        190, 50, 40, 255
                    }
                    , false);
        mb_cylinder(b, v3(p.x, p.y + s.y - 0.2f, p.z), s.x * 0.55f, 0.4f, 10, MODE_LIT,
                    CLITERAL(Color)
                    {
                        50, 46, 44, 255
                    }
                    , true);
        mb_box(b, v3(p.x, p.y + s.y + 0.2f, p.z), v3(0.3f, 0.3f, 0.3f), 0.0f, MODE_GLOW,
               CLITERAL(Color)
               {
                   255, 60, 40, 255
               }
               , true, false);
        break;
    case PROP_TANK:
        mb_cylinder(b, p, s.x * 0.5f, s.y, 14, MODE_LIT, color, true);
        mb_cylinder(b, v3(p.x, p.y + s.y, p.z), s.x * 0.3f, 0.6f, 10, MODE_LIT, shade(color, 0.85f),
                    true);
        break;
    case PROP_FOUNTAIN:
        mb_cylinder(b, p, s.x * 0.5f, s.y, 14, MODE_LIT, color, false);
        mb_cylinder(b, v3(p.x, p.y + s.y * 0.7f, p.z), s.x * 0.5f - 0.25f, 0.01f, 14, MODE_WATER,
                    CLITERAL(Color)
                    {
                        60, 110, 130, 255
                    }
                    , true);
        mb_cylinder(b, p, 0.35f, s.y + 1.2f, 8, MODE_LIT, color, true);
        mb_cylinder(b, v3(p.x, p.y + s.y + 1.2f, p.z), 0.9f, 0.15f, 10, MODE_LIT, color, true);
        break;
    case PROP_PLANTER:
        mb_box(b, p, s, yaw, MODE_LIT, color, true, false);
        mb_box(b, offset(p, yaw, 0.0f, s.y, 0.0f), v3(s.x - 0.3f, 0.4f, s.z - 0.3f), yaw, MODE_LIT,
               CLITERAL(Color)
               {
                   66, 110, 58, 255
               }
               , true, false);
        break;
    case PROP_FENCE:
    {
        const int posts = (int)(s.x / 2.5f) + 1;
        for (int post = 0; post <= posts; ++post)
        {
            const float along = -s.x * 0.5f + s.x * (float)post / (float)posts;
            mb_box(b, offset(p, yaw, along, 0.0f, 0.0f), v3(0.08f, s.y, 0.08f), yaw, MODE_LIT,
                   color, true, false);
        }
        mb_box(b, offset(p, yaw, 0.0f, s.y - 0.06f, 0.0f), v3(s.x, 0.06f, 0.06f), yaw, MODE_LIT,
               color, true, true);
        /* Chain link panel, visible from both sides. */
        const Vector3 a = offset(p, yaw, -s.x * 0.5f, 0.05f, 0.0f);
        const Vector3 c = offset(p, yaw, s.x * 0.5f, 0.05f, 0.0f);
        const Vector3 d = offset(p, yaw, s.x * 0.5f, s.y - 0.06f, 0.0f);
        const Vector3 e = offset(p, yaw, -s.x * 0.5f, s.y - 0.06f, 0.0f);
        const Vector3 normal = offset(v3(0.0f, 0.0f, 0.0f), yaw, 0.0f, 0.0f, 1.0f);
        const Vector3 back =
        {
            -normal.x, 0.0f, -normal.z
        }
        ;
        const Vector2 uv0 =
        {
            0.0f, 0.0f
        }
        ;
        const Vector2 uv1 =
        {
            s.x, 0.0f
        }
        ;
        const Vector2 uv2 =
        {
            s.x, s.y
        }
        ;
        const Vector2 uv3 =
        {
            0.0f, s.y
        }
        ;
        mb_quad(b, a, c, d, e, normal, uv0, uv1, uv2, uv3, MODE_CHAINLINK, color);
        mb_quad(b, a, c, d, e, back, uv0, uv1, uv2, uv3, MODE_CHAINLINK, shade(color, 0.9f));
        break;
    }
    case PROP_AC_UNIT:
        mb_box(b, p, s, yaw, MODE_LIT, color, true, false);
        mb_cylinder(b, v3(p.x, p.y + s.y, p.z), fminf(s.x, s.z) * 0.35f, 0.05f, 10, MODE_LIT,
                    CLITERAL(Color)
                    {
                        50, 52, 54, 255
                    }
                    , true);
        break;
    case PROP_WATER_TOWER:
    {
        const float r = s.x * 0.5f;
        for (int leg = 0; leg < 4; ++leg)
        {
            const float a = (float)leg * PI * 0.5f + PI * 0.25f;
            mb_box(b, v3(p.x + cosf(a) * r * 0.8f, p.y, p.z + sinf(a) * r * 0.8f),
                   v3(0.15f, 2.2f, 0.15f), 0.0f, MODE_LIT, CLITERAL(Color)
                   {
                       60, 56, 52, 255
                   }
                   ,
                   false, false);
        }
        mb_cylinder(b, v3(p.x, p.y + 2.2f, p.z), r, s.y - 3.0f, 10, MODE_LIT, color, false);
        mb_cylinder(b, v3(p.x, p.y + s.y - 0.8f, p.z), r * 1.05f, 0.2f, 10, MODE_LIT,
                    shade(color, 0.7f), true);
        mb_cylinder(b, v3(p.x, p.y + s.y - 0.6f, p.z), r * 0.6f, 0.6f, 8, MODE_LIT,
                    shade(color, 0.7f), true);
        break;
    }
    case PROP_ANTENNA:
        mb_box(b, p, s, 0.0f, MODE_LIT, color, true, false);
        mb_box(b, v3(p.x, p.y + s.y, p.z), v3(0.4f, 0.4f, 0.4f), 0.0f, MODE_GLOW,
               CLITERAL(Color)
               {
                   255, 40, 30, 255
               }
               , true, true);
        break;
    case PROP_SIGN:
        mb_box(b, offset(p, yaw, 0.0f, -s.y * 0.5f - 0.1f, -0.1f),
               v3(s.x + 0.25f, s.y + 0.2f, 0.18f), yaw, MODE_LIT,
               CLITERAL(Color)
               {
                   34, 30, 30, 255
               }
               , true, true);
        mb_box(b, offset(p, yaw, 0.0f, -s.y * 0.5f, 0.02f), v3(s.x, s.y, 0.12f), yaw, MODE_GLOW,
               color, true, true);
        break;
    case PROP_BANNER:
        mb_box(b, p, v3(0.1f, s.y, 0.1f), 0.0f, MODE_LIT, CLITERAL(Color)
        {
            50, 50, 54, 255
        }
        , true,
               false);
        mb_box(b, offset(p, yaw, s.x * 0.5f, s.y - 1.3f, 0.0f), v3(s.x, 1.1f, 0.05f), yaw, MODE_LIT,
               color, true, true);
        break;
    case PROP_DUMPSTER:
        mb_box(b, p, s, yaw, MODE_LIT, color, false, false);
        mb_box(b, offset(p, yaw, 0.0f, s.y, 0.0f), v3(s.x + 0.06f, 0.08f, s.z + 0.06f), yaw,
               MODE_LIT, shade(color, 0.75f), true, true);
        break;
    case PROP_BOLLARD:
    case PROP_HEDGE:
        mb_box(b, p, s, yaw, MODE_LIT, color, true, false);
        break;
    case PROP_AWNING:
        mb_box(b, p, s, yaw, MODE_LIT, color, true, true);
        break;
    case PROP_PATH:
    case PROP_GRASS:
    case PROP_STRIPE:
    {
        const float lift =
            prop->type == PROP_GRASS ? 0.015f : (prop->type == PROP_PATH ? 0.03f : 0.05f);
        mb_flat(b, p.x - s.x * 0.5f, p.z - s.z * 0.5f, p.x + s.x * 0.5f, p.z + s.z * 0.5f,
                CURB_HEIGHT + 0.015f + lift, MODE_LIT, color);
        break;
    }
    default:
        mb_box(b, p, s, yaw, MODE_LIT, color, true, false);
        break;
    }
}

/* ========================================================================== */
/* Entry points                                                               */
/* ========================================================================== */

void citymesh_build(game_t *const game)
{
    render_state_t *const render = &game->render;
    const city_t *const city = &game->city;
    for (int chunk = 0; chunk < CHUNK_COUNT; ++chunk)
    {
        for (int material = 0; material < RENDER_MATERIAL_COUNT; ++material)
        {
            mb_init(&builders[chunk][material]);
        }
    }

    build_ground(city);
    build_pieces(city);
    for (int index = 0; index < city->prop_count; ++index)
    {
        build_prop(&city->props[index]);
    }

    int vertices = 0;
    for (int chunk = 0; chunk < CHUNK_COUNT; ++chunk)
    {
        render_chunk_t *const target = &render->chunks[chunk];
        const int cx = chunk % RENDER_CHUNKS;
        const int cz = chunk / RENDER_CHUNKS;
        target->center = v3(RENDER_CHUNK_ORIGIN + ((float)cx + 0.5f) * RENDER_CHUNK_SIZE, 20.0f,
                            RENDER_CHUNK_ORIGIN + ((float)cz + 0.5f) * RENDER_CHUNK_SIZE);
        target->radius = RENDER_CHUNK_SIZE * 0.75f + 60.0f;
        for (int material = 0; material < RENDER_MATERIAL_COUNT; ++material)
        {
            mesh_builder_t *const builder = &builders[chunk][material];
            target->has[material] = builder->count > 0;
            if (builder->count > 0)
            {
                vertices += builder->count;
                target->meshes[material] = mb_upload(builder);
            }
            mb_free(builder);
        }
        citymesh_build_breakables(game, chunk);
    }

    /* The harbor: one big sheet past the fog. */
    mesh_builder_t water;
    mb_init(&water);
    const float reach = 900.0f;
    for (int tz = 0; tz < 6; ++tz)
    {
        for (int tx = 0; tx < 6; ++tx)
        {
            const float x0 = -reach + (float)tx * (CITY_SIZE + 2.0f * reach) / 6.0f;
            const float x1 = -reach + (float)(tx + 1) * (CITY_SIZE + 2.0f * reach) / 6.0f;
            const float z0 = -reach + (float)tz * (CITY_SIZE + 2.0f * reach) / 6.0f;
            const float z1 = -reach + (float)(tz + 1) * (CITY_SIZE + 2.0f * reach) / 6.0f;
            mb_flat(&water, x0, z0, x1, z1, WATER_LEVEL, MODE_WATER,
                    CLITERAL(Color)
                    {
                        36, 74, 96, 255
                    }
                    );
        }
    }
    render->water = mb_upload(&water);
    mb_free(&water);
    TraceLog(LOG_INFO, "CITYMESH: %d static vertices", vertices);
}

void citymesh_free(render_state_t *const render)
{
    for (int chunk = 0; chunk < CHUNK_COUNT; ++chunk)
    {
        for (int material = 0; material < RENDER_MATERIAL_COUNT; ++material)
        {
            if (render->chunks[chunk].has[material])
            {
                UnloadMesh(render->chunks[chunk].meshes[material]);
                render->chunks[chunk].has[material] = false;
            }
        }
        if (render->chunks[chunk].has_breakables)
        {
            UnloadMesh(render->chunks[chunk].breakables);
            render->chunks[chunk].has_breakables = false;
        }
    }
    UnloadMesh(render->water);
    for (int material = 1; material < RENDER_MATERIAL_COUNT; ++material)
    {
        UnloadTexture(render->facades[material]);
    }
    UnloadTexture(render->glow);
    UnloadTexture(render->smoke);
}
