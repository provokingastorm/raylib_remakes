/*
 * render.c
 * ----------------------------------------------------------------------------
 * Frame drawing: lighting from the clock, sky, city chunks, entities,
 * decals, effects and markers (see render.h).
 * ----------------------------------------------------------------------------
 */

#include "render.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "raymath.h"
#include "rlgl.h"

#include "citymesh.h"
#include "game.h"
#include "hud.h"
#include "interior.h"
#include "breakables.h"
#include "human.h"
#include "meshbuild.h"
#include "mission.h"
#include "models.h"
#include "screens.h"
#include "shaders.h"
#include "roads.h"
#include "traffic.h"
#include "vehicle.h"

#define ENTITY_DRAW_DISTANCE 230.0f
#define LAMP_LIGHT_DISTANCE 120.0f
#define LAMP_SWITCH_SPREAD 0.75f /* lamps switch on across this much of the ramp */
#define LAMP_SWITCH_RAMP 0.12f   /* how long one lamp takes to warm up          */

/* ========================================================================== */
/* Setup                                                                      */
/* ========================================================================== */

static Mesh build_unit_cube(const float mode)
{
    mesh_builder_t builder;
    mb_init(&builder);
    mb_box(&builder, CLITERAL(Vector3)
    {
        0.0f, 0.0f, 0.0f
    }
    , CLITERAL(Vector3)
    {
        1.0f, 1.0f, 1.0f
    }
    ,
           0.0f, mode, WHITE, true, true);
    const Mesh mesh = mb_upload(&builder);
    mb_free(&builder);
    return mesh;
}

static Mesh build_unit_cylinder(void)
{
    mesh_builder_t builder;
    mb_init(&builder);
    const int sides = 12;
    mb_cylinder(&builder, CLITERAL(Vector3)
    {
        0.0f, 0.0f, 0.0f
    }
    , 0.5f, 1.0f, sides, MODE_LIT, WHITE,
                true);
    for (int side = 0; side < sides; ++side)
    {
        const float a0 = (float)side / (float)sides * 2.0f * PI;
        const float a1 = (float)(side + 1) / (float)sides * 2.0f * PI;
        mb_triangle(&builder, CLITERAL(Vector3)
        {
            0.0f, 0.0f, 0.0f
        }
        ,
                    CLITERAL(Vector3)
                    {
                        cosf(a0) * 0.5f, 0.0f, sinf(a0) * 0.5f
                    }
                    ,
                    CLITERAL(Vector3)
                    {
                        cosf(a1) * 0.5f, 0.0f, sinf(a1) * 0.5f
                    }
                    ,
                    CLITERAL(Vector3)
                    {
                        0.0f, -1.0f, 0.0f
                    }
                    , MODE_LIT, WHITE);
    }
    const Mesh mesh = mb_upload(&builder);
    mb_free(&builder);
    return mesh;
}

static Mesh build_unit_quad(const float mode)
{
    mesh_builder_t builder;
    mb_init(&builder);
    mb_quad(&builder, CLITERAL(Vector3)
    {
        -0.5f, 0.0f, -0.5f
    }
    ,
            CLITERAL(Vector3)
            {
                0.5f, 0.0f, -0.5f
            }
            , CLITERAL(Vector3)
            {
                0.5f, 0.0f, 0.5f
            }
            ,
            CLITERAL(Vector3)
            {
                -0.5f, 0.0f, 0.5f
            }
            , CLITERAL(Vector3)
            {
                0.0f, 1.0f, 0.0f
            }
            ,
            CLITERAL(Vector2)
            {
                0.0f, 0.0f
            }
            , CLITERAL(Vector2)
            {
                1.0f, 0.0f
            }
            ,
            CLITERAL(Vector2)
            {
                1.0f, 1.0f
            }
            , CLITERAL(Vector2)
            {
                0.0f, 1.0f
            }
            , mode, WHITE);
    const Mesh mesh = mb_upload(&builder);
    mb_free(&builder);
    return mesh;
}

void render_init(game_t *const game)
{
    render_state_t *const render = &game->render;
    memset(render, 0, sizeof(*render));
    if (game->headless)
    {
        return;
    }
    rlSetClipPlanes(CLIP_NEAR, CLIP_FAR);

    render->world = LoadShaderFromMemory(shader_world_vs, shader_world_fs);
    render->loc_sun_dir = GetShaderLocation(render->world, "sunDir");
    render->loc_sun_color = GetShaderLocation(render->world, "sunColor");
    render->loc_ambient_sky = GetShaderLocation(render->world, "ambientSky");
    render->loc_ambient_ground = GetShaderLocation(render->world, "ambientGround");
    render->loc_fog_color = GetShaderLocation(render->world, "fogColor");
    render->loc_fog_range = GetShaderLocation(render->world, "fogRange");
    render->loc_view_pos = GetShaderLocation(render->world, "viewPos");
    render->loc_night = GetShaderLocation(render->world, "night");
    render->loc_lights = GetShaderLocation(render->world, "lights");
    render->loc_time = GetShaderLocation(render->world, "time");

    render->sky = LoadShaderFromMemory(shader_sky_vs, shader_sky_fs);
    render->loc_sky_resolution = GetShaderLocation(render->sky, "resolution");
    render->loc_sky_forward = GetShaderLocation(render->sky, "camForward");
    render->loc_sky_right = GetShaderLocation(render->sky, "camRight");
    render->loc_sky_up = GetShaderLocation(render->sky, "camUp");
    render->loc_sky_tan = GetShaderLocation(render->sky, "tanHalf");
    render->loc_sky_sun = GetShaderLocation(render->sky, "sunDir");
    render->loc_sky_top = GetShaderLocation(render->sky, "skyTop");
    render->loc_sky_horizon = GetShaderLocation(render->sky, "skyHorizon");
    render->loc_sky_sun_color = GetShaderLocation(render->sky, "sunColor");
    render->loc_sky_night = GetShaderLocation(render->sky, "night");
    render->loc_sky_dusk = GetShaderLocation(render->sky, "dusk");
    render->loc_sky_time = GetShaderLocation(render->sky, "time");

    citymesh_make_textures(render);
    for (int material = 0; material < RENDER_MATERIAL_COUNT; ++material)
    {
        render->materials[material] = LoadMaterialDefault();
        render->materials[material].shader = render->world;
        if (material != RENDER_MATERIAL_PLAIN)
        {
            render->materials[material].maps[MATERIAL_MAP_DIFFUSE].texture =
                render->facades[material];
        }
    }
    render->decal_material = LoadMaterialDefault();
    render->decal_material.shader = render->world;
    render->decal_material.maps[MATERIAL_MAP_DIFFUSE].texture = render->glow;

    render->unit_cube = build_unit_cube(MODE_LIT);
    render->unit_cube_glow = build_unit_cube(MODE_GLOW);
    render->unit_cylinder = build_unit_cylinder();
    render->unit_quad = build_unit_quad(MODE_UNLIT);
    render->unit_quad_additive = build_unit_quad(MODE_ADDITIVE);
    citymesh_build(game);
    interior_build_meshes(game);
    render->ready = true;
}

void render_shutdown(game_t *const game)
{
    render_state_t *const render = &game->render;
    if (!render->ready)
    {
        return;
    }
    citymesh_free(render);
    interior_free_meshes(game);
    UnloadMesh(render->unit_cube);
    UnloadMesh(render->unit_cube_glow);
    UnloadMesh(render->unit_cylinder);
    UnloadMesh(render->unit_quad);
    UnloadMesh(render->unit_quad_additive);
    for (int material = 0; material < RENDER_MATERIAL_COUNT; ++material)
    {
        /* The shader and textures are shared and unloaded separately. */
        render->materials[material].shader.id = 0;
        render->materials[material].maps[MATERIAL_MAP_DIFFUSE].texture.id = 0;
        RL_FREE(render->materials[material].maps);
    }
    RL_FREE(render->decal_material.maps);
    UnloadShader(render->world);
    UnloadShader(render->sky);
    render->ready = false;
}

/* ========================================================================== */
/* Helpers                                                                    */
/* ========================================================================== */

float render_ui_scale(void)
{
    return (float)GetScreenHeight() / UI_HEIGHT;
}

float render_ui_width(void)
{
    return (float)GetScreenWidth() / render_ui_scale();
}

bool render_world_to_ui(const game_t *const game, const Vector3 point, Vector2 *const out_ui)
{
    const camera_state_t *const camera = &game->camera;
    const Vector3 to =
    {
        point.x - camera->view.position.x, point.y - camera->view.position.y,
                         point.z - camera->view.position.z
                         }
                         ;
    if (to.x * camera->forward.x + to.y * camera->forward.y + to.z * camera->forward.z < 0.3f)
    {
        return false;
    }
    const Vector2 screen = GetWorldToScreen(point, camera->view);
    const float scale = render_ui_scale();
    out_ui->x = screen.x / scale;
    out_ui->y = screen.y / scale;
    return true;
}

void render_draw_mesh(const game_t *const game, const Mesh mesh, const Matrix transform,
                      const Color color)
{
    Material material = game->render.materials[RENDER_MATERIAL_PLAIN];
    material.maps[MATERIAL_MAP_DIFFUSE].color = color;
    DrawMesh(mesh, material, transform);
}

static Vector3 mix3(const Vector3 a, const Vector3 b, const float t)
{
    return CLITERAL(Vector3)
    {
        a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t
    }
    ;
}

static float smooth(const float edge0, const float edge1, const float x)
{
    float t = (x - edge0) / (edge1 - edge0);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

/* ========================================================================== */
/* Lighting                                                                   */
/* ========================================================================== */

static void compute_lighting(game_t *const game)
{
    render_state_t *const render = &game->render;
    const float angle = (game->clock_hours - 6.0f) / 24.0f * 2.0f * PI;
    const float elevation = sinf(angle);
    const Vector3 sun =
        Vector3Normalize(CLITERAL(Vector3)
        {
            cosf(angle) * 0.75f, elevation, 0.45f
        }
        );
    const float night = smooth(0.12f, -0.14f, elevation);
    const float dusk = expf(-(elevation - 0.04f) * (elevation - 0.04f) / 0.018f) * (1.0f - night);

    const Vector3 day_top =
    {
        0.28f, 0.52f, 0.84f
    }
    ;
    const Vector3 day_horizon =
    {
        0.70f, 0.80f, 0.90f
    }
    ;
    const Vector3 dusk_top =
    {
        0.26f, 0.28f, 0.52f
    }
    ;
    const Vector3 dusk_horizon =
    {
        0.96f, 0.58f, 0.36f
    }
    ;
    const Vector3 night_top =
    {
        0.02f, 0.03f, 0.08f
    }
    ;
    const Vector3 night_horizon =
    {
        0.09f, 0.11f, 0.19f
    }
    ;

    Vector3 top = mix3(day_top, night_top, night);
    Vector3 horizon = mix3(day_horizon, night_horizon, night);
    top = mix3(top, dusk_top, dusk);
    horizon = mix3(horizon, dusk_horizon, dusk);

    Vector3 sun_color = mix3(CLITERAL(Vector3)
    {
        1.0f, 0.95f, 0.86f
    }
    ,
                             CLITERAL(Vector3)
                             {
                                 0.22f, 0.27f, 0.42f
                             }
                             , night);
    sun_color = mix3(sun_color, CLITERAL(Vector3)
    {
        1.0f, 0.62f, 0.38f
    }
    , dusk * 0.8f);
    /* At night the light comes from the moon, opposite the sun. */
    const Vector3 light_dir =
        night > 0.5f ? Vector3Normalize(CLITERAL(Vector3)
        {
            -sun.x, fmaxf(0.35f, -sun.y), -0.3f
        }
        )
                     : CLITERAL(Vector3)
                     {
                         sun.x, fmaxf(0.06f, sun.y), sun.z
                     }
                     ;

    /* 1 in full day or full night, 0 at the swap from sun to moon. */
    const float handover = smooth(0.0f, 0.6f, fabsf(1.0f - 2.0f * night));
    render->sun_dir = light_dir;
    render->sun_color = Vector3Scale(sun_color, handover);
    render->sky_top = top;
    render->sky_horizon = horizon;
    render->ambient_sky = mix3(mix3(CLITERAL(Vector3)
    {
        0.46f, 0.52f, 0.62f
    }
    ,
                                    CLITERAL(Vector3)
                                    {
                                        0.16f, 0.18f, 0.29f
                                    }
                                    , night),
                               CLITERAL(Vector3)
                               {
                                   0.46f, 0.38f, 0.44f
                               }
                               , dusk * 0.6f);
    render->ambient_ground = mix3(CLITERAL(Vector3)
    {
        0.30f, 0.28f, 0.26f
    }
    ,
                                  CLITERAL(Vector3)
                                  {
                                      0.09f, 0.09f, 0.13f
                                  }
                                  , night);
    render->night = night;
    render->lights = smooth(0.30f, -0.02f, elevation);
    render->dusk = dusk;
    render->fog_near = 70.0f + (1.0f - night) * 40.0f;
    render->fog_far = 360.0f + (1.0f - night) * 220.0f;

    /* Indoors: the room's own lights, whatever the hour. */
    if (interior_at(&game->city, game->camera.view.position) >= 0)
    {
        render->sun_dir = Vector3Normalize(CLITERAL(Vector3){ 0.35f, 1.0f, 0.25f });
        render->sun_color = CLITERAL(Vector3){ 0.55f, 0.50f, 0.44f };
        render->ambient_sky = CLITERAL(Vector3){ 0.50f, 0.48f, 0.46f };
        render->ambient_ground = CLITERAL(Vector3){ 0.32f, 0.29f, 0.26f };
        render->night = 0.7f;   /* lamps and screens glow */
        render->lights = 1.0f;
        render->dusk = 0.0f;
        render->fog_near = 200.0f;
        render->fog_far = 400.0f;
    }

    const Shader shader = render->world;
    const Vector3 eye = game->camera.view.position;
    const float fog_range[2] =
    {
        render->fog_near, render->fog_far
    }
    ;
    const float time = (float)game->time;
    SetShaderValue(shader, render->loc_sun_dir, &render->sun_dir, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, render->loc_sun_color, &render->sun_color, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, render->loc_ambient_sky, &render->ambient_sky, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, render->loc_ambient_ground, &render->ambient_ground,
                   SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, render->loc_fog_color, &render->sky_horizon, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, render->loc_fog_range, fog_range, SHADER_UNIFORM_VEC2);
    SetShaderValue(shader, render->loc_view_pos, &eye, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, render->loc_night, &render->night, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, render->loc_lights, &render->lights, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader, render->loc_time, &time, SHADER_UNIFORM_FLOAT);
    (void)sun;
}

/* ========================================================================== */
/* Sky                                                                        */
/* ========================================================================== */

static void draw_sky(game_t *const game)
{
    render_state_t *const render = &game->render;
    const camera_state_t *const camera = &game->camera;
    const Vector3 forward = camera->forward;
    Vector3 right = Vector3CrossProduct(forward, CLITERAL(Vector3)
    {
        0.0f, 1.0f, 0.0f
    }
    );
    right = Vector3Normalize(right);
    const Vector3 up = Vector3CrossProduct(right, forward);
    const float width = (float)GetScreenWidth();
    const float height = (float)GetScreenHeight();
    const float tan_y = tanf(camera->view.fovy * 0.5f * DEG2RAD);
    const float tan_half[2] =
    {
        tan_y * width / height, tan_y
    }
    ;
    const float resolution[2] =
    {
        width, height
    }
    ;
    /* The sun disc follows the real sun even at night (it is below the
     * horizon then); the moon is placed opposite it in the shader. */
    const float angle = (game->clock_hours - 6.0f) / 24.0f * 2.0f * PI;
    const Vector3 sun =
        Vector3Normalize(CLITERAL(Vector3)
        {
            cosf(angle) * 0.75f, sinf(angle), 0.45f
        }
        );
    const float time = (float)game->time;
    SetShaderValue(render->sky, render->loc_sky_resolution, resolution, SHADER_UNIFORM_VEC2);
    SetShaderValue(render->sky, render->loc_sky_forward, &forward, SHADER_UNIFORM_VEC3);
    SetShaderValue(render->sky, render->loc_sky_right, &right, SHADER_UNIFORM_VEC3);
    SetShaderValue(render->sky, render->loc_sky_up, &up, SHADER_UNIFORM_VEC3);
    SetShaderValue(render->sky, render->loc_sky_tan, tan_half, SHADER_UNIFORM_VEC2);
    SetShaderValue(render->sky, render->loc_sky_sun, &sun, SHADER_UNIFORM_VEC3);
    SetShaderValue(render->sky, render->loc_sky_top, &render->sky_top, SHADER_UNIFORM_VEC3);
    SetShaderValue(render->sky, render->loc_sky_horizon, &render->sky_horizon, SHADER_UNIFORM_VEC3);
    SetShaderValue(render->sky, render->loc_sky_sun_color, &render->sun_color, SHADER_UNIFORM_VEC3);
    SetShaderValue(render->sky, render->loc_sky_night, &render->night, SHADER_UNIFORM_FLOAT);
    SetShaderValue(render->sky, render->loc_sky_dusk, &render->dusk, SHADER_UNIFORM_FLOAT);
    SetShaderValue(render->sky, render->loc_sky_time, &time, SHADER_UNIFORM_FLOAT);
    BeginShaderMode(render->sky);
    DrawRectangle(0, 0, (int)width, (int)height, WHITE);
    EndShaderMode();
}

/* ========================================================================== */
/* World                                                                      */
/* ========================================================================== */

static bool sphere_visible(const game_t *const game, const Vector3 center, const float radius,
                           const float max_distance)
{
    const Vector3 eye = game->camera.view.position;
    const Vector3 to =
    {
        center.x - eye.x, center.y - eye.y, center.z - eye.z
    }
    ;
    const float distance = sqrtf(to.x * to.x + to.y * to.y + to.z * to.z);
    if (distance - radius > max_distance)
    {
        return false;
    }
    if (distance < radius)
    {
        return true;
    }
    const float along = (to.x * game->camera.forward.x + to.y * game->camera.forward.y +
                         to.z * game->camera.forward.z);
    /* Generous cone: anything not well behind the camera. */
    return along > -radius && along / distance > -0.2f - radius / distance;
}

static bool near_camera(const game_t *game, Vector3 point, float limit);

/* A lamp post or tree that is falling or lying in the street, tipped about
 * its foot. */
static void draw_fallen(game_t *const game, const int index)
{
    const city_breakable_t *const item = &game->city.breakables[index];
    const breakable_state_t *const state = &game->breakables.items[index];
    const float angle =
        breakables_fall_amount(game, index) * breakable_kind_def(item->kind)->lie_angle;
    const Vector3 axis = { cosf(state->fall_yaw), 0.0f, -sinf(state->fall_yaw) };
    const Matrix tip = MatrixRotate(axis, angle);
    const Matrix spin = MatrixRotateY(item->yaw);
    const Matrix place = MatrixTranslate(item->base.x, item->base.y, item->base.z);
    breakable_part_t parts[4];
    const int count = citymesh_breakable_parts(item, parts);
    for (int part = 0; part < count; ++part)
    {
        const breakable_part_t *const p = &parts[part];
        Matrix m = MatrixScale(p->size.x, p->size.y, p->size.z);
        m = MatrixMultiply(m, MatrixTranslate(p->offset.x, p->offset.y, p->offset.z));
        m = MatrixMultiply(m, spin);
        m = MatrixMultiply(m, tip);
        m = MatrixMultiply(m, place);
        /* A lamp's bulb is dead once it hits the ground. */
        render_draw_mesh(game, p->cylinder ? game->render.unit_cylinder : game->render.unit_cube, m,
                         p->glow ? CLITERAL(Color){ 90, 88, 84, 255 } : p->color);
    }
}

/* Rebuilds the meshes of chunks where something fell or came back. */
static void refresh_breakable_chunks(game_t *const game)
{
    const unsigned long long dirty = game->breakables.dirty_chunks;
    if (dirty == 0ull)
    {
        return;
    }
    for (int chunk = 0; chunk < RENDER_CHUNKS * RENDER_CHUNKS; ++chunk)
    {
        if ((dirty & (1ull << chunk)) != 0ull)
        {
            citymesh_build_breakables(game, chunk);
        }
    }
    game->breakables.dirty_chunks = 0ull;
}

static void draw_city(game_t *const game)
{
    render_state_t *const render = &game->render;
    render->chunks_drawn = 0;
    for (int index = 0; index < RENDER_CHUNKS * RENDER_CHUNKS; ++index)
    {
        const render_chunk_t *const chunk = &render->chunks[index];
        if (!sphere_visible(game, chunk->center, chunk->radius, render->fog_far + 60.0f))
        {
            continue;
        }
        ++render->chunks_drawn;
        for (int material = 0; material < RENDER_MATERIAL_COUNT; ++material)
        {
            if (chunk->has[material])
            {
                Material drawn = render->materials[material];
                drawn.maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
                DrawMesh(chunk->meshes[material], drawn, MatrixIdentity());
            }
        }
        if (chunk->has_breakables)
        {
            Material drawn = render->materials[RENDER_MATERIAL_PLAIN];
            drawn.maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
            DrawMesh(chunk->breakables, drawn, MatrixIdentity());
        }
    }
    for (int index = 0; index < game->city.breakable_count; ++index)
    {
        if (game->breakables.items[index].down &&
            near_camera(game, game->city.breakables[index].base, LAMP_LIGHT_DISTANCE * 1.5f))
        {
            draw_fallen(game, index);
        }
    }
    Material water = render->materials[RENDER_MATERIAL_PLAIN];
    water.maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
    DrawMesh(render->water, water, MatrixIdentity());
    for (int node = 0; node < ROAD_NODE_COUNT; ++node)
    {
        const Vector3 center = road_node_position(node);
        if (!near_camera(game, center, 230.0f))
        {
            continue;
        }
        const traffic_signal_state_t state[4] =
        {
            traffic_signal_state(game, node, true), traffic_signal_state(game, node, true),
            traffic_signal_state(game, node, false), traffic_signal_state(game, node, false)
        };
        const float offset[4][2] =
        {
            {-6.2f, -6.2f}, {6.2f, 6.2f}, {6.2f, -6.2f}, {-6.2f, 6.2f}
        };
        for (int head = 0; head < 4; ++head)
        {
            const float x = center.x + offset[head][0];
            const float z = center.z + offset[head][1];
            DrawCube((Vector3){x, 2.1f, z}, 0.16f, 4.2f, 0.16f, DARKGRAY);
            DrawCube((Vector3){x, 4.0f, z}, 0.55f, 1.25f, 0.34f, BLACK);
            const bool red_on = state[head] == TRAFFIC_SIGNAL_RED;
            const bool yellow_on = state[head] == TRAFFIC_SIGNAL_YELLOW;
            const bool green_on = state[head] == TRAFFIC_SIGNAL_GREEN;
            DrawSphere((Vector3){x, 4.38f, z}, 0.13f,
                       red_on ? RED : (Color){80, 24, 24, 255});
            DrawSphere((Vector3){x, 4.00f, z}, 0.13f,
                       yellow_on ? YELLOW : (Color){80, 65, 20, 255});
            DrawSphere((Vector3){x, 3.62f, z}, 0.13f,
                       green_on ? GREEN : (Color){20, 70, 28, 255});
        }
    }
    interior_draw(game);
}

static bool near_camera(const game_t *const game, const Vector3 point, const float limit)
{
    const Vector3 eye = game->camera.view.position;
    const float dx = point.x - eye.x;
    const float dz = point.z - eye.z;
    return dx * dx + dz * dz < limit * limit;
}

static void draw_entities(game_t *const game)
{
    const entity_t *const player = game_player_const(game);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity))
        {
            continue;
        }
        if (entity != player && !near_camera(game, entity->position, ENTITY_DRAW_DISTANCE))
        {
            continue;
        }
        switch (entity->kind)
        {
        case ENTITY_KIND_HUMAN:
            if (entity->state != HUMAN_STATE_IN_VEHICLE &&
                sphere_visible(game, entity->position, 2.0f, ENTITY_DRAW_DISTANCE))
            {
                models_draw_human(game, entity);
            }
            else if (entity->state == HUMAN_STATE_IN_VEHICLE && entity->aiming)
            {
                models_draw_window_gun(game, entity);
            }
            break;
        case ENTITY_KIND_VEHICLE:
            if (sphere_visible(game, entity->position, 5.0f, ENTITY_DRAW_DISTANCE))
            {
                models_draw_vehicle(game, entity);
            }
            break;
        case ENTITY_KIND_PICKUP:
            models_draw_pickup(game, entity);
            break;
        case ENTITY_KIND_PROJECTILE:
            models_draw_grenade(game, entity);
            break;
        default:
            break;
        }
    }
}

static void draw_decal(game_t *const game, const Mesh mesh, const Vector3 at, const float sx,
                       const float sz, const float yaw, const Color color)
{
    Material material = game->render.decal_material;
    material.maps[MATERIAL_MAP_DIFFUSE].color = color;
    Matrix m = MatrixScale(sx, 1.0f, sz);
    m = MatrixMultiply(m, MatrixRotateY(yaw));
    m = MatrixMultiply(m, MatrixTranslate(at.x, at.y, at.z));
    DrawMesh(mesh, material, m);
}

static void draw_shadows(game_t *const game)
{
    rlDisableDepthMask();
    const Color shade =
    {
        0, 0, 0, 150
    }
    ;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const entity = &game->entities[index];
        if (!entity_is_live(entity) || !near_camera(game, entity->position, 90.0f))
        {
            continue;
        }
        const Vector3 at = entity_lerp_position(entity, game->alpha);
        const float ground = city_base_height(at.x, at.z) + 0.04f;
        if (entity->kind == ENTITY_KIND_HUMAN && entity->state != HUMAN_STATE_IN_VEHICLE)
        {
            const bool lying =
                entity->state == HUMAN_STATE_DEAD || entity->state == HUMAN_STATE_KNOCKED;
            const float lift = fmaxf(0.0f, at.y - ground);
            const float size = (lying ? 1.8f : 1.1f) / (1.0f + lift * 0.4f);
            draw_decal(game, game->render.unit_quad,
                       CLITERAL(Vector3)
                       {
                           at.x, fmaxf(ground, at.y - 0.02f) + 0.02f, at.z
                       }
                       , size,
                       lying ? size * 0.6f : size, entity->fall_yaw, shade);
        }
        else if (entity->kind == ENTITY_KIND_VEHICLE)
        {
            const vehicle_def_t *const def = vehicle_def(entity->model);
            draw_decal(game, game->render.unit_quad, CLITERAL(Vector3)
            {
                at.x, ground, at.z
            }
            ,
                       def->size.x * 1.5f, def->size.z * 1.25f,
                       entity_lerp_yaw(entity, game->alpha), CLITERAL(Color)
                       {
                           0, 0, 0, 175
                       }
                       );
        }
    }
    rlEnableDepthMask();
}

/* How far a lamp has come on (0 .. 1).  Each lamp has its own switch-on
 * point in the lights ramp, so a street lights up one lamp at a time at
 * dusk and goes dark the same way at dawn. */
static float lamp_on(const render_state_t *const render, const int index)
{
    const unsigned int hash = (unsigned int)index * 2654435761u;
    const float threshold = (float)((hash >> 8) & 0xFFFFu) / 65535.0f * LAMP_SWITCH_SPREAD;
    const float on = (render->lights - threshold) / LAMP_SWITCH_RAMP;
    return on < 0.0f ? 0.0f : (on > 1.0f ? 1.0f : on);
}

static void draw_night_lights(game_t *const game)
{
    render_state_t *const render = &game->render;
    if (render->lights < 0.01f)
    {
        return;
    }
    const float strength = render->lights;
    rlDisableDepthMask();
    BeginBlendMode(BLEND_ADDITIVE);
    for (int index = 0; index < game->city.lamp_count; ++index)
    {
        const Vector3 lamp = game->city.lamps[index];
        const float on = breakables_lamp_down(game, index) ? 0.0f : lamp_on(render, index);
        if (on <= 0.0f || !near_camera(game, lamp, LAMP_LIGHT_DISTANCE))
        {
            continue;
        }
        const Color pool = { 255, 196, 130, (unsigned char)(170.0f * on) };
        const float ground = city_base_height(lamp.x, lamp.z) + 0.06f;
        draw_decal(game, render->unit_quad_additive, CLITERAL(Vector3)
        {
            lamp.x, ground, lamp.z
        }
        ,
                   13.0f, 13.0f, 0.0f, pool);
    }
    /* Headlight beams. */
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const car = &game->entities[index];
        if (!entity_is_live(car) || car->kind != ENTITY_KIND_VEHICLE ||
            (car->flags & ENTITY_FLAG_WRECKED) != 0u || !near_camera(game, car->position, 110.0f))
        {
            continue;
        }
        if ((car->flags & ENTITY_FLAG_PARKED) != 0u &&
            entity_from_handle_const(game, car->occupants[0]) == NULL)
        {
            continue;
        }
        const vehicle_def_t *const def = vehicle_def(car->model);
        const Vector3 at = entity_lerp_position(car, game->alpha);
        const float yaw = entity_lerp_yaw(car, game->alpha);
        const Vector3 forward = yaw_forward(yaw);
        const float reach = def->size.z * 0.5f + 6.0f;
        draw_decal(
            game, render->unit_quad_additive,
            CLITERAL(Vector3)
            {
                at.x + forward.x * reach, city_base_height(at.x, at.z) + 0.07f,
                               at.z + forward.z * reach
                               }
                               ,
            5.0f, 11.0f, yaw, CLITERAL(Color)
            {
                255, 240, 200, (unsigned char)(150.0f * strength)
            }
            );
        if ((car->flags & ENTITY_FLAG_SIREN) != 0u)
        {
            const bool phase = fmodf(car->siren_phase, 0.5f) < 0.25f;
            draw_decal(game, render->unit_quad_additive,
                       CLITERAL(Vector3)
                       {
                           at.x, city_base_height(at.x, at.z) + 0.08f, at.z
                       }
                       , 9.0f,
                       9.0f, 0.0f,
                       phase ? CLITERAL(Color)
                       {
                           255, 40, 40, 110
                       }
                             : CLITERAL(Color)
                             {
                                 40, 80, 255, 110
                             }
                             );
        }
    }
    EndBlendMode();

    /* Halos around bulbs. */
    BeginBlendMode(BLEND_ADDITIVE);
    for (int index = 0; index < game->city.lamp_count; ++index)
    {
        const Vector3 lamp = game->city.lamps[index];
        const float on = breakables_lamp_down(game, index) ? 0.0f : lamp_on(render, index);
        if (on <= 0.0f || !near_camera(game, lamp, LAMP_LIGHT_DISTANCE * 1.5f))
        {
            continue;
        }
        DrawBillboard(game->camera.view, render->glow, lamp, 2.6f,
                      CLITERAL(Color){ 255, 220, 170, (unsigned char)(150.0f * on) });
    }
    EndBlendMode();
    rlEnableDepthMask();
}

static void draw_tracer(const game_t *const game, const entity_t *const tracer)
{
    const Vector3 a = tracer->position;
    const Vector3 b = tracer->end;
    const Vector3 dir = Vector3Subtract(b, a);
    const Vector3 view = Vector3Subtract(game->camera.view.position, a);
    Vector3 side = Vector3CrossProduct(dir, view);
    const float length = Vector3Length(side);
    if (length < 1.0e-5f)
    {
        return;
    }
    const float fade = tracer->lifetime / tracer->max_lifetime;
    side = Vector3Scale(side, 0.035f / length);
    /* Only the far part of the streak: the bullet has moved on. */
    const Vector3 start = Vector3Lerp(a, b, 0.15f * (1.0f - fade));
    const Color color =
    {
        tracer->color.r, tracer->color.g, tracer->color.b,
                          (unsigned char)(200.0f * fade)
                          }
                          ;
    DrawTriangle3D(Vector3Add(start, side), Vector3Subtract(start, side), Vector3Add(b, side),
                   color);
    DrawTriangle3D(Vector3Subtract(start, side), Vector3Subtract(b, side), Vector3Add(b, side),
                   color);
}

static void draw_particles(game_t *const game)
{
    render_state_t *const render = &game->render;
    const Camera3D view = game->camera.view;
    rlDisableDepthMask();
    rlDisableBackfaceCulling();

    /* Alpha blended first. */
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const p = &game->entities[index];
        if (!entity_is_live(p) || p->kind != ENTITY_KIND_PARTICLE ||
            (p->flags & ENTITY_FLAG_GLOW) != 0u)
        {
            continue;
        }
        const float life = p->max_lifetime > 0.0f ? p->lifetime / p->max_lifetime : 1.0f;
        Color color = p->color;
        switch (p->particle_type)
        {
        case PARTICLE_SMOKE:
        case PARTICLE_DUST:
        case PARTICLE_HIT:
            color.a = (unsigned char)((float)p->color.a * fminf(1.0f, life * 1.5f));
            DrawBillboardPro(view, render->smoke, CLITERAL(Rectangle)
            {
                0, 0, 64, 64
            }
            , p->position,
                             CLITERAL(Vector3)
                             {
                                 0.0f, 1.0f, 0.0f
                             }
                             ,
                             CLITERAL(Vector2)
                             {
                                 p->size * 2.0f, p->size * 2.0f
                             }
                             ,
                             CLITERAL(Vector2)
                             {
                                 p->size, p->size
                             }
                             , p->angle * RAD2DEG, color);
            break;
        case PARTICLE_DEBRIS:
        case PARTICLE_SHELL:
        case PARTICLE_GLASS:
            DrawCube(p->position, p->size, p->size, p->size, color);
            break;
        default:
            break;
        }
    }

    BeginBlendMode(BLEND_ADDITIVE);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const p = &game->entities[index];
        if (!entity_is_live(p) || p->kind != ENTITY_KIND_PARTICLE ||
            (p->flags & ENTITY_FLAG_GLOW) == 0u)
        {
            continue;
        }
        const float life = p->max_lifetime > 0.0f ? p->lifetime / p->max_lifetime : 1.0f;
        Color color = p->color;
        color.a = (unsigned char)(255.0f * fminf(1.0f, life * 2.0f));
        switch (p->particle_type)
        {
        case PARTICLE_TRACER:
            draw_tracer(game, p);
            break;
        case PARTICLE_RING:
            draw_decal(game, render->unit_quad_additive, p->position, p->size * 2.0f,
                       p->size * 2.0f, 0.0f, color);
            break;
        case PARTICLE_SPARK:
        {
            const Vector3 tail =
            {
                p->position.x - p->velocity.x * 0.03f,
                                   p->position.y - p->velocity.y * 0.03f,
                                   p->position.z - p->velocity.z * 0.03f
                                   }
                                   ;
            DrawLine3D(tail, p->position, color);
            DrawBillboard(view, render->glow, p->position, 0.12f, color);
            break;
        }
        default:
            DrawBillboardPro(view, render->glow, CLITERAL(Rectangle)
            {
                0, 0, 64, 64
            }
            , p->position,
                             CLITERAL(Vector3)
                             {
                                 0.0f, 1.0f, 0.0f
                             }
                             ,
                             CLITERAL(Vector2)
                             {
                                 p->size * 2.0f, p->size * 2.0f
                             }
                             ,
                             CLITERAL(Vector2)
                             {
                                 p->size, p->size
                             }
                             , p->angle * RAD2DEG, color);
            break;
        }
    }
    /* Glow halos on pickups so they read at a distance. */
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const p = &game->entities[index];
        if (!entity_is_live(p) || p->kind != ENTITY_KIND_PICKUP ||
            !near_camera(game, p->position, 60.0f))
        {
            continue;
        }
        const Color halo = p->pickup_kind == PICKUP_CASH     ? CLITERAL(Color)
        {
            80, 255, 100, 90
        }
                           : p->pickup_kind == PICKUP_HEALTH ? CLITERAL(Color)
                           {
                               255, 70, 70, 90
                           }
                           : p->pickup_kind == PICKUP_ARMOR  ? CLITERAL(Color)
                           {
                               80, 140, 255, 90
                           }
                                                             : CLITERAL(Color)
                                                             {
                                                                 255, 200, 100, 90
                                                             }
                                                             ;
        DrawBillboard(view, render->glow,
                      CLITERAL(Vector3)
                      {
                          p->position.x, p->position.y + 0.45f, p->position.z
                      }
                      ,
                      1.2f, halo);
    }
    EndBlendMode();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
}

/* Glowing columns where something can be done. */
static void draw_marker(const game_t *const game, const Vector3 at, const Color color,
                        const float radius)
{
    if (!near_camera(game, at, 260.0f))
    {
        return;
    }
    const float pulse = 0.75f + 0.25f * sinf((float)game->time * 4.0f);
    const Color ring =
    {
        color.r, color.g, color.b, (unsigned char)(90.0f * pulse)
    }
    ;
    const Color beam =
    {
        color.r, color.g, color.b, 26
    }
    ;
    const float ground = city_base_height(at.x, at.z);
    DrawCylinder(CLITERAL(Vector3)
    {
        at.x, ground + 0.05f, at.z
    }
    , radius, radius, 1.2f, 24, ring);
    DrawCylinder(CLITERAL(Vector3)
    {
        at.x, ground + 0.05f, at.z
    }
    , 0.25f, 0.25f, 40.0f, 8, beam);
}

static void draw_markers(game_t *const game)
{
    rlDisableDepthMask();
    BeginBlendMode(BLEND_ADDITIVE);
    const city_t *const city = &game->city;
    for (int contact = 0; contact < CONTACT_COUNT; ++contact)
    {
        if (mission_offered_by(game, (contact_t)contact) >= 0)
        {
            draw_marker(game, city->spots[contact_spot((contact_t)contact)],
                        CLITERAL(Color)
                        {
                            255, 200, 60, 255
                        }
                        , 1.4f);
        }
    }
    if (game->mission.phase == MISSION_PHASE_IDLE || game->mission.phase == MISSION_PHASE_PASSED)
    {
        draw_marker(game, city->spots[SPOT_SHOP_ELM], CLITERAL(Color)
        {
            80, 230, 110, 255
        }
        , 1.2f);
        draw_marker(game, city->spots[SPOT_SHOP_FOUNDRY], CLITERAL(Color)
        {
            80, 230, 110, 255
        }
        ,
                    1.2f);
    }
    Vector3 objective;
    if (mission_objective_position(game, &objective))
    {
        draw_marker(game, objective, CLITERAL(Color)
        {
            255, 220, 80, 255
        }
        , 2.0f);
    }
    if (game->has_waypoint)
    {
        draw_marker(game, game->waypoint, CLITERAL(Color)
        {
            200, 120, 255, 255
        }
        , 1.5f);
    }
    EndBlendMode();
    rlEnableDepthMask();
}

static void draw_debug(game_t *const game)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const person = &game->entities[index];
        if (!entity_is_live(person) || person->kind != ENTITY_KIND_HUMAN ||
            person->brain_index < 0 || !near_camera(game, person->position, 80.0f))
        {
            continue;
        }
        for (int point = person->path_index; point < person->path_count; ++point)
        {
            const Vector3 from =
                point == person->path_index ? person->position : person->path[point - 1];
            DrawLine3D(CLITERAL(Vector3)
            {
                from.x, from.y + 0.3f, from.z
            }
            ,
                       CLITERAL(Vector3)
                       {
                           person->path[point].x, person->path[point].y + 0.3f,
                                          person->path[point].z
                                          }
                                          ,
                       YELLOW);
        }
        if (person->cover_box >= 0)
        {
            DrawSphere(person->cover_point, 0.25f, GREEN);
        }
        const entity_t *const target = entity_from_handle_const(game, person->target);
        if (target != NULL)
        {
            DrawLine3D(human_eye(person), human_chest(target),
                       person->target_visible ? RED : ORANGE);
        }
    }
}

/* ========================================================================== */
/* Frame                                                                      */
/* ========================================================================== */

void render_frame(game_t *const game)
{
    refresh_breakable_chunks(game);
    BeginDrawing();
    ClearBackground(BLACK);
    compute_lighting(game);
    draw_sky(game);

    BeginMode3D(game->camera.view);
    draw_city(game);
    draw_entities(game);
    draw_shadows(game);
    draw_night_lights(game);
    if (game->screen != GAME_SCREEN_TITLE)
    {
        draw_markers(game);
    }
    draw_particles(game);
    if (game->debug_draw)
    {
        draw_debug(game);
    }
    EndMode3D();

    hud_draw(game);
    screens_draw(game);
    EndDrawing();
}
