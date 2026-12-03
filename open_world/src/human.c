/*
 * human.c
 * ----------------------------------------------------------------------------
 * Shared person physics, looks and hit shape (see human.h).
 * ----------------------------------------------------------------------------
 */

#include "human.h"

#include <math.h>
#include <string.h>

#include "petelib_random.h"

#include "game.h"
#include "vehicle.h"
#include "weapon.h"

/* ========================================================================== */
/* Looks                                                                      */
/* ========================================================================== */

static const Color skin_tones[] =
{
    {
        241, 204, 170, 255
    }
    ,
    {
        224, 172, 130, 255
    }
    ,
    {
        198, 140, 98, 255
    }
    ,
    {
        150, 100, 66, 255
    }
    ,
    {
        108, 70, 46, 255
    }
    ,
    {
        84, 56, 38, 255
    }
    ,
}
;
static const Color civilian_shirts[] =
{
    {
        200, 60, 60, 255
    }
    ,
    {
        60, 120, 190, 255
    }
    ,
    {
        230, 200, 90, 255
    }
    ,
    {
        90, 160, 100, 255
    }
    ,
    {
        220, 220, 220, 255
    }
    ,
    {
        150, 90, 170, 255
    }
    ,
    {
        240, 140, 60, 255
    }
    ,
    {
        70, 70, 80, 255
    }
    ,
    {
        120, 170, 200, 255
    }
    ,
    {
        190, 150, 120, 255
    }
    ,
}
;
static const Color civilian_pants[] =
{
    {
        40, 50, 80, 255
    }
    ,
    {
        60, 60, 64, 255
    }
    ,
    {
        110, 90, 70, 255
    }
    ,
    {
        30, 30, 34, 255
    }
    ,
    {
        150, 140, 120, 255
    }
    ,
    {
        70, 80, 60, 255
    }
    ,
}
;
static const Color hair_colors[] =
{
    {
        30, 24, 20, 255
    }
    ,
    {
        70, 46, 30, 255
    }
    ,
    {
        150, 110, 60, 255
    }
    ,
    {
        200, 170, 110, 255
    }
    ,
    {
        120, 120, 120, 255
    }
    ,
    {
        160, 60, 30, 255
    }
    ,
}
;

#define PICK(palette) (palette[GetRandomValue(0, (int)(sizeof(palette) / sizeof(palette[0])) - 1)])

const char *faction_name(const faction_t faction)
{
    switch (faction)
    {
    case FACTION_PLAYER:
        return "You";
    case FACTION_POLICE:
        return "Calder PD";
    case FACTION_TIDEWATER:
        return "Tidewater Kings";
    case FACTION_CINDER:
        return "Cinder Crew";
    case FACTION_VELVET:
        return "Velvet Syndicate";
    default:
        return "Civilian";
    }
}

Color faction_color(const faction_t faction)
{
    switch (faction)
    {
    case FACTION_PLAYER:
        return CLITERAL(Color)
        {
            250, 220, 90, 255
        }
        ;
    case FACTION_POLICE:
        return CLITERAL(Color)
        {
            70, 130, 255, 255
        }
        ;
    case FACTION_TIDEWATER:
        return CLITERAL(Color)
        {
            30, 190, 175, 255
        }
        ;
    case FACTION_CINDER:
        return CLITERAL(Color)
        {
            240, 120, 30, 255
        }
        ;
    case FACTION_VELVET:
        return CLITERAL(Color)
        {
            170, 80, 230, 255
        }
        ;
    default:
        return CLITERAL(Color)
        {
            220, 220, 220, 255
        }
        ;
    }
}

static void dress(entity_t *const person)
{
    person->skin = PICK(skin_tones);
    person->hair = PICK(hair_colors);
    switch (person->faction)
    {
    case FACTION_PLAYER:
        person->shirt = CLITERAL(Color)
        {
            118, 72, 44, 255
        }
        ; /* leather jacket */
        person->pants = CLITERAL(Color)
        {
            44, 52, 72, 255
        }
        ;
        person->hair = CLITERAL(Color)
        {
            34, 26, 22, 255
        }
        ;
        person->skin = skin_tones[2];
        person->outfit = 1;
        break;
    case FACTION_POLICE:
        person->shirt = CLITERAL(Color)
        {
            36, 48, 92, 255
        }
        ;
        person->pants = CLITERAL(Color)
        {
            28, 30, 44, 255
        }
        ;
        person->hair = CLITERAL(Color)
        {
            26, 30, 60, 255
        }
        ; /* the cap */
        person->outfit = 2;
        break;
    case FACTION_TIDEWATER:
        person->shirt = GetRandomValue(0, 1) == 0 ? CLITERAL(Color)
        {
            26, 140, 132, 255
        }
                                                  : CLITERAL(Color)
                                                  {
                                                      220, 220, 214, 255
                                                  }
                                                  ;
        person->pants = CLITERAL(Color)
        {
            40, 56, 70, 255
        }
        ;
        person->hair = CLITERAL(Color)
        {
            30, 180, 170, 255
        }
        ; /* bandana */
        person->outfit = 3;
        break;
    case FACTION_CINDER:
        person->shirt = GetRandomValue(0, 1) == 0 ? CLITERAL(Color)
        {
            40, 38, 36, 255
        }
                                                  : CLITERAL(Color)
                                                  {
                                                      210, 100, 30, 255
                                                  }
                                                  ;
        person->pants = CLITERAL(Color)
        {
            70, 60, 50, 255
        }
        ;
        person->hair = CLITERAL(Color)
        {
            235, 120, 30, 255
        }
        ; /* beanie */
        person->outfit = 2;
        break;
    case FACTION_VELVET:
        person->shirt = CLITERAL(Color)
        {
            64, 36, 90, 255
        }
        ; /* suit */
        person->pants = CLITERAL(Color)
        {
            30, 24, 40, 255
        }
        ;
        person->outfit = 1;
        break;
    default:
        person->shirt = PICK(civilian_shirts);
        person->pants = PICK(civilian_pants);
        person->outfit = GetRandomValue(0, 4) == 0 ? 2 : (GetRandomValue(0, 3) == 0 ? 1 : 0);
        if (person->outfit == 2)
        {
            person->hair = PICK(civilian_shirts); /* a colored cap */
        }
        break;
    }
}

entity_t *human_spawn(game_t *const game, const faction_t faction, const Vector3 position,
                      const float yaw)
{
    entity_t *const person = entity_spawn(game, ENTITY_KIND_HUMAN);
    if (person == NULL)
    {
        return NULL;
    }
    person->faction = faction;
    person->position = position;
    person->position.y =
        city_ground_height(&game->city, position.x, position.z, HUMAN_RADIUS, position.y + 0.3f);
    person->prev_position = person->position;
    person->yaw = yaw;
    person->prev_yaw = yaw;
    person->ctl_face_yaw = yaw;
    person->state = HUMAN_STATE_ACTIVE;
    person->on_ground = true;
    person->weapon = WEAPON_NONE;
    person->owned[WEAPON_NONE] = true;
    switch (faction)
    {
    case FACTION_PLAYER:
        person->max_health = PLAYER_HEALTH;
        break;
    case FACTION_POLICE:
        person->max_health = POLICE_HEALTH;
        break;
    case FACTION_NONE:
        person->max_health = CIVILIAN_HEALTH;
        break;
    default:
        person->max_health = GANG_HEALTH;
        break;
    }
    person->health = person->max_health;
    person->accuracy = 1.0f;
    person->aggression = 0.5f;
    dress(person);
    return person;
}

void human_arm(entity_t *const person, const weapon_id_t weapon)
{
    person->weapon = weapon;
    person->owned[weapon] = true;
    person->mag[weapon] = weapon_def(weapon)->mag_size;
    person->reserve[weapon] = 999;
    person->infinite_ammo = true;
}

/* ========================================================================== */
/* Shape                                                                      */
/* ========================================================================== */

bool human_alive(const entity_t *const person)
{
    return person != NULL && person->kind == ENTITY_KIND_HUMAN &&
           person->state != HUMAN_STATE_DEAD && person->health > 0.0f;
}

bool human_can_act(const entity_t *const person)
{
    return human_alive(person) && person->state == HUMAN_STATE_ACTIVE;
}

float human_height(const entity_t *const person)
{
    if (person->state == HUMAN_STATE_DEAD || person->state == HUMAN_STATE_KNOCKED)
    {
        return 0.5f;
    }
    return person->crouching ? HUMAN_CROUCH_HEIGHT : HUMAN_HEIGHT;
}

Vector3 human_eye(const entity_t *const person)
{
    const float drop = HUMAN_HEIGHT - human_height(person);
    return CLITERAL(Vector3)
    {
        person->position.x, person->position.y + HUMAN_EYE_HEIGHT - drop,
                              person->position.z
                              }
                              ;
}

Vector3 human_chest(const entity_t *const person)
{
    return CLITERAL(Vector3)
    {
        person->position.x, person->position.y + human_height(person) * 0.68f,
                              person->position.z
                              }
                              ;
}

static bool ray_sphere(const Vector3 origin, const Vector3 dir, const Vector3 center,
                       const float radius, float *const out_t)
{
    const Vector3 oc =
    {
        origin.x - center.x, origin.y - center.y, origin.z - center.z
    }
    ;
    const float b = oc.x * dir.x + oc.y * dir.y + oc.z * dir.z;
    const float c = oc.x * oc.x + oc.y * oc.y + oc.z * oc.z - radius * radius;
    const float disc = b * b - c;
    if (disc < 0.0f)
    {
        return false;
    }
    const float root = sqrtf(disc);
    float t = -b - root;
    if (t < 0.0f)
    {
        t = -b + root;
    }
    if (t < 0.0f)
    {
        return false;
    }
    *out_t = t;
    return true;
}

bool human_ray_hit(const entity_t *const person, const Vector3 origin, const Vector3 dir,
                   const float max_distance, float *const out_distance, bool *const out_headshot)
{
    *out_headshot = false;
    if (person->state == HUMAN_STATE_IN_VEHICLE || person->state == HUMAN_STATE_DEAD)
    {
        return false;
    }
    const Vector3 base = person->position;
    if (person->state == HUMAN_STATE_KNOCKED)
    {
        float t;
        if (ray_sphere(origin, dir, CLITERAL(Vector3)
        {
            base.x, base.y + 0.35f, base.z
        }
        , 0.55f,
                       &t) &&
            t <= max_distance)
        {
            *out_distance = t;
            return true;
        }
        return false;
    }

    const float height = human_height(person);
    const float head_radius = 0.17f;
    const Vector3 head =
    {
        base.x, base.y + height - head_radius, base.z
    }
    ;
    float best = max_distance;
    bool hit = false;
    float t;
    if (ray_sphere(origin, dir, head, head_radius + 0.02f, &t) && t < best)
    {
        best = t;
        hit = true;
        *out_headshot = true;
    }

    /* Body: vertical cylinder from the ankles to the neck. */
    const float radius = 0.30f;
    const float y0 = base.y + 0.05f;
    const float y1 = base.y + height - head_radius * 2.0f;
    const float ox = origin.x - base.x;
    const float oz = origin.z - base.z;
    const float a = dir.x * dir.x + dir.z * dir.z;
    if (a > 1.0e-8f)
    {
        const float b = ox * dir.x + oz * dir.z;
        const float c = ox * ox + oz * oz - radius * radius;
        const float disc = b * b - a * c;
        if (disc >= 0.0f)
        {
            const float root = sqrtf(disc);
            const float t0 = (-b - root) / a;
            const float t1 = (-b + root) / a;
            for (int pass = 0; pass < 2; ++pass)
            {
                const float tc = pass == 0 ? t0 : t1;
                if (tc < 0.0f || tc >= best)
                {
                    continue;
                }
                const float y = origin.y + dir.y * tc;
                if (y >= y0 && y <= y1)
                {
                    best = tc;
                    hit = true;
                    *out_headshot = false;
                    break;
                }
            }
        }
    }
    if (hit)
    {
        *out_distance = best;
    }
    return hit;
}

Vector2 human_steer_around_cars(const game_t *const game, const entity_t *const person,
                                const Vector2 dir)
{
    const float probe = 1.2f;
    const Vector3 ahead =
    {
        person->position.x + dir.x * probe, person->position.y,
                            person->position.z + dir.y * probe
                            }
                            ;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const car = &game->entities[index];
        if (!entity_is_live(car) || car->kind != ENTITY_KIND_VEHICLE)
        {
            continue;
        }
        const float dx = car->position.x - person->position.x;
        const float dz = car->position.z - person->position.z;
        if (dx * dx + dz * dz > 7.0f * 7.0f ||
            vehicle_distance_to(car, ahead) > HUMAN_RADIUS + 0.15f)
        {
            continue;
        }
        /* Turn toward whichever side of the car is nearer the way we were
         * going: the side the car's center is not on (or the other side,
         * after being stuck on this one). */
        const float cross = dir.x * dz - dir.y * dx;
        const float sign =
            (cross > 0.0f ? -1.0f : 1.0f) * (person->avoid_side < 0.0f ? -1.0f : 1.0f);
        const Vector2 side =
        {
            -dir.y * sign, dir.x * sign
        }
        ;
        const float length = sqrtf((side.x + dir.x * 0.2f) * (side.x + dir.x * 0.2f) +
                                   (side.y + dir.y * 0.2f) * (side.y + dir.y * 0.2f));
        return CLITERAL(Vector2)
        {
            (side.x + dir.x * 0.2f) / length,
                                  (side.y + dir.y * 0.2f) / length
                                  }
                                  ;
    }
    return dir;
}

/* ========================================================================== */
/* Falling over                                                               */
/* ========================================================================== */

void human_knock(game_t *const game, entity_t *const person, const Vector3 velocity)
{
    (void)game;
    if (person->state == HUMAN_STATE_IN_VEHICLE || person->state == HUMAN_STATE_DEAD)
    {
        return;
    }
    person->state = HUMAN_STATE_KNOCKED;
    person->knock_timer = KNOCK_SECONDS;
    person->velocity = velocity;
    person->on_ground = false;
    person->crouching = false;
    person->aiming = false;
    person->reload_timer = 0.0f;
    person->fall_yaw = yaw_from_direction(velocity.x, velocity.z);
}

void human_kill(game_t *const game, entity_t *const person, const Vector3 direction)
{
    (void)game;
    if (person->state == HUMAN_STATE_DEAD)
    {
        return;
    }
    if (person->state != HUMAN_STATE_KNOCKED)
    {
        person->fall_yaw = yaw_from_direction(direction.x, direction.z);
        person->velocity.x += direction.x * 1.5f;
        person->velocity.z += direction.z * 1.5f;
    }
    person->state = HUMAN_STATE_DEAD;
    person->health = 0.0f;
    person->death_timer = 0.0f;
    person->aiming = false;
    person->crouching = false;
    person->ctl_fire = false;
    person->muzzle_timer = 0.0f;
}

/* ========================================================================== */
/* Movement                                                                   */
/* ========================================================================== */

/* Pushes the circle out of every solid box that overlaps the person's body
 * height.  Returns true if anything was hit. */
static bool collide_city(const game_t *const game, entity_t *const person, const float height)
{
    bool hit = false;
    const float radius = HUMAN_RADIUS;
    for (int pass = 0; pass < 2; ++pass)
    {
        int boxes[64];
        const float x = person->position.x;
        const float z = person->position.z;
        const int count = city_query_boxes(&game->city, x - radius, z - radius, x + radius,
                                           z + radius, boxes, 64);
        for (int index = 0; index < count; ++index)
        {
            const city_box_t *const box = &game->city.boxes[boxes[index]];
            if ((box->flags & BOX_FLAG_SOLID) == 0u)
            {
                continue;
            }
            const float feet = person->position.y;
            if (box->max.y <= feet + HUMAN_STEP_HEIGHT || box->min.y >= feet + height)
            {
                continue;
            }
            const float px = person->position.x;
            const float pz = person->position.z;
            const float cx = px < box->min.x ? box->min.x : (px > box->max.x ? box->max.x : px);
            const float cz = pz < box->min.z ? box->min.z : (pz > box->max.z ? box->max.z : pz);
            const float dx = px - cx;
            const float dz = pz - cz;
            const float distance_sq = dx * dx + dz * dz;
            if (distance_sq >= radius * radius)
            {
                continue;
            }
            float nx;
            float nz;
            float push;
            if (distance_sq > 1.0e-8f)
            {
                const float distance = sqrtf(distance_sq);
                nx = dx / distance;
                nz = dz / distance;
                push = radius - distance;
            }
            else
            {
                /* Inside: leave through the nearest face. */
                const float left = px - box->min.x;
                const float right = box->max.x - px;
                const float back = pz - box->min.z;
                const float front = box->max.z - pz;
                float best = left;
                nx = -1.0f;
                nz = 0.0f;
                if (right < best)
                {
                    best = right;
                    nx = 1.0f;
                    nz = 0.0f;
                }
                if (back < best)
                {
                    best = back;
                    nx = 0.0f;
                    nz = -1.0f;
                }
                if (front < best)
                {
                    best = front;
                    nx = 0.0f;
                    nz = 1.0f;
                }
                push = best + radius;
            }
            person->position.x += nx * push;
            person->position.z += nz * push;
            const float into = person->velocity.x * nx + person->velocity.z * nz;
            if (into < 0.0f)
            {
                person->velocity.x -= nx * into;
                person->velocity.z -= nz * into;
            }
            hit = true;
        }
    }
    return hit;
}

static void settle_on_ground(const game_t *const game, entity_t *const person, const float dt)
{
    const float ground = city_ground_height(&game->city, person->position.x, person->position.z,
                                            HUMAN_RADIUS, person->position.y);
    if (person->position.y <= ground)
    {
        /* Landed, or walked up a step. */
        if (!person->on_ground && person->velocity.y < -14.0f &&
            person->state == HUMAN_STATE_ACTIVE)
        {
            person->hit_flash = 0.1f;
        }
        person->position.y = ground;
        if (person->velocity.y < 0.0f)
        {
            person->velocity.y = 0.0f;
        }
        person->on_ground = true;
    }
    else if (person->on_ground && person->velocity.y <= 0.0f &&
             person->position.y - ground <= HUMAN_STEP_HEIGHT)
    {
        /* Stepping down a curb: stay glued. */
        person->position.y = fmaxf(ground, person->position.y - 6.0f * dt);
        if (person->position.y - ground < 0.02f)
        {
            person->position.y = ground;
        }
    }
    else
    {
        person->on_ground = false;
    }
}

static void move_active(game_t *const game, entity_t *const person, const float dt)
{
    person->crouching = person->ctl_crouch && person->on_ground;
    const float move_length =
        sqrtf(person->ctl_move.x * person->ctl_move.x + person->ctl_move.y * person->ctl_move.y);
    float target_x = 0.0f;
    float target_z = 0.0f;
    if (move_length > 0.01f)
    {
        const float scale = fminf(move_length, 1.0f) / move_length * person->ctl_speed;
        target_x = person->ctl_move.x * scale;
        target_z = person->ctl_move.y * scale;
    }
    const float accel = (person->on_ground ? HUMAN_GROUND_ACCEL : HUMAN_AIR_ACCEL) * dt;
    const float dx = target_x - person->velocity.x;
    const float dz = target_z - person->velocity.z;
    const float change = sqrtf(dx * dx + dz * dz);
    if (change <= accel)
    {
        person->velocity.x = target_x;
        person->velocity.z = target_z;
    }
    else
    {
        person->velocity.x += dx / change * accel;
        person->velocity.z += dz / change * accel;
    }

    if (person->ctl_jump && person->on_ground && !person->crouching)
    {
        person->velocity.y = HUMAN_JUMP_SPEED;
        person->on_ground = false;
    }
    person->ctl_jump = false;
    person->velocity.y -= HUMAN_GRAVITY * dt;

    person->position.x += person->velocity.x * dt;
    person->position.z += person->velocity.z * dt;
    person->position.y += person->velocity.y * dt;
    collide_city(game, person, human_height(person));
    settle_on_ground(game, person, dt);

    /* Facing. */
    if (person->ctl_face_now)
    {
        person->yaw = person->ctl_face_yaw;
    }
    else
    {
        const float error = wrap_angle(person->ctl_face_yaw - person->yaw);
        const float step = HUMAN_TURN_RATE * dt;
        person->yaw = wrap_angle(person->yaw +
                                 (fabsf(error) <= step ? error : (error > 0.0f ? step : -step)));
    }

    const float speed =
        sqrtf(person->velocity.x * person->velocity.x + person->velocity.z * person->velocity.z);
    person->move_speed = speed;
    person->anim_phase += speed * dt * 2.4f;

    /* Pushing into something and getting nowhere: try the other way round
     * and ask for a fresh path. */
    if (move_length > 0.5f && person->ctl_speed > 1.0f && speed < 0.3f)
    {
        person->blocked_timer += dt;
        if (person->blocked_timer > 1.2f)
        {
            person->blocked_timer = 0.0f;
            person->avoid_side = person->avoid_side < 0.0f ? 1.0f : -1.0f;
            person->path_count = 0;
        }
    }
    else
    {
        person->blocked_timer = 0.0f;
    }
    if (person->fall_angle > 0.0f)
    {
        person->fall_angle = fmaxf(0.0f, person->fall_angle - 3.0f * dt);
    }
}

static void move_fallen(game_t *const game, entity_t *const person, const float dt)
{
    person->velocity.y -= HUMAN_GRAVITY * dt;
    if (person->on_ground)
    {
        const float friction = expf(-6.0f * dt);
        person->velocity.x *= friction;
        person->velocity.z *= friction;
    }
    person->position.x += person->velocity.x * dt;
    person->position.z += person->velocity.z * dt;
    person->position.y += person->velocity.y * dt;
    collide_city(game, person, 0.5f);
    settle_on_ground(game, person, dt);
    person->fall_angle = fminf(PI * 0.5f, person->fall_angle + 7.0f * dt);
    person->move_speed = 0.0f;

    if (person->state == HUMAN_STATE_KNOCKED)
    {
        person->knock_timer -= dt;
        if (person->knock_timer <= 0.0f && person->on_ground)
        {
            person->state = HUMAN_STATE_ACTIVE;
            person->velocity = CLITERAL(Vector3)
            {
                0.0f, 0.0f, 0.0f
            }
            ;
        }
    }
    else
    {
        person->death_timer += dt;
    }
    /* Fell in the harbor somehow: gone. */
    if (person->position.y < WATER_LEVEL - 0.5f)
    {
        person->position.y = WATER_LEVEL - 0.5f;
    }
}

/* Soft push between people standing close. */
static void separate_people(game_t *const game)
{
    static int nearby[MAX_ENTITIES];
    int count = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const person = &game->entities[index];
        if (!entity_is_live(person) || person->kind != ENTITY_KIND_HUMAN ||
            person->state != HUMAN_STATE_ACTIVE)
        {
            continue;
        }
        if (game_nearest_player_distance(game, person->position) > 120.0f)
        {
            continue;
        }
        nearby[count++] = index;
    }
    const float min_distance = HUMAN_RADIUS * 2.0f;
    for (int i = 0; i < count; ++i)
    {
        entity_t *const a = &game->entities[nearby[i]];
        for (int j = i + 1; j < count; ++j)
        {
            entity_t *const b = &game->entities[nearby[j]];
            const float dx = b->position.x - a->position.x;
            const float dz = b->position.z - a->position.z;
            const float distance_sq = dx * dx + dz * dz;
            if (distance_sq >= min_distance * min_distance ||
                fabsf(a->position.y - b->position.y) > 1.5f)
            {
                continue;
            }
            const float distance = sqrtf(distance_sq) + 1.0e-4f;
            const float push = (min_distance - distance) * 0.5f;
            const float nx = dx / distance;
            const float nz = dz / distance;
            /* The player is heavier: they shove civilians aside. */
            const bool a_player = (a->flags & ENTITY_FLAG_PLAYER) != 0u;
            const bool b_player = (b->flags & ENTITY_FLAG_PLAYER) != 0u;
            const float share_a = a_player ? 0.2f : (b_player ? 1.8f : 1.0f);
            const float share_b = b_player ? 0.2f : (a_player ? 1.8f : 1.0f);
            a->position.x -= nx * push * share_a;
            a->position.z -= nz * push * share_a;
            b->position.x += nx * push * share_b;
            b->position.z += nz * push * share_b;
        }
    }
}

void human_update_all(game_t *const game, const float dt)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const person = &game->entities[index];
        if (!entity_is_live(person) || person->kind != ENTITY_KIND_HUMAN)
        {
            continue;
        }
        person->hit_flash -= dt;
        if (person->state == HUMAN_STATE_IN_VEHICLE)
        {
            /* vehicle.c moves passengers.  A player leaning out of the
             * window can fire (player.c sets that up); everyone else's
             * guns stay put.  Reloads still run in the seat. */
            const bool player = (person->flags & ENTITY_FLAG_PLAYER) != 0u;
            if (!player || !person->aiming)
            {
                person->ctl_fire = false;
                person->ctl_fire_pressed = false;
            }
            if (player)
            {
                weapon_update(game, person, dt);
            }
            continue;
        }
        person->prev_position = person->position;
        person->prev_yaw = person->yaw;
        if (person->state == HUMAN_STATE_ACTIVE)
        {
            move_active(game, person, dt);
            weapon_update(game, person, dt);
        }
        else
        {
            move_fallen(game, person, dt);
        }
    }
    separate_people(game);
}
