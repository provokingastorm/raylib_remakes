/*
 * rig.c
 * ----------------------------------------------------------------------------
 * Procedural character rig (see rig.h).
 *
 * Pose space
 *   Poses are authored in a local space where the feet are at (0, 0), +x is
 *   the direction the character faces and +y is UP.  A scale 1.0 character
 *   is about 53 pixels tall.  Converting to the screen flips x by facing,
 *   flips y, multiplies by scale and adds the feet position.
 *
 * Only end points are posed (hip, chest, head, hands, feet).  Elbows and
 * knees are solved with two bone inverse kinematics, so every pose,
 * including the blends between them, keeps believable joints.
 *
 * Drawing runs twice: an outline pass (every part in ink, slightly thicker)
 * then a fill pass, which gives the whole figure one clean silhouette.
 * ----------------------------------------------------------------------------
 */

#include "rig.h"

#include <math.h>
#include <stddef.h>

#include "combat.h"
#include "config.h"

/* Bone lengths in pose units. */
#define UPPER_ARM_LENGTH     9.5f
#define FOREARM_LENGTH       9.5f
#define THIGH_LENGTH         12.5f
#define SHIN_LENGTH          12.5f
#define HEAD_RADIUS          6.2f
#define LIMB_THICKNESS       4.4f
#define TORSO_THICKNESS      9.5f
#define NECK_THICKNESS       3.6f
#define OUTLINE_PIXELS       2.0f
#define BACK_LIMB_SHADE      0.72f
#define INVULNERABLE_ALPHA   110

typedef struct rig_pose_s
{
    Vector2 hip;
    Vector2 chest;
    Vector2 head;
    Vector2 front_hand;
    Vector2 back_hand;
    Vector2 front_foot;
    Vector2 back_foot;
    float   weapon_angle;      /* local radians, used when overridden        */
    bool    weapon_override;   /* otherwise the weapon follows the forearm   */
} rig_pose_t;

typedef struct rig_canvas_s
{
    const rig_look_t *look;
    Vector2           feet;    /* screen position of the feet               */
    float             scale;
    int               facing;
    bool              flash;   /* hit flash: draw everything white          */
    unsigned char     alpha;
    float             time;    /* for hair sway and the like                */
} rig_canvas_t;

/* ========================================================================== */
/* Math helpers                                                               */
/* ========================================================================== */

static Vector2 v2(const float x, const float y)
{
    Vector2 result = { x, y };
    return result;
}

static Vector2 add(const Vector2 a, const Vector2 b)
{
    return v2(a.x + b.x, a.y + b.y);
}

static Vector2 lerp_v2(const Vector2 a, const Vector2 b, const float t)
{
    return v2(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
}

static float clamp01(const float t)
{
    return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
}

static float smooth(const float t)
{
    const float c = clamp01(t);
    return c * c * (3.0f - 2.0f * c);
}

static rig_pose_t lerp_pose(const rig_pose_t *const a, const rig_pose_t *const b,
                            const float t)
{
    rig_pose_t result = *a;
    result.hip = lerp_v2(a->hip, b->hip, t);
    result.chest = lerp_v2(a->chest, b->chest, t);
    result.head = lerp_v2(a->head, b->head, t);
    result.front_hand = lerp_v2(a->front_hand, b->front_hand, t);
    result.back_hand = lerp_v2(a->back_hand, b->back_hand, t);
    result.front_foot = lerp_v2(a->front_foot, b->front_foot, t);
    result.back_foot = lerp_v2(a->back_foot, b->back_foot, t);
    return result;
}

/* Two bone IK: where does the middle joint go so both bones fit?
 * bend_sign picks the side (+1 = counter clockwise of root->end). */
static Vector2 solve_joint(const Vector2 root, const Vector2 end,
                           const float first_length, const float second_length,
                           const float bend_sign)
{
    const Vector2 delta = v2(end.x - root.x, end.y - root.y);
    float distance = sqrtf(delta.x * delta.x + delta.y * delta.y);
    if (distance < 0.001f)
    {
        return v2(root.x, root.y - first_length);
    }
    const float reach = first_length + second_length;
    if (distance > reach)
    {
        distance = reach;
    }
    const Vector2 direction = v2(delta.x / distance, delta.y / distance);
    /* Law of cosines: distance along the line to the joint's foot point. */
    const float along = (first_length * first_length -
                         second_length * second_length + distance * distance) /
                        (2.0f * distance);
    const float height_squared = first_length * first_length - along * along;
    const float height = height_squared > 0.0f ? sqrtf(height_squared) : 0.0f;
    const Vector2 perpendicular = v2(-direction.y, direction.x);
    return v2(root.x + direction.x * along + perpendicular.x * height * bend_sign,
              root.y + direction.y * along + perpendicular.y * height * bend_sign);
}

/* ========================================================================== */
/* Poses                                                                      */
/* ========================================================================== */

static rig_pose_t pose_stance(const float time)
{
    const float breathe = sinf(time * 3.0f) * 0.6f;
    rig_pose_t pose;
    pose.hip = v2(0.0f, 24.0f);
    pose.chest = v2(1.0f, 40.0f + breathe);
    pose.head = v2(2.5f, 47.0f + breathe);
    pose.front_hand = v2(12.0f, 38.0f + breathe);
    pose.back_hand = v2(6.0f, 36.0f + breathe);
    pose.front_foot = v2(7.0f, 0.0f);
    pose.back_foot = v2(-6.0f, 0.0f);
    pose.weapon_angle = 0.0f;
    pose.weapon_override = false;
    return pose;
}

static rig_pose_t pose_walk(const float phase, const bool running)
{
    const float stride = running ? 10.0f : 6.5f;
    const float lift = running ? 6.0f : 3.0f;
    const float s = sinf(phase);
    const float c = cosf(phase);
    const float lean = running ? 5.0f : 1.5f;
    const float bob = fabsf(c) * (running ? 1.6f : 0.8f);

    rig_pose_t pose = pose_stance(0.0f);
    pose.hip = v2(0.0f, 23.5f + bob);
    pose.chest = v2(lean, 39.5f + bob);
    pose.head = v2(lean + 2.0f, 46.5f + bob);
    pose.front_foot = v2(stride * s + 1.0f, fmaxf(0.0f, c) * lift);
    pose.back_foot = v2(-stride * s - 1.0f, fmaxf(0.0f, -c) * lift);
    pose.front_hand = v2(lean + 8.0f - 5.0f * s, 34.0f + bob);
    pose.back_hand = v2(lean + 2.0f + 5.0f * s, 33.0f + bob);
    return pose;
}

static rig_pose_t pose_jump(const float vertical_speed)
{
    rig_pose_t pose = pose_stance(0.0f);
    if (vertical_speed > 0.0f)
    {
        pose.front_foot = v2(6.0f, 10.0f);
        pose.back_foot = v2(-5.0f, 12.0f);
        pose.front_hand = v2(10.0f, 46.0f);
        pose.back_hand = v2(-6.0f, 44.0f);
    }
    else
    {
        pose.front_foot = v2(5.0f, 3.0f);
        pose.back_foot = v2(-5.0f, 6.0f);
        pose.front_hand = v2(12.0f, 42.0f);
        pose.back_hand = v2(-8.0f, 40.0f);
    }
    return pose;
}

static rig_pose_t pose_hurt(void)
{
    rig_pose_t pose = pose_stance(0.0f);
    pose.chest = v2(-5.0f, 39.0f);
    pose.head = v2(-8.5f, 45.0f);
    pose.front_hand = v2(-1.0f, 46.0f);
    pose.back_hand = v2(-12.0f, 40.0f);
    pose.front_foot = v2(6.0f, 1.0f);
    pose.back_foot = v2(-3.0f, 0.0f);
    return pose;
}

static rig_pose_t pose_lying(void)
{
    rig_pose_t pose = pose_stance(0.0f);
    pose.hip = v2(-2.0f, 4.0f);
    pose.chest = v2(-18.0f, 5.0f);
    pose.head = v2(-26.0f, 6.0f);
    pose.front_hand = v2(-12.0f, 13.0f);
    pose.back_hand = v2(-25.0f, 2.0f);
    pose.front_foot = v2(17.0f, 4.0f);
    pose.back_foot = v2(15.0f, 1.0f);
    return pose;
}

static rig_pose_t pose_crouch(void)
{
    rig_pose_t pose = pose_stance(0.0f);
    pose.hip = v2(0.0f, 15.0f);
    pose.chest = v2(4.0f, 29.0f);
    pose.head = v2(6.5f, 35.5f);
    pose.front_hand = v2(11.0f, 20.0f);
    pose.back_hand = v2(3.0f, 18.0f);
    pose.front_foot = v2(8.0f, 0.0f);
    pose.back_foot = v2(-7.0f, 0.0f);
    return pose;
}

static rig_pose_t pose_cheer(const float time)
{
    const float bounce = fabsf(sinf(time * 5.0f)) * 2.0f;
    rig_pose_t pose = pose_stance(time);
    pose.hip.y += bounce;
    pose.chest = v2(0.0f, 40.0f + bounce);
    pose.head = v2(1.0f, 47.0f + bounce);
    pose.front_hand = v2(8.0f, 60.0f + bounce);
    pose.back_hand = v2(-7.0f, 58.0f + bounce);
    return pose;
}

/* Bends the stance into an attack.  `windup` grows during startup, `reach`
 * is 1 while active and eases back to 0 during recovery. */
static rig_pose_t pose_attack(const entity_t *const entity)
{
    const attack_def_t *const attack = combat_get_attack(entity->attack_id);
    float progress = 0.0f;
    const attack_phase_t phase = combat_get_phase(entity, &progress);
    float windup = 0.0f;
    float reach = 0.0f;
    if (phase == ATTACK_PHASE_STARTUP)
    {
        windup = smooth(progress);
    }
    else if (phase == ATTACK_PHASE_ACTIVE)
    {
        reach = 1.0f;
    }
    else if (phase == ATTACK_PHASE_RECOVERY)
    {
        reach = 1.0f - smooth(progress);
    }

    rig_pose_t pose = pose_stance(entity->anim_time);
    const float t = entity->state_time;

    switch (attack->pose)
    {
        case POSE_JAB:
            pose.front_hand = add(lerp_v2(v2(12.0f, 38.0f), v2(25.0f, 40.0f), reach),
                                  v2(-4.0f * windup, 0.0f));
            pose.chest.x += 1.5f * reach;
            break;

        case POSE_CROSS:
            pose.back_hand = add(lerp_v2(v2(6.0f, 36.0f), v2(26.0f, 40.0f), reach),
                                 v2(-5.0f * windup, 0.0f));
            pose.front_hand = v2(8.0f, 38.0f);
            pose.chest.x += 3.0f * reach;
            pose.head.x += 2.5f * reach;
            break;

        case POSE_HOOK:
            pose.front_hand = lerp_v2(lerp_v2(v2(12.0f, 38.0f), v2(-3.0f, 42.0f),
                                              windup),
                                      v2(23.0f, 42.0f), reach);
            pose.chest.x += 3.0f * reach - 2.0f * windup;
            pose.head.x += 3.0f * reach - 2.0f * windup;
            break;

        case POSE_KICK:
            pose.front_foot = add(lerp_v2(v2(7.0f, 0.0f), v2(27.0f, 22.0f), reach),
                                  v2(-1.0f * windup, 8.0f * windup));
            pose.chest.x -= 4.0f * reach;
            pose.head.x -= 4.5f * reach;
            pose.back_hand = v2(-6.0f, 38.0f);
            break;

        case POSE_HIGH_KICK:
            pose.front_foot = add(lerp_v2(v2(7.0f, 0.0f), v2(26.0f, 40.0f), reach),
                                  v2(2.0f * windup, 14.0f * windup));
            pose.chest = add(pose.chest, v2(-7.0f * reach, -2.0f * reach));
            pose.head = add(pose.head, v2(-8.0f * reach, -2.0f * reach));
            pose.back_hand = v2(-8.0f, 34.0f);
            break;

        case POSE_UPPERCUT:
            pose.hip.y -= 6.0f * windup;
            pose.chest.y -= 5.0f * windup;
            pose.head.y -= 5.0f * windup;
            pose.front_hand = lerp_v2(lerp_v2(v2(12.0f, 38.0f), v2(7.0f, 22.0f),
                                              windup),
                                      v2(13.0f, 65.0f), reach);
            pose.chest.x += 2.0f * reach;
            pose.head.x += 2.0f * reach;
            pose.back_foot = lerp_v2(pose.back_foot, v2(-4.0f, 8.0f), reach);
            break;

        case POSE_SPIN:
        {
            const float spin = t * 24.0f;
            const float swing = cosf(spin);
            pose.front_hand = v2(18.0f * swing, 39.0f);
            pose.back_hand = v2(-18.0f * swing, 38.0f);
            pose.front_foot = v2(20.0f * cosf(spin + 1.2f), 14.0f * reach + 1.0f);
            pose.chest.x = 2.0f * swing;
            pose.head.x = 3.0f * swing;
            break;
        }

        case POSE_SLAM:
        {
            const rig_pose_t raised = {
                .hip = v2(0.0f, 25.0f), .chest = v2(-3.0f, 41.0f),
                .head = v2(-1.0f, 48.0f), .front_hand = v2(3.0f, 63.0f),
                .back_hand = v2(-4.0f, 61.0f), .front_foot = v2(7.0f, 0.0f),
                .back_foot = v2(-6.0f, 0.0f),
            };
            const rig_pose_t smashed = {
                .hip = v2(0.0f, 14.0f), .chest = v2(8.0f, 28.0f),
                .head = v2(11.0f, 34.0f), .front_hand = v2(21.0f, 4.0f),
                .back_hand = v2(15.0f, 6.0f), .front_foot = v2(10.0f, 0.0f),
                .back_foot = v2(-9.0f, 0.0f),
            };
            pose = lerp_pose(&pose, &raised, windup);
            if (reach > 0.0f)
            {
                pose = lerp_pose(&pose, &smashed, reach);
            }
            break;
        }

        case POSE_THROW:
            pose.front_hand = lerp_v2(lerp_v2(v2(12.0f, 38.0f), v2(-12.0f, 52.0f),
                                              windup),
                                      v2(22.0f, 46.0f), reach);
            pose.chest.x += 3.0f * reach - 2.0f * windup;
            break;

        case POSE_CHARGE:
        {
            const float run = t * 20.0f;
            const float drive = windup > reach ? windup * 0.5f : reach;
            const rig_pose_t charging = pose_walk(run, true);
            pose = lerp_pose(&pose, &charging, drive);
            pose.chest = add(pose.chest, v2(7.0f * drive, -3.0f * drive));
            pose.head = add(pose.head, v2(9.0f * drive, -4.0f * drive));
            pose.front_hand = lerp_v2(pose.front_hand, v2(17.0f, 32.0f), drive);
            pose.back_hand = lerp_v2(pose.back_hand, v2(7.0f, 28.0f), drive);
            break;
        }

        case POSE_JUMP_KICK:
            pose.front_foot = lerp_v2(v2(6.0f, 10.0f), v2(26.0f, 8.0f),
                                      fmaxf(reach, 0.4f));
            pose.back_foot = v2(-4.0f, 14.0f);
            pose.chest = v2(-3.0f, 40.0f);
            pose.head = v2(-4.0f, 46.5f);
            pose.front_hand = v2(6.0f, 40.0f);
            pose.back_hand = v2(-6.0f, 44.0f);
            break;

        case POSE_DIVE_KICK:
            pose.front_foot = v2(20.0f, -6.0f);
            pose.back_foot = v2(-2.0f, 10.0f);
            pose.chest = v2(-6.0f, 38.0f);
            pose.head = v2(-8.5f, 44.0f);
            pose.front_hand = v2(0.0f, 42.0f);
            pose.back_hand = v2(-11.0f, 44.0f);
            break;

        case POSE_SLASH:
        {
            float cut = reach;
            if ((attack->flags & ATTACK_FLAG_MULTI_HIT) != 0u &&
                phase == ATTACK_PHASE_ACTIVE)
            {
                cut = 0.5f + 0.5f * sinf(t * 32.0f); /* frenzied slashing */
            }
            pose.front_hand = lerp_v2(lerp_v2(v2(12.0f, 38.0f), v2(5.0f, 56.0f),
                                              windup),
                                      v2(26.0f, 28.0f), cut);
            pose.chest.x += 3.0f * reach;
            pose.head.x += 3.0f * reach;
            pose.weapon_override = true;
            pose.weapon_angle = 1.4f - 2.2f * cut;
            break;
        }

        case POSE_SWING:
            pose.front_hand = lerp_v2(lerp_v2(v2(12.0f, 38.0f), v2(-10.0f, 54.0f),
                                              windup),
                                      v2(26.0f, 34.0f), reach);
            pose.chest.x += 4.0f * reach - 3.0f * windup;
            pose.head.x += 4.0f * reach - 3.0f * windup;
            pose.weapon_override = true;
            pose.weapon_angle = 2.3f * (1.0f - reach) * (0.4f + windup * 0.6f) -
                                0.5f * reach;
            break;

        case POSE_TAUNT:
            pose = pose_cheer(t);
            break;

        case POSE_SKATE:
        {
            const float glide = sinf(t * 14.0f);
            pose.hip = v2(0.0f, 20.0f);
            pose.chest = v2(12.0f, 32.0f);
            pose.head = v2(16.5f, 37.5f);
            pose.front_hand = v2(17.0f, 25.0f);
            pose.back_hand = v2(-10.0f, 31.0f);
            pose.front_foot = v2(8.0f + glide * 3.0f, 0.0f);
            pose.back_foot = v2(-15.0f - glide * 3.0f, 5.0f);
            break;
        }

        default:
            break;
    }
    return pose;
}

/* Chooses the pose for whatever the fighter is doing right now. */
static rig_pose_t pose_for_entity(const entity_t *const entity)
{
    switch (entity->state)
    {
        case FIGHTER_STATE_WALK:
            return pose_walk(entity->anim_time * 10.0f, false);
        case FIGHTER_STATE_RUN:
            return pose_walk(entity->anim_time * 16.0f, true);
        case FIGHTER_STATE_JUMP:
            return pose_jump(entity->vz);
        case FIGHTER_STATE_DROP_IN:
        {
            rig_pose_t pose = pose_jump(entity->vz);
            pose.front_hand = v2(8.0f, 56.0f);
            pose.back_hand = v2(-5.0f, 54.0f);
            return pose;
        }
        case FIGHTER_STATE_ATTACK:
            return pose_attack(entity);
        case FIGHTER_STATE_HURT:
            return pose_hurt();
        case FIGHTER_STATE_KNOCKED:
        {
            const rig_pose_t hurt = pose_hurt();
            const rig_pose_t lying = pose_lying();
            return lerp_pose(&hurt, &lying, smooth(entity->state_time * 3.0f));
        }
        case FIGHTER_STATE_DOWN:
        case FIGHTER_STATE_DEAD:
            return pose_lying();
        case FIGHTER_STATE_GETUP:
        {
            const float t = entity->state_time / GETUP_SECONDS;
            const rig_pose_t lying = pose_lying();
            const rig_pose_t crouch = pose_crouch();
            const rig_pose_t stand = pose_stance(entity->anim_time);
            if (t < 0.5f)
            {
                return lerp_pose(&lying, &crouch, smooth(t * 2.0f));
            }
            return lerp_pose(&crouch, &stand, smooth((t - 0.5f) * 2.0f));
        }
        case FIGHTER_STATE_DODGE:
            return pose_crouch();
        case FIGHTER_STATE_IDLE:
        default:
            return pose_stance(entity->anim_time);
    }
}

/* ========================================================================== */
/* Drawing primitives                                                         */
/* ========================================================================== */

static Vector2 to_screen(const rig_canvas_t *const canvas, const Vector2 local)
{
    return v2(canvas->feet.x + local.x * (float)canvas->facing * canvas->scale,
              canvas->feet.y - local.y * canvas->scale);
}

static Color shade(const Color color, const float factor)
{
    Color result = color;
    result.r = (unsigned char)((float)color.r * factor);
    result.g = (unsigned char)((float)color.g * factor);
    result.b = (unsigned char)((float)color.b * factor);
    return result;
}

/* Final color for a part in the current pass. */
static Color ink_or(const rig_canvas_t *const canvas, const bool outline_pass,
                    const Color color)
{
    Color result = outline_pass ? COLOR_INK : (canvas->flash ? WHITE : color);
    result.a = canvas->alpha;
    return result;
}

/* A limb segment: a thick line with round caps, in local coordinates. */
static void capsule(const rig_canvas_t *const canvas, const bool outline_pass,
                    const Vector2 a, const Vector2 b, const float thickness,
                    const Color color)
{
    const Vector2 sa = to_screen(canvas, a);
    const Vector2 sb = to_screen(canvas, b);
    const float width = thickness * canvas->scale +
                        (outline_pass ? OUTLINE_PIXELS : 0.0f);
    const Color final_color = ink_or(canvas, outline_pass, color);
    DrawLineEx(sa, sb, width, final_color);
    DrawCircleV(sa, width * 0.5f, final_color);
    DrawCircleV(sb, width * 0.5f, final_color);
}

static void dot(const rig_canvas_t *const canvas, const bool outline_pass,
                const Vector2 center, const float radius, const Color color)
{
    DrawCircleV(to_screen(canvas, center),
                radius * canvas->scale + (outline_pass ? OUTLINE_PIXELS * 0.5f : 0.0f),
                ink_or(canvas, outline_pass, color));
}

/* ========================================================================== */
/* Body parts                                                                 */
/* ========================================================================== */

static void draw_leg(const rig_canvas_t *const canvas, const bool outline_pass,
                     const Vector2 hip, const Vector2 foot, const float shade_by)
{
    const rig_look_t *const look = canvas->look;
    const float bulk = look->bulk;
    const Vector2 knee = solve_joint(hip, foot, THIGH_LENGTH, SHIN_LENGTH, 1.0f);
    const Color pants = shade(look->bottom, shade_by);
    const Color shoes = shade(look->shoes, shade_by);

    capsule(canvas, outline_pass, hip, knee, LIMB_THICKNESS * bulk, pants);
    capsule(canvas, outline_pass, knee, foot, LIMB_THICKNESS * 0.9f * bulk, pants);
    capsule(canvas, outline_pass, add(foot, v2(-1.0f, 0.5f)),
            add(foot, v2(4.0f, 0.5f)), 3.6f, shoes);
    if (look->skates)
    {
        const Color wheel = shade(look->accent, shade_by);
        dot(canvas, outline_pass, add(foot, v2(-0.5f, -2.0f)), 1.6f, wheel);
        dot(canvas, outline_pass, add(foot, v2(3.5f, -2.0f)), 1.6f, wheel);
    }
}

static Vector2 shoulder_of(const rig_pose_t *const pose)
{
    return add(pose->chest, v2(0.0f, -2.0f));
}

static void draw_arm(const rig_canvas_t *const canvas, const bool outline_pass,
                     const Vector2 shoulder, const Vector2 hand,
                     const float shade_by)
{
    const rig_look_t *const look = canvas->look;
    const float bulk = look->bulk;
    const Vector2 elbow =
        solve_joint(shoulder, hand, UPPER_ARM_LENGTH, FOREARM_LENGTH, -1.0f);
    capsule(canvas, outline_pass, shoulder, elbow, LIMB_THICKNESS * bulk,
            shade(look->top, shade_by));
    capsule(canvas, outline_pass, elbow, hand, LIMB_THICKNESS * 0.85f * bulk,
            shade(look->skin, shade_by));
    const Color fist = look->gloves ? look->accent : look->skin;
    dot(canvas, outline_pass, hand, 2.6f * sqrtf(bulk), shade(fist, shade_by));
}

static void draw_torso(const rig_canvas_t *const canvas, const bool outline_pass,
                       const rig_pose_t *const pose)
{
    const rig_look_t *const look = canvas->look;
    const float bulk = look->bulk;
    capsule(canvas, outline_pass, add(pose->hip, v2(0.0f, 2.0f)), pose->chest,
            TORSO_THICKNESS * bulk, look->top);
    dot(canvas, outline_pass, pose->hip, 4.8f * bulk, look->bottom);
    if (!outline_pass)
    {
        /* Jacket stripe / vest trim down the front. */
        const Vector2 top = add(pose->chest, v2(2.5f * bulk, -1.0f));
        const Vector2 bottom = lerp_v2(pose->chest, pose->hip, 0.7f);
        capsule(canvas, false, top, add(bottom, v2(2.5f * bulk, 0.0f)), 1.6f,
                look->top_accent);
    }
}

static void draw_weapon(const rig_canvas_t *const canvas, const bool outline_pass,
                        const rig_pose_t *const pose)
{
    const rig_look_t *const look = canvas->look;
    if (look->weapon == WEAPON_NONE)
    {
        return;
    }

    float angle = pose->weapon_angle;
    if (!pose->weapon_override)
    {
        const Vector2 elbow = solve_joint(shoulder_of(pose), pose->front_hand,
                                          UPPER_ARM_LENGTH, FOREARM_LENGTH, -1.0f);
        angle = atan2f(pose->front_hand.y - elbow.y, pose->front_hand.x - elbow.x);
    }
    const Vector2 direction = v2(cosf(angle), sinf(angle));
    const Vector2 hand = pose->front_hand;

    switch (look->weapon)
    {
        case WEAPON_KNIFE:
        {
            const Vector2 guard = add(hand, v2(direction.x * 2.0f, direction.y * 2.0f));
            const Vector2 tip = add(hand, v2(direction.x * 9.0f, direction.y * 9.0f));
            capsule(canvas, outline_pass, hand, guard, 2.2f, (Color){ 60, 40, 30, 255 });
            capsule(canvas, outline_pass, guard, tip, 1.6f, (Color){ 220, 225, 235, 255 });
            break;
        }
        case WEAPON_BOTTLE:
        {
            const Vector2 neck = add(hand, v2(direction.x * 3.0f, direction.y * 3.0f));
            const Vector2 base = add(hand, v2(-direction.x * 4.0f, -direction.y * 4.0f));
            capsule(canvas, outline_pass, base, hand, 3.2f, (Color){ 70, 170, 90, 255 });
            capsule(canvas, outline_pass, hand, neck, 1.6f, (Color){ 70, 170, 90, 255 });
            break;
        }
        case WEAPON_PIPE:
        {
            const Vector2 back = add(hand, v2(-direction.x * 3.0f, -direction.y * 3.0f));
            const Vector2 tip = add(hand, v2(direction.x * 20.0f, direction.y * 20.0f));
            capsule(canvas, outline_pass, back, tip, 2.8f, (Color){ 150, 156, 166, 255 });
            break;
        }
        case WEAPON_CANE:
        {
            const Vector2 tip = add(hand, v2(direction.x * 20.0f, direction.y * 20.0f));
            capsule(canvas, outline_pass, hand, tip, 2.2f, (Color){ 70, 40, 30, 255 });
            dot(canvas, outline_pass, hand, 2.0f, COLOR_GOLD);
            break;
        }
        case WEAPON_CHAIN:
        {
            /* Links sag under gravity, more the further from the hand. */
            for (int link = 1; link <= 6; ++link)
            {
                const float along = (float)link * 4.0f;
                const float sag = (float)(link * link) * 0.35f;
                const Vector2 center = add(hand, v2(direction.x * along,
                                                    direction.y * along - sag));
                dot(canvas, outline_pass, center, 1.6f, (Color){ 170, 170, 180, 255 });
            }
            break;
        }
        default:
            break;
    }
}

/* Hair, headwear and face.  Works in screen space around the head center
 * because sectors and flips are easier there. */
static void draw_head(const rig_canvas_t *const canvas, const bool outline_pass,
                      const rig_pose_t *const pose)
{
    const rig_look_t *const look = canvas->look;
    const float s = canvas->scale;
    const float f = (float)canvas->facing;
    const Vector2 center = to_screen(canvas, pose->head);
    const float grow = outline_pass ? 1.0f : 0.0f;
    const float radius = HEAD_RADIUS * s;
    const Color hair = ink_or(canvas, outline_pass, look->hair);
    const Color hat = ink_or(canvas, outline_pass, look->accent);

    capsule(canvas, outline_pass, pose->chest, pose->head, NECK_THICKNESS,
            look->skin);
    DrawCircleV(center, radius + grow, ink_or(canvas, outline_pass, look->skin));

    /* ---- Hair ---- */
    const Vector2 back_of_head = v2(center.x - f * 3.2f * s, center.y + 0.5f * s);
    switch (look->hair_style)
    {
        case HAIR_SHORT:
            DrawCircleSector(v2(center.x - f * 0.6f * s, center.y - 0.4f * s),
                             radius + 0.6f * s + grow, 180.0f, 360.0f, 12, hair);
            DrawCircleV(back_of_head, 3.4f * s + grow, hair);
            break;
        case HAIR_SPIKY:
            DrawCircleSector(center, radius + 0.5f * s + grow, 180.0f, 360.0f, 12,
                             hair);
            for (int spike = 0; spike < 3; ++spike)
            {
                const float x = center.x + f * (2.0f - 3.5f * (float)spike) * s;
                const Vector2 tip = v2(x - f * 3.0f * s, center.y - radius - 5.0f * s - grow);
                const Vector2 a = v2(x - 2.4f * s - grow, center.y - radius + 2.0f * s);
                const Vector2 b = v2(x + 2.4f * s + grow, center.y - radius + 2.0f * s);
                DrawTriangle(tip, a, b, hair);
                DrawTriangle(tip, b, a, hair);
            }
            DrawCircleV(back_of_head, 3.0f * s + grow, hair);
            break;
        case HAIR_MOHAWK:
            for (int fin = 0; fin < 4; ++fin)
            {
                const float x = center.x + f * (2.5f - 2.6f * (float)fin) * s;
                const Vector2 tip = v2(x - f * 1.5f * s, center.y - radius - 6.0f * s - grow);
                const Vector2 a = v2(x - 1.8f * s - grow, center.y - radius + 1.5f * s);
                const Vector2 b = v2(x + 1.8f * s + grow, center.y - radius + 1.5f * s);
                DrawTriangle(tip, a, b, hair);
                DrawTriangle(tip, b, a, hair);
            }
            break;
        case HAIR_PONYTAIL:
        {
            DrawCircleSector(center, radius + 0.6f * s + grow, 180.0f, 360.0f, 12,
                             hair);
            const float sway = sinf(canvas->time * 6.0f) * 1.5f * s;
            const Vector2 root = v2(center.x - f * 5.0f * s, center.y - 2.0f * s);
            const Vector2 tip = v2(center.x - f * 11.0f * s, center.y + 4.0f * s + sway);
            DrawLineEx(root, tip, 3.2f * s + grow * 2.0f, hair);
            DrawCircleV(tip, 1.6f * s + grow, hair);
            break;
        }
        case HAIR_LONG:
            DrawCircleSector(center, radius + 0.8f * s + grow, 180.0f, 360.0f, 12,
                             hair);
            DrawLineEx(v2(center.x - f * 3.0f * s, center.y - 3.0f * s),
                       v2(center.x - f * 5.0f * s, center.y + 10.0f * s),
                       7.0f * s + grow * 2.0f, hair);
            break;
        case HAIR_NONE:
        default:
            if (!outline_pass && !canvas->flash)
            {
                Color shine = shade(look->skin, 1.2f);
                shine.a = canvas->alpha;
                DrawCircleV(v2(center.x - f * 1.5f * s, center.y - 3.5f * s),
                            1.5f * s, shine);
            }
            break;
    }

    /* ---- Headwear ---- */
    switch (look->headwear)
    {
        case HEADWEAR_HEADBAND:
            if (!outline_pass)
            {
                DrawLineEx(v2(center.x - radius, center.y - 2.0f * s),
                           v2(center.x + radius, center.y - 2.5f * s), 2.2f * s,
                           hat);
                const float flutter = sinf(canvas->time * 9.0f) * 1.5f * s;
                const Vector2 knot = v2(center.x - f * radius, center.y - 2.0f * s);
                DrawLineEx(knot, v2(knot.x - f * 6.0f * s, knot.y + 1.0f * s + flutter),
                           1.6f * s, hat);
                DrawLineEx(knot, v2(knot.x - f * 5.0f * s, knot.y + 4.0f * s - flutter),
                           1.6f * s, hat);
            }
            break;
        case HEADWEAR_CAP:
            DrawCircleSector(v2(center.x, center.y - 0.5f * s), radius + 0.9f * s + grow,
                             180.0f, 360.0f, 12, hat);
            DrawLineEx(v2(center.x + f * 2.0f * s, center.y - 2.6f * s),
                       v2(center.x + f * (radius + 4.5f * s), center.y - 2.0f * s),
                       2.2f * s + grow * 2.0f, hat);
            break;
        case HEADWEAR_BEANIE:
            DrawCircleSector(v2(center.x, center.y - 1.0f * s), radius + 1.3f * s + grow,
                             180.0f, 360.0f, 12, hat);
            if (!outline_pass)
            {
                DrawLineEx(v2(center.x - radius - 1.0f * s, center.y - 1.6f * s),
                           v2(center.x + radius + 1.0f * s, center.y - 1.6f * s),
                           2.4f * s, ink_or(canvas, false, shade(look->accent, 0.75f)));
            }
            break;
        case HEADWEAR_HELMET:
            DrawCircleSector(v2(center.x, center.y - 0.8f * s), radius + 1.7f * s + grow,
                             180.0f, 360.0f, 14, hat);
            if (!outline_pass)
            {
                DrawLineEx(v2(center.x - f * 1.0f * s, center.y - radius - 2.0f * s),
                           v2(center.x - f * 6.0f * s, center.y - 2.0f * s), 1.6f * s,
                           ink_or(canvas, false, look->top));
            }
            break;
        case HEADWEAR_FEDORA:
            DrawRectangleRec((Rectangle){ center.x - radius * 0.85f - grow,
                                          center.y - radius - 6.0f * s - grow,
                                          radius * 1.7f + grow * 2.0f,
                                          6.5f * s + grow * 2.0f },
                             hat);
            DrawLineEx(v2(center.x - radius - 4.0f * s, center.y - radius + 0.6f * s),
                       v2(center.x + radius + 4.0f * s, center.y - radius + 0.6f * s),
                       2.2f * s + grow * 2.0f, hat);
            if (!outline_pass)
            {
                DrawRectangleRec((Rectangle){ center.x - radius * 0.85f,
                                              center.y - radius - 1.6f * s,
                                              radius * 1.7f, 1.4f * s },
                                 ink_or(canvas, false, look->top_accent));
            }
            break;
        case HEADWEAR_NONE:
        default:
            break;
    }

    /* ---- Face (fill pass only) ---- */
    if (outline_pass)
    {
        return;
    }
    if (look->beard)
    {
        DrawCircleSector(v2(center.x + f * 1.2f * s, center.y + 0.8f * s),
                         radius * 0.92f, 0.0f, 180.0f, 10, hair);
    }
    const Color ink = ink_or(canvas, true, COLOR_INK);
    if (look->sunglasses)
    {
        const float x = f > 0.0f ? center.x + 0.6f * s : center.x - 6.6f * s;
        DrawRectangleRec((Rectangle){ x, center.y - 2.4f * s, 6.0f * s, 2.4f * s },
                         ink);
    }
    else
    {
        DrawRectangleRec((Rectangle){ center.x + f * 3.4f * s - 0.8f * s,
                                      center.y - 2.2f * s, 1.6f * s, 2.2f * s },
                         ink);
    }
}

/* Draws one complete figure: outline pass, then fill pass. */
static void draw_figure(const rig_canvas_t *const canvas,
                        const rig_pose_t *const pose)
{
    const Vector2 shoulder = shoulder_of(pose);
    for (int pass = 0; pass < 2; ++pass)
    {
        const bool outline_pass = pass == 0;
        draw_leg(canvas, outline_pass, pose->hip, pose->back_foot, BACK_LIMB_SHADE);
        draw_arm(canvas, outline_pass, shoulder, pose->back_hand, BACK_LIMB_SHADE);
        draw_torso(canvas, outline_pass, pose);
        draw_leg(canvas, outline_pass, pose->hip, pose->front_foot, 1.0f);
        draw_head(canvas, outline_pass, pose);
        draw_weapon(canvas, outline_pass, pose);
        draw_arm(canvas, outline_pass, shoulder, pose->front_hand, 1.0f);
    }
}

/* ========================================================================== */
/* Public API                                                                 */
/* ========================================================================== */

void rig_draw_entity(const entity_t *const entity, const rig_look_t *const look,
                     const Vector2 feet)
{
    /* Defeated enemies blink out. */
    if (entity->state == FIGHTER_STATE_DEAD && entity->kind == ENTITY_KIND_ENEMY &&
        entity->death_timer > DEAD_DOWN_SECONDS &&
        fmodf(entity->death_timer, 0.1f) < 0.05f)
    {
        return;
    }

    rig_canvas_t canvas;
    canvas.look = look;
    canvas.feet = feet;
    canvas.scale = entity->scale;
    canvas.facing = entity->facing >= 0 ? 1 : -1;
    canvas.flash = entity->hit_flash_time > 0.0f;
    canvas.alpha = 255;
    canvas.time = entity->anim_time;
    if (entity->invulnerable_time > 0.0f &&
        fmodf(entity->anim_time, 0.12f) < 0.06f)
    {
        canvas.alpha = INVULNERABLE_ALPHA;
    }

    /* Shudder while frozen in hitstop after taking a hit. */
    if (entity->hitstop_time > 0.0f &&
        (entity->state == FIGHTER_STATE_HURT ||
         entity->state == FIGHTER_STATE_KNOCKED))
    {
        canvas.feet.x += sinf(entity->anim_time * 120.0f) * HITSTOP_SHAKE_PIXELS;
    }

    const rig_pose_t pose = pose_for_entity(entity);
    draw_figure(&canvas, &pose);
}

void rig_draw_showcase(const rig_look_t *const look, const Vector2 feet,
                       const float scale, const int facing, const float time,
                       const bool cheering)
{
    rig_canvas_t canvas;
    canvas.look = look;
    canvas.feet = feet;
    canvas.scale = scale;
    canvas.facing = facing >= 0 ? 1 : -1;
    canvas.flash = false;
    canvas.alpha = 255;
    canvas.time = time;

    const rig_pose_t pose = cheering ? pose_cheer(time) : pose_stance(time);
    draw_figure(&canvas, &pose);
}
