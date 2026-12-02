/*
 * meshbuild.c
 * ----------------------------------------------------------------------------
 * Triangle list builder (see meshbuild.h).
 * ----------------------------------------------------------------------------
 */

#include "meshbuild.h"

#include <math.h>
#include <string.h>

#include "config.h"

void mb_init(mesh_builder_t *const builder)
{
    memset(builder, 0, sizeof(*builder));
}

void mb_free(mesh_builder_t *const builder)
{
    MemFree(builder->positions);
    MemFree(builder->normals);
    MemFree(builder->uvs);
    MemFree(builder->uvs2);
    MemFree(builder->colors);
    memset(builder, 0, sizeof(*builder));
}

static void grow(mesh_builder_t *const builder, const int needed)
{
    if (builder->count + needed <= builder->capacity)
    {
        return;
    }
    int capacity = builder->capacity > 0 ? builder->capacity : 1024;
    while (capacity < builder->count + needed)
    {
        capacity *= 2;
    }
    builder->positions =
        (float *)MemRealloc(builder->positions, (unsigned int)(capacity * 3 * (int)sizeof(float)));
    builder->normals =
        (float *)MemRealloc(builder->normals, (unsigned int)(capacity * 3 * (int)sizeof(float)));
    builder->uvs =
        (float *)MemRealloc(builder->uvs, (unsigned int)(capacity * 2 * (int)sizeof(float)));
    builder->uvs2 =
        (float *)MemRealloc(builder->uvs2, (unsigned int)(capacity * 2 * (int)sizeof(float)));
    builder->colors = (unsigned char *)MemRealloc(builder->colors, (unsigned int)(capacity * 4));
    builder->capacity = capacity;
}

void mb_vertex(mesh_builder_t *const builder, const Vector3 position, const Vector3 normal,
               const Vector2 uv, const float mode, const Color color)
{
    grow(builder, 1);
    const int index = builder->count++;
    builder->positions[index * 3 + 0] = position.x;
    builder->positions[index * 3 + 1] = position.y;
    builder->positions[index * 3 + 2] = position.z;
    builder->normals[index * 3 + 0] = normal.x;
    builder->normals[index * 3 + 1] = normal.y;
    builder->normals[index * 3 + 2] = normal.z;
    builder->uvs[index * 2 + 0] = uv.x;
    builder->uvs[index * 2 + 1] = uv.y;
    builder->uvs2[index * 2 + 0] = mode;
    builder->uvs2[index * 2 + 1] = 0.0f;
    builder->colors[index * 4 + 0] = color.r;
    builder->colors[index * 4 + 1] = color.g;
    builder->colors[index * 4 + 2] = color.b;
    builder->colors[index * 4 + 3] = color.a;
}

static Vector3 sub(const Vector3 a, const Vector3 b)
{
    return CLITERAL(Vector3)
    {
        a.x - b.x, a.y - b.y, a.z - b.z
    }
    ;
}

static Vector3 cross(const Vector3 a, const Vector3 b)
{
    return CLITERAL(Vector3)
    {
        a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x
    }
    ;
}

static float dot(const Vector3 a, const Vector3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

void mb_triangle(mesh_builder_t *const builder, const Vector3 a, const Vector3 b, const Vector3 c,
                 const Vector3 normal, const float mode, const Color color)
{
    const Vector2 uv =
    {
        0.0f, 0.0f
    }
    ;
    if (dot(cross(sub(b, a), sub(c, a)), normal) >= 0.0f)
    {
        mb_vertex(builder, a, normal, uv, mode, color);
        mb_vertex(builder, b, normal, uv, mode, color);
        mb_vertex(builder, c, normal, uv, mode, color);
    }
    else
    {
        mb_vertex(builder, a, normal, uv, mode, color);
        mb_vertex(builder, c, normal, uv, mode, color);
        mb_vertex(builder, b, normal, uv, mode, color);
    }
}

void mb_quad(mesh_builder_t *const builder, const Vector3 a, const Vector3 b, const Vector3 c,
             const Vector3 d, const Vector3 normal, const Vector2 uv_a, const Vector2 uv_b,
             const Vector2 uv_c, const Vector2 uv_d, const float mode, const Color color)
{
    if (dot(cross(sub(b, a), sub(c, a)), normal) >= 0.0f)
    {
        mb_vertex(builder, a, normal, uv_a, mode, color);
        mb_vertex(builder, b, normal, uv_b, mode, color);
        mb_vertex(builder, c, normal, uv_c, mode, color);
        mb_vertex(builder, a, normal, uv_a, mode, color);
        mb_vertex(builder, c, normal, uv_c, mode, color);
        mb_vertex(builder, d, normal, uv_d, mode, color);
    }
    else
    {
        mb_vertex(builder, a, normal, uv_a, mode, color);
        mb_vertex(builder, c, normal, uv_c, mode, color);
        mb_vertex(builder, b, normal, uv_b, mode, color);
        mb_vertex(builder, a, normal, uv_a, mode, color);
        mb_vertex(builder, d, normal, uv_d, mode, color);
        mb_vertex(builder, c, normal, uv_c, mode, color);
    }
}

void mb_quad_simple(mesh_builder_t *const builder, const Vector3 a, const Vector3 b,
                    const Vector3 c, const Vector3 d, const Vector3 normal, const float mode,
                    const Color color)
{
    mb_quad(builder, a, b, c, d, normal, CLITERAL(Vector2)
    {
        0.0f, 0.0f
    }
    ,
            CLITERAL(Vector2)
            {
                1.0f, 0.0f
            }
            , CLITERAL(Vector2)
            {
                1.0f, 1.0f
            }
            ,
            CLITERAL(Vector2)
            {
                0.0f, 1.0f
            }
            , mode, color);
}

static Color tint(const Color color, const float factor)
{
    return CLITERAL(Color)
    {
        (unsigned char)((float)color.r * factor),
                            (unsigned char)((float)color.g * factor),
                            (unsigned char)((float)color.b * factor), color.a
                            }
                            ;
}

/* Rotates a local XZ offset by yaw (rotation about +Y). */
static Vector3 rotate(const Vector3 local, const float c, const float s)
{
    return CLITERAL(Vector3)
    {
        local.x * c + local.z * s, local.y, -local.x * s + local.z * c
    }
    ;
}

void mb_box(mesh_builder_t *const builder, const Vector3 base, const Vector3 size, const float yaw,
            const float mode, const Color color, const bool top, const bool bottom)
{
    const float c = cosf(yaw);
    const float s = sinf(yaw);
    const float hx = size.x * 0.5f;
    const float hz = size.z * 0.5f;
    Vector3 corners[8];
    for (int index = 0; index < 8; ++index)
    {
        const Vector3 local =
        {
            (index & 1) ? hx : -hx, (index & 2) ? size.y : 0.0f,
                                (index & 4) ? hz : -hz
                                }
                                ;
        const Vector3 rotated = rotate(local, c, s);
        corners[index] =
            CLITERAL(Vector3)
            {
                base.x + rotated.x, base.y + rotated.y, base.z + rotated.z
            }
            ;
    }
    const Vector3 px = rotate(CLITERAL(Vector3)
    {
        1.0f, 0.0f, 0.0f
    }
    , c, s);
    const Vector3 pz = rotate(CLITERAL(Vector3)
    {
        0.0f, 0.0f, 1.0f
    }
    , c, s);
    const Vector3 nx =
    {
        -px.x, 0.0f, -px.z
    }
    ;
    const Vector3 nz =
    {
        -pz.x, 0.0f, -pz.z
    }
    ;
    /* +x face: corners 1,3,7,5 */
    mb_quad_simple(builder, corners[1], corners[3], corners[7], corners[5], px, mode,
                   tint(color, 0.93f));
    mb_quad_simple(builder, corners[0], corners[4], corners[6], corners[2], nx, mode,
                   tint(color, 0.93f));
    mb_quad_simple(builder, corners[4], corners[5], corners[7], corners[6], pz, mode,
                   tint(color, 0.86f));
    mb_quad_simple(builder, corners[0], corners[2], corners[3], corners[1], nz, mode,
                   tint(color, 0.86f));
    if (top)
    {
        mb_quad_simple(builder, corners[2], corners[6], corners[7], corners[3],
                       CLITERAL(Vector3)
                       {
                           0.0f, 1.0f, 0.0f
                       }
                       , mode, color);
    }
    if (bottom)
    {
        mb_quad_simple(builder, corners[0], corners[1], corners[5], corners[4],
                       CLITERAL(Vector3)
                       {
                           0.0f, -1.0f, 0.0f
                       }
                       , mode, tint(color, 0.6f));
    }
}

void mb_facade_box(mesh_builder_t *const builder, const Vector3 min, const Vector3 max,
                   const float u_offset, const float v_offset, const Color color, const bool top)
{
    const float cell_u = 1.0f / (BAY_WIDTH * 8.0f);
    const float cell_v = 1.0f / (FLOOR_HEIGHT * 8.0f);
    const float v0 = v_offset - min.y * cell_v;
    const float v1 = v_offset - max.y * cell_v;
    const float width_x = (max.x - min.x) * cell_u;
    const float width_z = (max.z - min.z) * cell_u;
    /* South (+z) and north (-z) walls. */
    mb_quad(builder, CLITERAL(Vector3)
    {
        min.x, min.y, max.z
    }
    ,
            CLITERAL(Vector3)
            {
                max.x, min.y, max.z
            }
            , CLITERAL(Vector3)
            {
                max.x, max.y, max.z
            }
            ,
            CLITERAL(Vector3)
            {
                min.x, max.y, max.z
            }
            , CLITERAL(Vector3)
            {
                0.0f, 0.0f, 1.0f
            }
            ,
            CLITERAL(Vector2)
            {
                u_offset, v0
            }
            , CLITERAL(Vector2)
            {
                u_offset + width_x, v0
            }
            ,
            CLITERAL(Vector2)
            {
                u_offset + width_x, v1
            }
            , CLITERAL(Vector2)
            {
                u_offset, v1
            }
            ,
            MODE_FACADE, color);
    mb_quad(builder, CLITERAL(Vector3)
    {
        max.x, min.y, min.z
    }
    ,
            CLITERAL(Vector3)
            {
                min.x, min.y, min.z
            }
            , CLITERAL(Vector3)
            {
                min.x, max.y, min.z
            }
            ,
            CLITERAL(Vector3)
            {
                max.x, max.y, min.z
            }
            , CLITERAL(Vector3)
            {
                0.0f, 0.0f, -1.0f
            }
            ,
            CLITERAL(Vector2)
            {
                u_offset, v0
            }
            , CLITERAL(Vector2)
            {
                u_offset + width_x, v0
            }
            ,
            CLITERAL(Vector2)
            {
                u_offset + width_x, v1
            }
            , CLITERAL(Vector2)
            {
                u_offset, v1
            }
            ,
            MODE_FACADE, tint(color, 0.9f));
    /* East (+x) and west (-x) walls. */
    mb_quad(builder, CLITERAL(Vector3)
    {
        max.x, min.y, max.z
    }
    ,
            CLITERAL(Vector3)
            {
                max.x, min.y, min.z
            }
            , CLITERAL(Vector3)
            {
                max.x, max.y, min.z
            }
            ,
            CLITERAL(Vector3)
            {
                max.x, max.y, max.z
            }
            , CLITERAL(Vector3)
            {
                1.0f, 0.0f, 0.0f
            }
            ,
            CLITERAL(Vector2)
            {
                u_offset + 0.5f, v0
            }
            ,
            CLITERAL(Vector2)
            {
                u_offset + 0.5f + width_z, v0
            }
            ,
            CLITERAL(Vector2)
            {
                u_offset + 0.5f + width_z, v1
            }
            ,
            CLITERAL(Vector2)
            {
                u_offset + 0.5f, v1
            }
            , MODE_FACADE, tint(color, 0.95f));
    mb_quad(builder, CLITERAL(Vector3)
    {
        min.x, min.y, min.z
    }
    ,
            CLITERAL(Vector3)
            {
                min.x, min.y, max.z
            }
            , CLITERAL(Vector3)
            {
                min.x, max.y, max.z
            }
            ,
            CLITERAL(Vector3)
            {
                min.x, max.y, min.z
            }
            , CLITERAL(Vector3)
            {
                -1.0f, 0.0f, 0.0f
            }
            ,
            CLITERAL(Vector2)
            {
                u_offset + 0.25f, v0
            }
            ,
            CLITERAL(Vector2)
            {
                u_offset + 0.25f + width_z, v0
            }
            ,
            CLITERAL(Vector2)
            {
                u_offset + 0.25f + width_z, v1
            }
            ,
            CLITERAL(Vector2)
            {
                u_offset + 0.25f, v1
            }
            , MODE_FACADE, tint(color, 0.85f));
    if (top)
    {
        mb_flat(builder, min.x, min.z, max.x, max.z, max.y, MODE_LIT, tint(color, 0.7f));
    }
}

void mb_flat(mesh_builder_t *const builder, const float x0, const float z0, const float x1,
             const float z1, const float y, const float mode, const Color color)
{
    mb_quad(builder, CLITERAL(Vector3)
    {
        x0, y, z0
    }
    , CLITERAL(Vector3)
    {
        x1, y, z0
    }
    ,
            CLITERAL(Vector3)
            {
                x1, y, z1
            }
            , CLITERAL(Vector3)
            {
                x0, y, z1
            }
            ,
            CLITERAL(Vector3)
            {
                0.0f, 1.0f, 0.0f
            }
            , CLITERAL(Vector2)
            {
                x0, z0
            }
            ,
            CLITERAL(Vector2)
            {
                x1, z0
            }
            , CLITERAL(Vector2)
            {
                x1, z1
            }
            , CLITERAL(Vector2)
            {
                x0, z1
            }
            ,
            mode, color);
}

void mb_cylinder(mesh_builder_t *const builder, const Vector3 base, const float radius,
                 const float height, const int sides, const float mode, const Color color,
                 const bool top)
{
    const Vector3 up =
    {
        0.0f, 1.0f, 0.0f
    }
    ;
    const Vector3 center_top =
    {
        base.x, base.y + height, base.z
    }
    ;
    for (int side = 0; side < sides; ++side)
    {
        const float a0 = (float)side / (float)sides * 2.0f * PI;
        const float a1 = (float)(side + 1) / (float)sides * 2.0f * PI;
        const float am = (a0 + a1) * 0.5f;
        const Vector3 p0 =
        {
            base.x + cosf(a0) * radius, base.y, base.z + sinf(a0) * radius
        }
        ;
        const Vector3 p1 =
        {
            base.x + cosf(a1) * radius, base.y, base.z + sinf(a1) * radius
        }
        ;
        const Vector3 q0 =
        {
            p0.x, p0.y + height, p0.z
        }
        ;
        const Vector3 q1 =
        {
            p1.x, p1.y + height, p1.z
        }
        ;
        const Vector3 normal =
        {
            cosf(am), 0.0f, sinf(am)
        }
        ;
        const float shade = 0.85f + 0.15f * (0.5f + 0.5f * sinf(am + 0.6f));
        mb_quad(builder, p0, p1, q1, q0, normal,
                CLITERAL(Vector2)
                {
                    (float)side / (float)sides, 1.0f
                }
                ,
                CLITERAL(Vector2)
                {
                    (float)(side + 1) / (float)sides, 1.0f
                }
                ,
                CLITERAL(Vector2)
                {
                    (float)(side + 1) / (float)sides, 0.0f
                }
                ,
                CLITERAL(Vector2)
                {
                    (float)side / (float)sides, 0.0f
                }
                , mode, tint(color, shade));
        if (top)
        {
            mb_triangle(builder, center_top, q0, q1, up, mode, color);
        }
    }
}

void mb_gable(mesh_builder_t *const builder, const Vector3 min, const Vector3 max, const float rise,
              const bool along_x, const Color roof, const Color walls)
{
    const float y0 = max.y;
    const float y1 = max.y + rise;
    const float overhang = 0.35f;
    if (along_x)
    {
        const float mid = (min.z + max.z) * 0.5f;
        const float depth = (max.z - min.z) * 0.5f + overhang;
        const float drop = rise * overhang / ((max.z - min.z) * 0.5f);
        const Vector3 n_north =
        {
            0.0f, depth, -rise
        }
        ;
        const float ln = sqrtf(n_north.y * n_north.y + n_north.z * n_north.z);
        const Vector3 north =
        {
            0.0f, n_north.y / ln, n_north.z / ln
        }
        ;
        const Vector3 south =
        {
            0.0f, north.y, -north.z
        }
        ;
        const float x0 = min.x - overhang;
        const float x1 = max.x + overhang;
        mb_quad_simple(builder, CLITERAL(Vector3)
        {
            x0, y0 - drop, min.z - overhang
        }
        ,
                       CLITERAL(Vector3)
                       {
                           x1, y0 - drop, min.z - overhang
                       }
                       ,
                       CLITERAL(Vector3)
                       {
                           x1, y1, mid
                       }
                       , CLITERAL(Vector3)
                       {
                           x0, y1, mid
                       }
                       , north,
                       MODE_LIT, roof);
        mb_quad_simple(builder, CLITERAL(Vector3)
        {
            x0, y0 - drop, max.z + overhang
        }
        ,
                       CLITERAL(Vector3)
                       {
                           x1, y0 - drop, max.z + overhang
                       }
                       ,
                       CLITERAL(Vector3)
                       {
                           x1, y1, mid
                       }
                       , CLITERAL(Vector3)
                       {
                           x0, y1, mid
                       }
                       , south,
                       MODE_LIT, tint(roof, 0.85f));
        mb_triangle(builder, CLITERAL(Vector3)
        {
            min.x, y0, min.z
        }
        ,
                    CLITERAL(Vector3)
                    {
                        min.x, y0, max.z
                    }
                    , CLITERAL(Vector3)
                    {
                        min.x, y1, mid
                    }
                    ,
                    CLITERAL(Vector3)
                    {
                        -1.0f, 0.0f, 0.0f
                    }
                    , MODE_LIT, walls);
        mb_triangle(builder, CLITERAL(Vector3)
        {
            max.x, y0, min.z
        }
        ,
                    CLITERAL(Vector3)
                    {
                        max.x, y0, max.z
                    }
                    , CLITERAL(Vector3)
                    {
                        max.x, y1, mid
                    }
                    ,
                    CLITERAL(Vector3)
                    {
                        1.0f, 0.0f, 0.0f
                    }
                    , MODE_LIT, walls);
    }
    else
    {
        const float mid = (min.x + max.x) * 0.5f;
        const float depth = (max.x - min.x) * 0.5f + overhang;
        const float drop = rise * overhang / ((max.x - min.x) * 0.5f);
        const float ln = sqrtf(depth * depth + rise * rise);
        const Vector3 west =
        {
            -rise / ln, depth / ln, 0.0f
        }
        ;
        const Vector3 east =
        {
            rise / ln, depth / ln, 0.0f
        }
        ;
        const float z0 = min.z - overhang;
        const float z1 = max.z + overhang;
        mb_quad_simple(builder, CLITERAL(Vector3)
        {
            min.x - overhang, y0 - drop, z0
        }
        ,
                       CLITERAL(Vector3)
                       {
                           min.x - overhang, y0 - drop, z1
                       }
                       ,
                       CLITERAL(Vector3)
                       {
                           mid, y1, z1
                       }
                       , CLITERAL(Vector3)
                       {
                           mid, y1, z0
                       }
                       , west,
                       MODE_LIT, roof);
        mb_quad_simple(builder, CLITERAL(Vector3)
        {
            max.x + overhang, y0 - drop, z0
        }
        ,
                       CLITERAL(Vector3)
                       {
                           max.x + overhang, y0 - drop, z1
                       }
                       ,
                       CLITERAL(Vector3)
                       {
                           mid, y1, z1
                       }
                       , CLITERAL(Vector3)
                       {
                           mid, y1, z0
                       }
                       , east,
                       MODE_LIT, tint(roof, 0.85f));
        mb_triangle(builder, CLITERAL(Vector3)
        {
            min.x, y0, min.z
        }
        ,
                    CLITERAL(Vector3)
                    {
                        max.x, y0, min.z
                    }
                    , CLITERAL(Vector3)
                    {
                        mid, y1, min.z
                    }
                    ,
                    CLITERAL(Vector3)
                    {
                        0.0f, 0.0f, -1.0f
                    }
                    , MODE_LIT, walls);
        mb_triangle(builder, CLITERAL(Vector3)
        {
            min.x, y0, max.z
        }
        ,
                    CLITERAL(Vector3)
                    {
                        max.x, y0, max.z
                    }
                    , CLITERAL(Vector3)
                    {
                        mid, y1, max.z
                    }
                    ,
                    CLITERAL(Vector3)
                    {
                        0.0f, 0.0f, 1.0f
                    }
                    , MODE_LIT, walls);
    }
}

Mesh mb_upload(mesh_builder_t *const builder)
{
    Mesh mesh;
    memset(&mesh, 0, sizeof(mesh));
    const int count = builder->count;
    mesh.vertexCount = count;
    mesh.triangleCount = count / 3;
    mesh.vertices = (float *)MemAlloc((unsigned int)(count * 3 * (int)sizeof(float)));
    mesh.normals = (float *)MemAlloc((unsigned int)(count * 3 * (int)sizeof(float)));
    mesh.texcoords = (float *)MemAlloc((unsigned int)(count * 2 * (int)sizeof(float)));
    mesh.texcoords2 = (float *)MemAlloc((unsigned int)(count * 2 * (int)sizeof(float)));
    mesh.colors = (unsigned char *)MemAlloc((unsigned int)(count * 4));
    memcpy(mesh.vertices, builder->positions, (size_t)count * 3 * sizeof(float));
    memcpy(mesh.normals, builder->normals, (size_t)count * 3 * sizeof(float));
    memcpy(mesh.texcoords, builder->uvs, (size_t)count * 2 * sizeof(float));
    memcpy(mesh.texcoords2, builder->uvs2, (size_t)count * 2 * sizeof(float));
    memcpy(mesh.colors, builder->colors, (size_t)count * 4);
    UploadMesh(&mesh, false);
    builder->count = 0;
    return mesh;
}
