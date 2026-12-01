/*
 * meshbuild.h
 * ----------------------------------------------------------------------------
 * A growable triangle list that knows how to add boxes, quads, prisms and
 * gable roofs, then hands the result to the GPU as a raylib Mesh.
 *
 * Every vertex carries position, normal, uv, color and a material mode in
 * the second uv set (see shaders.h), so one mesh can mix lit concrete,
 * glowing signs and chain link fences.  Faces are wound counter clockwise
 * seen from the front (raylib culls back faces); mb_quad fixes the winding
 * itself from the normal it is given, so callers can list corners in any
 * rotational order.
 *
 * Rotations about Y follow config.h's yaw convention.
 * ----------------------------------------------------------------------------
 */

#ifndef MESHBUILD_H
#define MESHBUILD_H

#include <stdbool.h>

#include "raylib.h"

/* Material modes (second uv x). */
#define MODE_LIT        0.0f
#define MODE_FACADE     1.0f
#define MODE_GLOW       2.0f
#define MODE_WATER      3.0f
#define MODE_CHAINLINK  4.0f
#define MODE_UNLIT      5.0f
#define MODE_ADDITIVE   6.0f

typedef struct mesh_builder_s
{
    float         *positions;
    float         *normals;
    float         *uvs;
    float         *uvs2;
    unsigned char *colors;
    int            count;       /* vertices                                 */
    int            capacity;
} mesh_builder_t;

void mb_init(mesh_builder_t *builder);
void mb_free(mesh_builder_t *builder);

void mb_vertex(mesh_builder_t *builder, Vector3 position, Vector3 normal, Vector2 uv, float mode,
               Color color);

/* Four corners in order around the quad; winding follows `normal`. */
void mb_quad(mesh_builder_t *builder, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 normal,
             Vector2 uv_a, Vector2 uv_b, Vector2 uv_c, Vector2 uv_d, float mode, Color color);

/* Same, with 0..1 uvs. */
void mb_quad_simple(mesh_builder_t *builder, Vector3 a, Vector3 b, Vector3 c, Vector3 d,
                    Vector3 normal, float mode, Color color);

void mb_triangle(mesh_builder_t *builder, Vector3 a, Vector3 b, Vector3 c, Vector3 normal,
                 float mode, Color color);

/* A box whose base center is `base`, rotated by `yaw`.  Side faces are
 * shaded slightly differently so edges read without lighting. */
void mb_box(mesh_builder_t *builder, Vector3 base, Vector3 size, float yaw, float mode,
            Color color, bool top, bool bottom);

/* Axis aligned box with facade uvs (meters / window cell) on the walls. */
void mb_facade_box(mesh_builder_t *builder, Vector3 min, Vector3 max, float u_offset,
                   float v_offset, Color color, bool top);

/* A flat horizontal rectangle (top face only) at height y. */
void mb_flat(mesh_builder_t *builder, float x0, float z0, float x1, float z1, float y, float mode,
             Color color);

/* A vertical prism with `sides` faces around a base center. */
void mb_cylinder(mesh_builder_t *builder, Vector3 base, float radius, float height, int sides,
                 float mode, Color color, bool top);

/* A gable roof over a rectangle; the ridge runs along X when `along_x`. */
void mb_gable(mesh_builder_t *builder, Vector3 min, Vector3 max, float rise, bool along_x,
              Color roof, Color walls);

/* Copies the data into a raylib Mesh and uploads it.  The builder is left
 * empty and reusable. */
Mesh mb_upload(mesh_builder_t *builder);

#endif /* MESHBUILD_H */
