/*
 * ai.c
 * ----------------------------------------------------------------------------
 * Behavior trees, perception, movement and shooting for NPCs (see ai.h).
 *
 * petelib calls behaviors with a `void *context`, which is the person's
 * entity_t.  Behaviors also need the city, the nav grid and the player, so
 * ai_update_all stores the game in a file static (`active_game`) for the
 * duration of the update.  Nothing else reads it.
 * ----------------------------------------------------------------------------
 */

#include "ai.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "petelib_random.h"

#include "combat.h"
#include "game.h"
#include "heat.h"
#include "human.h"
#include "particles.h"
#include "roads.h"
#include "weapon.h"

/* Behavior tags (which tree branch applies). */
#define TAG_IDLE (1u << 0)
#define TAG_ALERT (1u << 1)
#define TAG_COMBAT (1u << 2)

/* Stimuli. */
#define STIM_DAMAGED 0
#define STIM_GUNFIRE 1
#define STIM_GRENADE 2

#define ARRIVE_DISTANCE 0.9f
#define WAYPOINT_DISTANCE 0.7f
#define SIDEWALK_INSET 2.6f /* walking line, meters inside the curb */
#define COVER_STANDOFF 0.75f
#define COVER_RESEARCH 1.5f
#define STRAFE_NEAR 7.0f
#define STRAFE_FAR 24.0f

static game_t *active_game = NULL; /* valid only inside ai_update_all      */

static entity_t *as_person(void *const context)
{
    return (entity_t *)context;
}

/* ========================================================================== */
/* Small helpers                                                              */
/* ========================================================================== */

static float flat_distance(const Vector3 a, const Vector3 b)
{
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return sqrtf(dx * dx + dz * dz);
}

static entity_t *target_of(entity_t *const person)
{
    if (active_game == NULL)
    {
        return NULL;
    }
    entity_t *const target = entity_from_handle(active_game, person->target);
    return human_alive(target) ? target : NULL;
}

static bool is_combatant(const entity_t *const person)
{
    return person->faction != FACTION_NONE && person->faction != FACTION_PLAYER;
}

static void bark(game_t *const game, entity_t *const person, const char *const text)
{
    if (person->bark_timer > 0.0f)
    {
        return;
    }
    person->bark_timer = pl_random_float_range(6.0f, 12.0f);
    const Color color = faction_color(person->faction);
    particles_text(
        game,
        CLITERAL(Vector3)
        {
            person->position.x, person->position.y + 2.2f, person->position.z
        }
        ,
        text, color);
}

static const char *spot_line(const faction_t faction)
{
    static const char *const police_lines[] =
    {
        "POLICE! DROP IT!", "Suspect sighted!",
                                                "Hands where I see 'em!"
                                                }
                                                ;
    static const char *const tide_lines[] =
    {
        "Kings run this dock!", "Wrong pier, friend.",
                                              "Get 'em!"
                                              }
                                              ;
    static const char *const cinder_lines[] =
    {
        "Light 'em up!", "Crew, on me!", "Burn!"
    }
    ;
    static const char *const velvet_lines[] =
    {
        "Mr. Vane sends regards.", "Take them down.",
                                                "Contain the problem."
                                                }
                                                ;
    const int pick = GetRandomValue(0, 2);
    switch (faction)
    {
    case FACTION_POLICE:
        return police_lines[pick];
    case FACTION_TIDEWATER:
        return tide_lines[pick];
    case FACTION_CINDER:
        return cinder_lines[pick];
    case FACTION_VELVET:
        return velvet_lines[pick];
    default:
        return "Hey!";
    }
}

/* ========================================================================== */
/* Sidewalk walking                                                           */
/* ========================================================================== */

Vector3 ai_walk_corner(const int block_x, const int block_z, const int corner)
{
    const Rectangle curb = city_block_curb_rect(block_x, block_z);
    const float x0 = curb.x + SIDEWALK_INSET;
    const float z0 = curb.y + SIDEWALK_INSET;
    const float x1 = curb.x + curb.width - SIDEWALK_INSET;
    const float z1 = curb.y + curb.height - SIDEWALK_INSET;
    switch (corner & 3)
    {
    case 0:
        return CLITERAL(Vector3)
        {
            x0, CURB_HEIGHT, z0
        }
        ;
    case 1:
        return CLITERAL(Vector3)
        {
            x1, CURB_HEIGHT, z0
        }
        ;
    case 2:
        return CLITERAL(Vector3)
        {
            x1, CURB_HEIGHT, z1
        }
        ;
    default:
        return CLITERAL(Vector3)
        {
            x0, CURB_HEIGHT, z1
        }
        ;
    }
}

void ai_start_walk(entity_t *const person, const int block_x, const int block_z, const int corner)
{
    person->walk_block = block_z * CITY_BLOCKS + block_x;
    person->walk_corner = corner & 3;
    person->walk_dir = GetRandomValue(0, 1) == 0 ? 1 : -1;
}

/* Steers along the sidewalk loop; sometimes crosses to the next block. */
static void walk_sidewalk(entity_t *const person, const float speed)
{
    if (person->walk_block < 0)
    {
        return;
    }
    int block_x = person->walk_block % CITY_BLOCKS;
    int block_z = person->walk_block / CITY_BLOCKS;
    const Vector3 goal = ai_walk_corner(block_x, block_z, person->walk_corner);
    const float dx = goal.x - person->position.x;
    const float dz = goal.z - person->position.z;
    const float distance = sqrtf(dx * dx + dz * dz);
    if (distance < 0.8f)
    {
        /* At a corner: carry on round, or cross a road. */
        const int corner = person->walk_corner;
        if (pl_random_chance(0.25f))
        {
            const bool along_x = GetRandomValue(0, 1) == 0;
            const int side_x = (corner == 1 || corner == 2) ? 1 : -1;
            const int side_z = (corner == 2 || corner == 3) ? 1 : -1;
            const int next_x = along_x ? block_x + side_x : block_x;
            const int next_z = along_x ? block_z : block_z + side_z;
            if (next_x >= 0 && next_x < CITY_BLOCKS && next_z >= 0 && next_z < CITY_BLOCKS)
            {
                person->walk_block = next_z * CITY_BLOCKS + next_x;
                person->walk_corner = along_x ? (corner ^ 1) : (3 - corner);
                return;
            }
        }
        person->walk_corner = (corner + person->walk_dir + 4) & 3;
        return;
    }
    person->ctl_move = CLITERAL(Vector2)
    {
        dx / distance, dz / distance
    }
    ;
    person->ctl_speed = speed;
    person->ctl_face_yaw = yaw_from_direction(dx, dz);
}

/* ========================================================================== */
/* Movement along nav paths                                                   */
/* ========================================================================== */

/* Moves toward `goal`, pathing around buildings.  True when arrived. */
static bool move_to(entity_t *const person, const Vector3 final_goal, const float speed,
                    const bool face_motion)
{
    game_t *const game = active_game;
    const float distance = flat_distance(person->position, final_goal);
    if (distance < ARRIVE_DISTANCE)
    {
        person->path_count = 0;
        return true;
    }
    /* Long walks go street corner to street corner. */
    const Vector3 goal = road_walk_waypoint(person->position, final_goal, 60.0f);
    const bool goal_moved = flat_distance(goal, person->path_goal) > 2.0f;
    if (person->path_count == 0 || goal_moved || person->repath_timer <= 0.0f)
    {
        person->repath_timer = AI_REPATH_SECONDS + pl_random_float_range(0.0f, 0.6f);
        person->path_goal = goal;
        person->path_index = 0;
        person->path_count =
            nav_find_path(&game->nav, person->position, goal, person->path, MAX_PATH_POINTS, NULL);
        if (person->path_count == 0)
        {
            /* Nothing better: head straight there and slide along walls. */
            person->path[0] = goal;
            person->path_count = 1;
        }
    }
    Vector3 waypoint = person->path[person->path_index];
    if (flat_distance(person->position, waypoint) < WAYPOINT_DISTANCE &&
        person->path_index < person->path_count - 1)
    {
        ++person->path_index;
        waypoint = person->path[person->path_index];
    }
    const float dx = waypoint.x - person->position.x;
    const float dz = waypoint.z - person->position.z;
    const float length = sqrtf(dx * dx + dz * dz);
    if (length > 1.0e-3f)
    {
        person->ctl_move =
            human_steer_around_cars(game, person, CLITERAL(Vector2)
            {
                dx / length, dz / length
            }
            );
        person->ctl_speed = speed;
        if (face_motion)
        {
            person->ctl_face_yaw = yaw_from_direction(dx, dz);
        }
    }
    return false;
}

/* ========================================================================== */
/* Shooting                                                                   */
/* ========================================================================== */

/* Where to aim at the target (the car if they are driving). */
static Vector3 target_point(const entity_t *const target)
{
    if (target->state == HUMAN_STATE_IN_VEHICLE)
    {
        return CLITERAL(Vector3)
        {
            target->position.x, target->position.y + 0.5f,
                                  target->position.z
                                  }
                                  ;
    }
    return human_chest(target);
}

/* Faces and fires at the target in bursts.  Returns false when the target
 * cannot be engaged right now. */
static bool engage(entity_t *const person, const float dt, const float burst_scale)
{
    game_t *const game = active_game;
    entity_t *const target = target_of(person);
    if (target == NULL || !person->target_visible || person->weapon == WEAPON_NONE)
    {
        person->aiming = false;
        return false;
    }
    const weapon_def_t *const def = weapon_def(person->weapon);
    const Vector3 aim = target_point(target);
    const float distance = flat_distance(person->position, target->position);
    person->ctl_face_yaw =
        yaw_from_direction(aim.x - person->position.x, aim.z - person->position.z);
    person->aiming = true;
    if (distance > def->range * 0.85f)
    {
        return false;
    }

    /* Systematic error: worse with distance and a moving target, better
     * with skill.  The weapon's spread is added on top. */
    const float target_speed =
        sqrtf(target->velocity.x * target->velocity.x + target->velocity.z * target->velocity.z);
    const float error =
        (0.15f + distance * 0.022f + target_speed * 0.05f) / fmaxf(0.3f, person->accuracy);
    person->ctl_aim_point = CLITERAL(Vector3)
    {
        aim.x + pl_random_float_range(-error, error),
                                               aim.y + pl_random_float_range(-error, error) * 0.6f,
                                               aim.z + pl_random_float_range(-error, error)
                                               }
                                               ;

    if (person->reaction_timer > 0.0f)
    {
        person->reaction_timer -= dt;
        return true;
    }
    const float facing = fabsf(wrap_angle(person->ctl_face_yaw - person->yaw));
    if (facing > 0.35f)
    {
        return true;
    }

    if (person->burst_timer > 0.0f)
    {
        person->ctl_fire = true;
        person->burst_timer -= dt;
        if (person->burst_timer <= 0.0f)
        {
            person->burst_timer = -pl_random_float_range(0.6f, 1.5f) / burst_scale;
        }
    }
    else
    {
        person->burst_timer += dt;
        if (person->burst_timer >= 0.0f)
        {
            /* Do not start a burst into the back of an ally. */
            const Vector3 muzzle = weapon_muzzle(person);
            const Vector3 delta =
            {
                aim.x - muzzle.x, aim.y - muzzle.y, aim.z - muzzle.z
            }
            ;
            const float length = sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
            const Vector3 dir =
            {
                delta.x / length, delta.y / length, delta.z / length
            }
            ;
            const combat_hit_t hit = combat_raycast(game, muzzle, dir, length, person);
            if (hit.entity != NULL && hit.entity->kind == ENTITY_KIND_HUMAN &&
                hit.entity->faction == person->faction)
            {
                person->burst_timer = -0.5f;
                return true;
            }
            const bool automatic = def->automatic;
            person->burst_timer =
                automatic ? pl_random_float_range(0.4f, 1.1f) * burst_scale : 0.05f;
        }
    }
    return true;
}

/* ========================================================================== */
/* Cover                                                                      */
/* ========================================================================== */

/* Does the box at `box_index` sit between `point` and `threat`? */
static bool cover_protects(const game_t *const game, const int box_index, const Vector3 point,
                           const Vector3 threat)
{
    const Vector3 eye =
    {
        point.x, CURB_HEIGHT + 0.8f, point.z
    }
    ;
    const Vector3 at =
    {
        threat.x, threat.y + 1.2f, threat.z
    }
    ;
    const float dx = at.x - eye.x;
    const float dy = at.y - eye.y;
    const float dz = at.z - eye.z;
    const float length = sqrtf(dx * dx + dy * dy + dz * dz);
    if (length < 4.0f)
    {
        return false;
    }
    const Vector3 dir =
    {
        dx / length, dy / length, dz / length
    }
    ;
    const city_hit_t hit = city_raycast(&game->city, eye, dir, length, BOX_FLAG_SHOTS);
    return hit.hit && hit.box == box_index && hit.distance < 2.0f;
}

static bool cover_claimed(const game_t *const game, const entity_t *const self, const Vector3 point)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        const entity_t *const other = &game->entities[index];
        if (other == self || !entity_is_live(other) || other->kind != ENTITY_KIND_HUMAN ||
            other->cover_box < 0)
        {
            continue;
        }
        if (flat_distance(other->cover_point, point) < 1.3f)
        {
            return true;
        }
    }
    return false;
}

static bool find_cover(game_t *const game, entity_t *const person, const Vector3 threat)
{
    int boxes[96];
    const float radius = AI_COVER_SEARCH_RADIUS;
    const int count =
        city_query_boxes(&game->city, person->position.x - radius, person->position.z - radius,
                         person->position.x + radius, person->position.z + radius, boxes, 96);
    float best_score = 1.0e9f;
    int best_box = -1;
    Vector3 best_point =
    {
        0.0f, 0.0f, 0.0f
    }
    ;
    for (int index = 0; index < count; ++index)
    {
        const city_box_t *const box = &game->city.boxes[boxes[index]];
        if ((box->flags & BOX_FLAG_COVER) == 0u)
        {
            continue;
        }
        const float cx = (box->min.x + box->max.x) * 0.5f;
        const float cz = (box->min.z + box->max.z) * 0.5f;
        /* Candidate: the side of the box facing away from the threat. */
        const float tx = threat.x - cx;
        const float tz = threat.z - cz;
        Vector3 candidate;
        if (fabsf(tx) > fabsf(tz))
        {
            const float side =
                tx > 0.0f ? box->min.x - COVER_STANDOFF : box->max.x + COVER_STANDOFF;
            candidate =
                CLITERAL(Vector3)
                {
                    side, CURB_HEIGHT,
                                   fmaxf(box->min.z + 0.3f, fminf(box->max.z - 0.3f, threat.z))
                                   }
                                   ;
        }
        else
        {
            const float side =
                tz > 0.0f ? box->min.z - COVER_STANDOFF : box->max.z + COVER_STANDOFF;
            candidate =
                CLITERAL(Vector3)
                {
                    fmaxf(box->min.x + 0.3f, fminf(box->max.x - 0.3f, threat.x)),
                                   CURB_HEIGHT, side
                                   }
                                   ;
        }
        const float to_threat = flat_distance(candidate, threat);
        if (to_threat < 5.0f || to_threat > 38.0f)
        {
            continue;
        }
        if (!nav_walkable(&game->nav, candidate.x, candidate.z))
        {
            continue;
        }
        if (!cover_protects(game, boxes[index], candidate, threat) ||
            cover_claimed(game, person, candidate))
        {
            continue;
        }
        const float score =
            flat_distance(person->position, candidate) + fabsf(to_threat - 14.0f) * 0.4f;
        if (score < best_score)
        {
            best_score = score;
            best_box = boxes[index];
            best_point = candidate;
        }
    }
    if (best_box < 0)
    {
        return false;
    }
    person->cover_box = best_box;
    person->cover_point = best_point;
    person->in_cover = false;
    person->peek_timer = -pl_random_float_range(0.5f, 1.2f);
    return true;
}

static void release_cover(entity_t *const person)
{
    person->cover_box = -1;
    person->in_cover = false;
}

/* ========================================================================== */
/* Combat behaviors                                                           */
/* ========================================================================== */

static bool has_target(void *const context)
{
    return target_of(as_person(context)) != NULL;
}

/* -- evade ---------------------------------------------------------------- */

static pl_behavior_status_t evade_update(void *const context, const float dt)
{
    entity_t *const person = as_person(context);
    (void)dt;
    const float dx = person->position.x - person->danger_position.x;
    const float dz = person->position.z - person->danger_position.z;
    const float length = sqrtf(dx * dx + dz * dz) + 0.01f;
    if (length > 9.0f)
    {
        return PL_BEHAVIOR_STATUS_SUCCEEDED;
    }
    person->ctl_move = CLITERAL(Vector2)
    {
        dx / length, dz / length
    }
    ;
    person->ctl_speed = SPRINT_SPEED;
    person->ctl_face_yaw = yaw_from_direction(dx, dz);
    person->aiming = false;
    release_cover(person);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* -- reload --------------------------------------------------------------- */

static bool reload_relevant(void *const context)
{
    const entity_t *const person = as_person(context);
    return person->weapon != WEAPON_NONE &&
           (person->reload_timer > 0.0f || person->mag[person->weapon] <= 0);
}

static pl_behavior_status_t reload_update(void *const context, const float dt)
{
    entity_t *const person = as_person(context);
    (void)dt;
    if (person->reload_timer <= 0.0f && person->mag[person->weapon] <= 0)
    {
        weapon_start_reload(active_game, person);
    }
    if (person->reload_timer <= 0.0f)
    {
        return PL_BEHAVIOR_STATUS_SUCCEEDED;
    }
    person->aiming = false;
    if (person->cover_box >= 0 && flat_distance(person->position, person->cover_point) < 1.2f)
    {
        person->ctl_crouch = true;
    }
    else
    {
        /* Back away from the target while reloading. */
        const entity_t *const target = target_of(person);
        if (target != NULL)
        {
            const float dx = person->position.x - target->position.x;
            const float dz = person->position.z - target->position.z;
            const float length = sqrtf(dx * dx + dz * dz) + 0.01f;
            person->ctl_move = CLITERAL(Vector2)
            {
                dx / length * 0.6f, dz / length * 0.6f
            }
            ;
            person->ctl_speed = RUN_SPEED * 0.6f;
            person->ctl_face_yaw = yaw_from_direction(-dx, -dz);
        }
    }
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* -- retreat -------------------------------------------------------------- */

static bool retreat_relevant(void *const context)
{
    const entity_t *const person = as_person(context);
    return has_target(context) && person->health < person->max_health * 0.35f;
}

static void retreat_enter(void *const context)
{
    entity_t *const person = as_person(context);
    const entity_t *const target = target_of(person);
    release_cover(person);
    if (target == NULL || active_game == NULL)
    {
        return;
    }
    const float dx = person->position.x - target->position.x;
    const float dz = person->position.z - target->position.z;
    const float length = sqrtf(dx * dx + dz * dz) + 0.01f;
    const Vector3 away =
    {
        person->position.x + dx / length * 14.0f, CURB_HEIGHT,
                           person->position.z + dz / length * 14.0f
                           }
                           ;
    person->move_goal = nav_nearest_walkable(&active_game->nav, away, 6.0f);
    bark(active_game, person, "I'm hit! Falling back!");
}

static pl_behavior_status_t retreat_update(void *const context, const float dt)
{
    entity_t *const person = as_person(context);
    if (move_to(person, person->move_goal, RUN_SPEED, !person->target_visible))
    {
        return PL_BEHAVIOR_STATUS_SUCCEEDED;
    }
    engage(person, dt, 0.6f);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* -- charge --------------------------------------------------------------- */

static bool charge_relevant(void *const context)
{
    entity_t *const person = as_person(context);
    const entity_t *const target = target_of(person);
    return target != NULL && person->target_visible &&
           flat_distance(person->position, target->position) < 22.0f;
}

static pl_behavior_status_t charge_update(void *const context, const float dt)
{
    entity_t *const person = as_person(context);
    const entity_t *const target = target_of(person);
    if (target == NULL)
    {
        return PL_BEHAVIOR_STATUS_FAILED;
    }
    release_cover(person);
    if (flat_distance(person->position, target->position) > 4.5f)
    {
        move_to(person, target->position, RUN_SPEED, false);
    }
    engage(person, dt, 1.5f);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* -- cover ---------------------------------------------------------------- */

static bool cover_relevant(void *const context)
{
    entity_t *const person = as_person(context);
    game_t *const game = active_game;
    const entity_t *const target = target_of(person);
    if (target == NULL || game == NULL)
    {
        return false;
    }
    const Vector3 threat = person->target_visible ? target->position : person->target_last_known;
    if (person->cover_box >= 0)
    {
        if (cover_protects(game, person->cover_box, person->cover_point, threat))
        {
            return true;
        }
        release_cover(person);
        person->cover_timer = COVER_RESEARCH;
    }
    if (person->cover_timer > 0.0f)
    {
        return false;
    }
    person->cover_timer = COVER_RESEARCH;
    return find_cover(game, person, threat);
}

static void cover_enter(void *const context)
{
    entity_t *const person = as_person(context);
    person->peek_timer = -pl_random_float_range(0.4f, 1.0f);
}

static void cover_exit(void *const context, const pl_behavior_status_t status)
{
    entity_t *const person = as_person(context);
    if (status != PL_BEHAVIOR_STATUS_RUNNING)
    {
        person->in_cover = false;
    }
}

static pl_behavior_status_t cover_update(void *const context, const float dt)
{
    entity_t *const person = as_person(context);
    if (person->cover_box < 0)
    {
        return PL_BEHAVIOR_STATUS_FAILED;
    }
    if (!person->in_cover)
    {
        if (move_to(person, person->cover_point, RUN_SPEED, !person->target_visible))
        {
            person->in_cover = true;
        }
        else
        {
            engage(person, dt, 0.5f);
            return PL_BEHAVIOR_STATUS_RUNNING;
        }
    }

    /* Hold position: duck, then pop up and fire. */
    const float dx = person->cover_point.x - person->position.x;
    const float dz = person->cover_point.z - person->position.z;
    if (dx * dx + dz * dz > 0.25f)
    {
        const float length = sqrtf(dx * dx + dz * dz);
        person->ctl_move = CLITERAL(Vector2)
        {
            dx / length, dz / length
        }
        ;
        person->ctl_speed = 2.0f;
    }
    const entity_t *const target = target_of(person);
    if (target != NULL)
    {
        person->ctl_face_yaw = yaw_from_direction(target->position.x - person->position.x,
                                                  target->position.z - person->position.z);
    }
    if (person->peek_timer > 0.0f)
    {
        person->peek_timer -= dt;
        person->ctl_crouch = false;
        if (!engage(person, dt, 1.0f) && person->peek_timer < 0.6f)
        {
            person->peek_timer = 0.0f;
        }
        if (person->peek_timer <= 0.0f)
        {
            person->peek_timer = -pl_random_float_range(0.8f, 2.0f);
        }
    }
    else
    {
        person->peek_timer += dt;
        person->ctl_crouch = true;
        person->aiming = false;
        if (person->peek_timer >= 0.0f)
        {
            person->peek_timer = pl_random_float_range(1.2f, 2.6f);
        }
    }
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* -- strafe --------------------------------------------------------------- */

static bool strafe_relevant(void *const context)
{
    entity_t *const person = as_person(context);
    return target_of(person) != NULL && person->target_visible;
}

static pl_behavior_status_t strafe_update(void *const context, const float dt)
{
    entity_t *const person = as_person(context);
    const entity_t *const target = target_of(person);
    if (target == NULL)
    {
        return PL_BEHAVIOR_STATUS_FAILED;
    }
    release_cover(person);
    person->strafe_timer -= dt;
    if (person->strafe_timer <= 0.0f)
    {
        person->strafe_timer = pl_random_float_range(0.8f, 2.2f);
        person->strafe_dir = GetRandomValue(0, 1) == 0 ? -1.0f : 1.0f;
    }
    const float dx = target->position.x - person->position.x;
    const float dz = target->position.z - person->position.z;
    const float distance = sqrtf(dx * dx + dz * dz) + 0.01f;
    const float fx = dx / distance;
    const float fz = dz / distance;
    /* Sideways, plus closing in or backing off to stay in the band. */
    float move_x = -fz * person->strafe_dir;
    float move_z = fx * person->strafe_dir;
    if (distance > STRAFE_FAR)
    {
        move_x += fx * 1.5f;
        move_z += fz * 1.5f;
    }
    else if (distance < STRAFE_NEAR)
    {
        move_x -= fx;
        move_z -= fz;
    }
    const float length = sqrtf(move_x * move_x + move_z * move_z) + 0.001f;
    const float ahead_x = person->position.x + move_x / length * 1.2f;
    const float ahead_z = person->position.z + move_z / length * 1.2f;
    if (active_game != NULL && !nav_walkable(&active_game->nav, ahead_x, ahead_z))
    {
        person->strafe_dir = -person->strafe_dir;
        person->strafe_timer = 1.0f;
    }
    person->ctl_move = CLITERAL(Vector2)
    {
        move_x / length, move_z / length
    }
    ;
    person->ctl_speed = distance > STRAFE_FAR ? RUN_SPEED : AIM_MOVE_SPEED + 0.6f;
    engage(person, dt, 1.0f);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* -- search --------------------------------------------------------------- */

static bool search_relevant(void *const context)
{
    entity_t *const person = as_person(context);
    return target_of(person) != NULL && !person->target_visible;
}

static void search_enter(void *const context)
{
    entity_t *const person = as_person(context);
    person->idle_timer = 0.0f;
    release_cover(person);
}

static pl_behavior_status_t search_update(void *const context, const float dt)
{
    entity_t *const person = as_person(context);
    person->aiming = false;
    if (move_to(person, person->target_last_known, RUN_SPEED * 0.8f, true))
    {
        person->idle_timer += dt;
        person->ctl_face_yaw = wrap_angle(person->yaw + 1.6f * dt);
        if (person->idle_timer > 4.0f)
        {
            return PL_BEHAVIOR_STATUS_FAILED;
        }
    }
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* -- investigate ---------------------------------------------------------- */

static pl_behavior_status_t investigate_update(void *const context, const float dt)
{
    entity_t *const person = as_person(context);
    person->aiming = person->weapon != WEAPON_NONE;
    if (move_to(person, person->alert_position, RUN_SPEED * 0.7f, true))
    {
        person->ctl_face_yaw = wrap_angle(person->yaw + 1.2f * dt);
    }
    if (person->aiming)
    {
        const Vector3 forward = yaw_forward(person->yaw);
        person->ctl_aim_point =
            CLITERAL(Vector3)
            {
                person->position.x + forward.x * 10.0f, person->position.y + 1.4f,
                               person->position.z + forward.z * 10.0f
                               }
                               ;
    }
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* -- idle ----------------------------------------------------------------- */

static bool guard_relevant(void *const context)
{
    return as_person(context)->home_radius > 0.0f;
}

static pl_behavior_status_t guard_update(void *const context, const float dt)
{
    entity_t *const person = as_person(context);
    person->idle_timer -= dt;
    if (person->idle_timer <= 0.0f && active_game != NULL)
    {
        person->idle_timer = pl_random_float_range(4.0f, 9.0f);
        const float angle = pl_random_float_range(0.0f, 2.0f * PI);
        const float radius = pl_random_float_range(0.0f, person->home_radius);
        const Vector3 spot =
        {
            person->home.x + sinf(angle) * radius, CURB_HEIGHT,
                               person->home.z + cosf(angle) * radius
                               }
                               ;
        person->move_goal = nav_nearest_walkable(&active_game->nav, spot, 4.0f);
    }
    if (move_to(person, person->move_goal, WALK_SPEED, true))
    {
        /* Look out from the post. */
        person->ctl_face_yaw = yaw_from_direction(person->position.x - person->home.x + 0.01f,
                                                  person->position.z - person->home.z);
    }
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static bool wander_relevant(void *const context)
{
    return as_person(context)->walk_block >= 0;
}

static pl_behavior_status_t wander_update(void *const context, const float dt)
{
    entity_t *const person = as_person(context);
    (void)dt;
    person->aiming = false;
    walk_sidewalk(person, WALK_SPEED);
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static pl_behavior_status_t stand_update(void *const context, const float dt)
{
    (void)context;
    (void)dt;
    return PL_BEHAVIOR_STATUS_RUNNING;
}

/* ========================================================================== */
/* Civilian behaviors                                                         */
/* ========================================================================== */

static void flee_enter(void *const context)
{
    entity_t *const person = as_person(context);
    if (active_game == NULL)
    {
        return;
    }
    const float dx = person->position.x - person->danger_position.x;
    const float dz = person->position.z - person->danger_position.z;
    const float length = sqrtf(dx * dx + dz * dz) + 0.01f;
    const Vector3 away =
    {
        person->position.x + dx / length * 28.0f, CURB_HEIGHT,
                           person->position.z + dz / length * 28.0f
                           }
                           ;
    person->move_goal = nav_nearest_walkable(&active_game->nav, away, 8.0f);
    person->path_count = 0;
    if (pl_random_chance(0.3f))
    {
        static const char *const screams[] =
        {
            "Aaah!", "Run!", "Somebody help!", "Get down!"
        }
        ;
        bark(active_game, person, screams[GetRandomValue(0, 3)]);
    }
}

static pl_behavior_status_t flee_update(void *const context, const float dt)
{
    entity_t *const person = as_person(context);
    (void)dt;
    if (move_to(person, person->move_goal, RUN_SPEED * 0.95f, true))
    {
        person->ctl_crouch = true; /* cower */
    }
    return PL_BEHAVIOR_STATUS_RUNNING;
}

static void flee_exit(void *const context, const pl_behavior_status_t status)
{
    entity_t *const person = as_person(context);
    (void)status;
    /* Pick the walk back up from wherever we ended up. */
    int block_x;
    int block_z;
    if (city_block_at(person->position.x, person->position.z, &block_x, &block_z))
    {
        ai_start_walk(person, block_x, block_z, GetRandomValue(0, 3));
    }
}

/* ========================================================================== */
/* Tree construction                                                          */
/* ========================================================================== */

void ai_init(game_t *const game)
{
    ai_state_t *const ai = &game->ai;

    /* Combat tree. */
    pl_behavior_tree_t *const tree = &ai->combat_tree;
    pl_behavior_tree_init(tree);
    const int root = pl_behavior_add_decider(tree, PL_BEHAVIOR_NODE_PRIORITY,
                                             &(pl_behavior_node_config_t)
                                             {
                                                 .name = "root"
                                             }
                                             );
    const int evade = pl_behavior_add_action(
        tree, &(pl_behavior_node_config_t)
        {
                  .name = "evade", .update = evade_update, .stimulus_mask = 1u << STIM_GRENADE
                  }
                  );
    const int combat = pl_behavior_add_decider(
        tree, PL_BEHAVIOR_NODE_PRIORITY,
        &(pl_behavior_node_config_t)
        {
            .name = "combat", .tag_mask = TAG_COMBAT
        }
        );
    const int reload = pl_behavior_add_action(
        tree, &(pl_behavior_node_config_t)
        {
            .name = "reload",
                                            .relevance = reload_relevant,
                                            .update = reload_update,
                                            .flags = PL_BEHAVIOR_FLAG_NON_INTERRUPTIBLE
                                            }
                                            );
    const int retreat =
        pl_behavior_add_action(tree, &(pl_behavior_node_config_t)
        {
            .name = "retreat",
                                                                   .relevance = retreat_relevant,
                                                                   .enter = retreat_enter,
                                                                   .update = retreat_update,
                                                                   .cooldown_seconds = 15.0f,
                                                                   .max_run_seconds = 5.0f
                                                                   }
                                                                   );
    const int charge =
        pl_behavior_add_action(tree, &(pl_behavior_node_config_t)
        {
            .name = "charge",
                                                                   .relevance = charge_relevant,
                                                                   .update = charge_update,
                                                                   .max_run_seconds = 6.0f,
                                                                   .cooldown_seconds = 4.0f
                                                                   }
                                                                   );
    const int cover =
        pl_behavior_add_action(tree, &(pl_behavior_node_config_t)
        {
            .name = "cover",
                                                                   .relevance = cover_relevant,
                                                                   .enter = cover_enter,
                                                                   .update = cover_update,
                                                                   .exit = cover_exit,
                                                                   .max_run_seconds = 14.0f
                                                                   }
                                                                   );
    const int strafe = pl_behavior_add_action(
        tree, &(pl_behavior_node_config_t)
        {
                  .name = "strafe", .relevance = strafe_relevant, .update = strafe_update
                  }
                  );
    const int search =
        pl_behavior_add_action(tree, &(pl_behavior_node_config_t)
        {
            .name = "search",
                                                                   .relevance = search_relevant,
                                                                   .enter = search_enter,
                                                                   .update = search_update,
                                                                   .cooldown_seconds = 2.0f
                                                                   }
                                                                   );
    const int investigate = pl_behavior_add_action(
        tree, &(pl_behavior_node_config_t)
        {
                  .name = "investigate", .update = investigate_update, .tag_mask = TAG_ALERT
                  }
                  );
    const int idle = pl_behavior_add_decider(
        tree, PL_BEHAVIOR_NODE_PRIORITY,
        &(pl_behavior_node_config_t)
        {
            .name = "idle", .tag_mask = TAG_IDLE
        }
        );
    const int guard = pl_behavior_add_action(
        tree, &(pl_behavior_node_config_t)
        {
                  .name = "guard", .relevance = guard_relevant, .update = guard_update
                  }
                  );
    const int wander = pl_behavior_add_action(
        tree, &(pl_behavior_node_config_t)
        {
                  .name = "wander", .relevance = wander_relevant, .update = wander_update
                  }
                  );
    const int stand = pl_behavior_add_action(
        tree, &(pl_behavior_node_config_t)
        {
            .name = "stand", .update = stand_update
        }
        );

    pl_behavior_add_child(tree, root, evade);
    pl_behavior_add_child(tree, root, combat);
    pl_behavior_add_child(tree, root, investigate);
    pl_behavior_add_child(tree, root, idle);
    pl_behavior_add_child(tree, combat, reload);
    pl_behavior_add_child(tree, combat, retreat);
    pl_behavior_add_child(tree, combat, charge);
    pl_behavior_add_child(tree, combat, cover);
    pl_behavior_add_child(tree, combat, strafe);
    pl_behavior_add_child(tree, combat, search);
    pl_behavior_add_child(tree, idle, guard);
    pl_behavior_add_child(tree, idle, wander);
    pl_behavior_add_child(tree, idle, stand);
    pl_behavior_set_root(tree, root);
    ai->node_charge = charge;
    ai->node_retreat = retreat;
    ai->node_cover = cover;

    /* Civilian tree. */
    pl_behavior_tree_t *const civ = &ai->civilian_tree;
    pl_behavior_tree_init(civ);
    const int civ_root = pl_behavior_add_decider(civ, PL_BEHAVIOR_NODE_PRIORITY,
                                                 &(pl_behavior_node_config_t)
                                                 {
                                                     .name = "root"
                                                 }
                                                 );
    const int flee = pl_behavior_add_action(
        civ,
        &(pl_behavior_node_config_t)
        {
            .name = "flee",
                                      .enter = flee_enter,
                                      .update = flee_update,
                                      .exit = flee_exit,
                                      .stimulus_mask = (1u << STIM_GUNFIRE) | (1u << STIM_DAMAGED) |
                                                       (1u << STIM_GRENADE)
                                                       }
                                                       );
    const int civ_wander = pl_behavior_add_action(
        civ, &(pl_behavior_node_config_t)
        {
                 .name = "wander", .relevance = wander_relevant, .update = wander_update
                 }
                 );
    const int civ_stand = pl_behavior_add_action(
        civ, &(pl_behavior_node_config_t)
        {
            .name = "stand", .update = stand_update
        }
        );
    pl_behavior_add_child(civ, civ_root, flee);
    pl_behavior_add_child(civ, civ_root, civ_wander);
    pl_behavior_add_child(civ, civ_root, civ_stand);
    pl_behavior_set_root(civ, civ_root);

    /* Styles: grunts hold cover and never charge; enforcers charge and
     * never retreat; bosses dig in. */
    for (int style = 0; style < AI_STYLE_COUNT; ++style)
    {
        pl_behavior_style_init(&ai->styles[style], NULL);
    }
    pl_behavior_style_t *const grunt = &ai->styles[AI_STYLE_GRUNT];
    pl_behavior_style_set(grunt, charge, PL_BEHAVIOR_STYLE_DISABLE);
    pl_behavior_style_init(&ai->styles[AI_STYLE_ENFORCER], grunt);
    pl_behavior_style_set(&ai->styles[AI_STYLE_ENFORCER], charge, PL_BEHAVIOR_STYLE_ENABLE);
    pl_behavior_style_set(&ai->styles[AI_STYLE_ENFORCER], retreat, PL_BEHAVIOR_STYLE_DISABLE);
    pl_behavior_style_init(&ai->styles[AI_STYLE_MARKSMAN], grunt);
    pl_behavior_style_init(&ai->styles[AI_STYLE_POLICE], grunt);
    pl_behavior_style_init(&ai->styles[AI_STYLE_BOSS], grunt);
    pl_behavior_style_set(&ai->styles[AI_STYLE_BOSS], retreat, PL_BEHAVIOR_STYLE_DISABLE);
}

bool ai_attach(game_t *const game, entity_t *const person, const ai_style_t style)
{
    if (!entity_attach_brain(game, person))
    {
        return false;
    }
    pl_behavior_actor_t *const actor = &game->brains[person->brain_index];
    const bool civilian = style == AI_STYLE_CIVILIAN;
    pl_behavior_actor_init(actor, civilian ? &game->ai.civilian_tree : &game->ai.combat_tree,
                           civilian ? NULL : &game->ai.styles[style], person);
    pl_behavior_actor_set_tags(actor, TAG_IDLE);
    person->think_timer = pl_random_float_range(0.0f, AI_THINK_INTERVAL);
    switch (style)
    {
    case AI_STYLE_ENFORCER:
        person->accuracy = 0.8f;
        person->aggression = 0.9f;
        break;
    case AI_STYLE_MARKSMAN:
        person->accuracy = 1.5f;
        person->aggression = 0.3f;
        break;
    case AI_STYLE_POLICE:
        person->accuracy = 1.1f;
        person->aggression = 0.5f;
        break;
    case AI_STYLE_BOSS:
        person->accuracy = 1.4f;
        person->aggression = 0.6f;
        break;
    default:
        person->accuracy = 1.0f;
        person->aggression = 0.5f;
        break;
    }
    return true;
}

/* ========================================================================== */
/* Events                                                                     */
/* ========================================================================== */

static pl_behavior_actor_t *brain_of(game_t *const game, const entity_t *const person)
{
    if (person->brain_index < 0 || person->brain_index >= MAX_BRAINS)
    {
        return NULL;
    }
    return &game->brains[person->brain_index];
}

/* Spotting the player: lock on and tell nearby friends. */
static void acquire(game_t *const game, entity_t *const person, entity_t *const target,
                    const float reaction)
{
    const bool fresh = target_of(person) == NULL ||
                       !entity_handle_equals(person->target, entity_get_handle(game, target));
    person->target = entity_get_handle(game, target);
    person->target_last_known = target->position;
    person->target_unseen = 0.0f;
    if (fresh)
    {
        person->reaction_timer = reaction;
        person->burst_timer = -0.2f;
        if (pl_random_chance(0.5f))
        {
            bark(game, person, spot_line(person->faction));
        }
        for (int index = 0; index < MAX_ENTITIES; ++index)
        {
            entity_t *const ally = &game->entities[index];
            if (ally == person || !entity_is_live(ally) || ally->kind != ENTITY_KIND_HUMAN ||
                ally->faction != person->faction || ally->brain_index < 0 || !human_alive(ally))
            {
                continue;
            }
            if (flat_distance(ally->position, person->position) > AI_ALLY_ALERT_RADIUS ||
                target_of(ally) != NULL)
            {
                continue;
            }
            if ((person->flags & ENTITY_FLAG_HOSTILE) != 0u)
            {
                ally->flags |= ENTITY_FLAG_HOSTILE;
            }
            if (!combat_hostile(game, ally, target))
            {
                continue;
            }
            ally->target = person->target;
            ally->target_last_known = target->position;
            ally->target_unseen = 0.5f;
            ally->reaction_timer = pl_random_float_range(0.4f, 1.0f);
        }
    }
}

void ai_engage_player(game_t *const game, entity_t *const person, const float reaction_seconds)
{
    entity_t *const player = game_nearest_player(game, person->position, true);
    if (player == NULL)
    {
        return;
    }
    person->flags |= ENTITY_FLAG_HOSTILE;
    active_game = game;
    acquire(game, person, player, reaction_seconds);
    active_game = NULL;
}

void ai_notify_damage(game_t *const game, entity_t *const victim, const entity_handle_t attacker,
                      const Vector3 from)
{
    pl_behavior_actor_t *const brain = brain_of(game, victim);
    if (brain == NULL)
    {
        return;
    }
    victim->danger_position = from;
    pl_behavior_actor_post_stimulus(brain, STIM_DAMAGED, 6.0f);
    entity_t *const source = entity_from_handle(game, attacker);
    if (is_combatant(victim) && source != NULL && combat_hostile(game, victim, source))
    {
        active_game = game;
        acquire(game, victim, source, 0.25f);
        active_game = NULL;
    }
    else if (is_combatant(victim) && target_of(victim) == NULL)
    {
        victim->alert_position = from;
        victim->alert_timer = 10.0f;
    }
}

void ai_notify_noise(game_t *const game, entity_t *const listener, const Vector3 position,
                     const entity_handle_t source)
{
    pl_behavior_actor_t *const brain = brain_of(game, listener);
    if (brain == NULL)
    {
        return;
    }
    if (!is_combatant(listener))
    {
        if (!pl_behavior_actor_has_stimulus(brain, STIM_GUNFIRE))
        {
            listener->danger_position = position;
        }
        pl_behavior_actor_post_stimulus(brain, STIM_GUNFIRE, pl_random_float_range(7.0f, 12.0f));
        return;
    }
    entity_t *const shooter = entity_from_handle(game, source);
    if (shooter != NULL && combat_hostile(game, listener, shooter) &&
        flat_distance(listener->position, position) < 30.0f)
    {
        active_game = game;
        acquire(game, listener, shooter, pl_random_float_range(0.5f, 1.2f));
        listener->target_unseen = 1.0f;
        active_game = NULL;
        return;
    }
    if (target_of(listener) == NULL)
    {
        listener->alert_position = position;
        listener->alert_timer = 12.0f;
    }
}

void ai_notify_death(game_t *const game, const entity_t *const victim,
                     const entity_handle_t attacker)
{
    entity_t *const killer = entity_from_handle(game, attacker);
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const other = &game->entities[index];
        if (!entity_is_live(other) || other->kind != ENTITY_KIND_HUMAN || other == victim ||
            other->brain_index < 0 || !human_alive(other))
        {
            continue;
        }
        if (flat_distance(other->position, victim->position) > 30.0f)
        {
            continue;
        }
        if (!is_combatant(other))
        {
            other->danger_position = victim->position;
            pl_behavior_actor_post_stimulus(&game->brains[other->brain_index], STIM_GUNFIRE, 10.0f);
            continue;
        }
        if (other->faction == victim->faction && killer != NULL &&
            combat_hostile(game, other, killer))
        {
            active_game = game;
            acquire(game, other, killer, pl_random_float_range(0.4f, 1.0f));
            other->target_unseen = 0.5f;
            active_game = NULL;
        }
    }
}

void ai_notify_grenade(game_t *const game, const entity_t *const grenade)
{
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const other = &game->entities[index];
        if (!entity_is_live(other) || other->kind != ENTITY_KIND_HUMAN || other->brain_index < 0)
        {
            continue;
        }
        if (flat_distance(other->position, grenade->position) > 16.0f)
        {
            continue;
        }
        other->danger_position = grenade->position;
        pl_behavior_actor_post_stimulus(&game->brains[other->brain_index], STIM_GRENADE, 2.8f);
    }
}

/* ========================================================================== */
/* Perception                                                                 */
/* ========================================================================== */

static bool can_see(const game_t *const game, const entity_t *const viewer,
                    const entity_t *const target)
{
    const float distance = flat_distance(viewer->position, target->position);
    if (distance > AI_SIGHT_RANGE)
    {
        return false;
    }
    /* Field of view, unless already fighting or very close. */
    if (target_of((entity_t *)viewer) == NULL && distance > 6.0f)
    {
        const Vector3 forward = yaw_forward(viewer->yaw);
        const float dot = ((target->position.x - viewer->position.x) * forward.x +
                           (target->position.z - viewer->position.z) * forward.z) /
                          (distance + 0.001f);
        if (dot < AI_SIGHT_FOV_COS)
        {
            return false;
        }
    }
    const Vector3 eye = human_eye(viewer);
    const Vector3 aim = target_point(target);
    if (city_line_clear(&game->city, eye, aim, BOX_FLAG_SHOTS))
    {
        return true;
    }
    /* A crouched target's head may still show over cover. */
    const Vector3 head =
    {
        target->position.x, target->position.y + human_height(target) - 0.1f,
                           target->position.z
                           }
                           ;
    return target->state != HUMAN_STATE_IN_VEHICLE &&
           city_line_clear(&game->city, eye, head, BOX_FLAG_SHOTS);
}

/* Which member of the crew this person watches: the one they are already
 * fighting, unless another is much closer. */
static entity_t *watched_player(game_t *const game, entity_t *const person)
{
    entity_t *const nearest = game_nearest_player(game, person->position, true);
    entity_t *const current = entity_from_handle(game, person->target);
    if (current == NULL || (current->flags & ENTITY_FLAG_PLAYER) == 0u || !human_alive(current) ||
        nearest == NULL || nearest == current)
    {
        return nearest;
    }
    const float to_current = flat_distance(person->position, current->position);
    const float to_nearest = flat_distance(person->position, nearest->position);
    if (to_nearest < to_current * 0.6f && can_see(game, person, nearest))
    {
        return nearest;
    }
    return current;
}

static void perceive(game_t *const game, entity_t *const person, entity_t *const player,
                     const float interval)
{
    person->bark_timer -= interval;
    if (person->alert_timer > 0.0f)
    {
        person->alert_timer -= interval;
    }
    if (!is_combatant(person) || player == NULL)
    {
        return;
    }

    /* Gang foot patrols take offense at anyone getting too close. */
    if ((person->flags & ENTITY_FLAG_WALKER) != 0u && (person->flags & ENTITY_FLAG_HOSTILE) == 0u &&
        player->state == HUMAN_STATE_ACTIVE &&
        flat_distance(person->position, player->position) < HOSTILE_PROXIMITY &&
        can_see(game, person, player))
    {
        person->idle_timer += interval;
        if (person->idle_timer > 1.5f)
        {
            person->flags |= ENTITY_FLAG_HOSTILE;
            bark(game, person, "This is our turf!");
        }
    }

    if (!combat_hostile(game, person, player))
    {
        person->target = ENTITY_HANDLE_NONE;
        person->target_visible = false;
        return;
    }

    const bool visible = can_see(game, person, player);
    person->target_visible = visible && target_of(person) != NULL;
    if (visible)
    {
        acquire(game, person, player, AI_REACTION_SECONDS / fmaxf(0.5f, person->accuracy));
        person->target_visible = true;
        if (person->faction == FACTION_POLICE)
        {
            heat_player_seen(game, player->position);
        }
    }
    else if (target_of(person) != NULL)
    {
        person->target_unseen += interval;
        if (person->target_unseen > AI_LOSE_TARGET_SECONDS)
        {
            person->target = ENTITY_HANDLE_NONE;
            person->alert_position = person->target_last_known;
            person->alert_timer = 8.0f;
            release_cover(person);
        }
    }
}

/* ========================================================================== */
/* Update                                                                     */
/* ========================================================================== */

void ai_update_all(game_t *const game, const float dt)
{
    active_game = game;
    int attached = 0;
    for (int index = 0; index < MAX_ENTITIES; ++index)
    {
        entity_t *const person = &game->entities[index];
        if (!entity_is_live(person) || person->kind != ENTITY_KIND_HUMAN ||
            (person->flags & ENTITY_FLAG_PLAYER) != 0u)
        {
            continue;
        }
        /* Drivers ride without a brain; they get one when they step out. */
        if (person->brain_index < 0)
        {
            if (!human_can_act(person) || attached >= 4 ||
                (person->flags & ENTITY_FLAG_CONTACT) != 0u)
            {
                continue;
            }
            ++attached;
            const ai_style_t style = person->faction == FACTION_NONE     ? AI_STYLE_CIVILIAN
                                     : person->faction == FACTION_POLICE ? AI_STYLE_POLICE
                                                                         : AI_STYLE_GRUNT;
            if (!ai_attach(game, person, style))
            {
                continue;
            }
            if (style == AI_STYLE_CIVILIAN)
            {
                person->danger_position = person->position;
                pl_behavior_actor_post_stimulus(&game->brains[person->brain_index], STIM_GUNFIRE,
                                                6.0f);
            }
        }
        if (!human_can_act(person))
        {
            person->ctl_fire = false;
            continue;
        }

        person->think_timer -= dt;
        person->repath_timer -= dt;
        person->cover_timer -= dt;
        if (person->think_timer <= 0.0f)
        {
            person->think_timer += AI_THINK_INTERVAL;
            perceive(game, person, watched_player(game, person), AI_THINK_INTERVAL);
        }

        pl_behavior_actor_t *const brain = &game->brains[person->brain_index];
        unsigned int tags = TAG_IDLE;
        if (target_of(person) != NULL)
        {
            tags = TAG_COMBAT;
        }
        else if (person->alert_timer > 0.0f)
        {
            tags = TAG_ALERT;
        }
        pl_behavior_actor_set_tags(brain, tags);
        if (tags != TAG_COMBAT)
        {
            person->target_visible = false;
        }

        /* Behaviors write fresh controls every step. */
        person->ctl_move = CLITERAL(Vector2)
        {
            0.0f, 0.0f
        }
        ;
        person->ctl_speed = 0.0f;
        person->ctl_fire = false;
        person->ctl_crouch = false;
        person->ctl_face_now = false;
        if (tags == TAG_IDLE)
        {
            person->aiming = false;
        }
        pl_behavior_actor_tick(brain, dt);
    }
    active_game = NULL;
}

const char *ai_debug_state(const game_t *const game, const entity_t *const person)
{
    if (person->brain_index < 0)
    {
        return "-";
    }
    const pl_behavior_actor_t *const brain = &game->brains[person->brain_index];
    int path[PL_BEHAVIOR_MAX_DEPTH];
    const int length = pl_behavior_actor_get_active_path(brain, path, PL_BEHAVIOR_MAX_DEPTH);
    if (length <= 0)
    {
        return "-";
    }
    return pl_behavior_get_node_name(brain->tree, path[length - 1]);
}
