/*
 * models.c
 * ----------------------------------------------------------------------------
 * People, cars and pickups built from unit meshes (see models.h).
 *
 * Matrices compose left to right in raylib order: a part's transform is
 *   scale * place-in-limb * limb rotation * pivot * body
 * where `body` is the entity's yaw and position.  In body space +z is
 * forward, so a rotation of -pi/2 about X swings a hanging arm straight
 * out in front.
 * ----------------------------------------------------------------------------
 */

#include "models.h"

#include <math.h>

#include "raymath.h"

#include "game.h"
#include "human.h"
#include "vehicle.h"
#include "weapon.h"

static Color mix_color(const Color a, const Color b, const float t)
{
    const float u = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return CLITERAL(Color)
    {
        (unsigned char)((float)a.r + ((float)b.r - (float)a.r) * u),
                            (unsigned char)((float)a.g + ((float)b.g - (float)a.g) * u),
                            (unsigned char)((float)a.b + ((float)b.b - (float)a.b) * u), 255
                            }
                            ;
}

static Color darker(const Color color, const float factor)
{
    return CLITERAL(Color)
    {
        (unsigned char)((float)color.r * factor),
                            (unsigned char)((float)color.g * factor),
                            (unsigned char)((float)color.b * factor), color.a
                            }
                            ;
}

/* A box of `size` hanging from (or standing on) a pivot.  `local` places
 * the box relative to the pivot in units of its own size, so (0, -1, 0)
 * hangs it straight down. */
static Matrix limb(const Vector3 size, const Vector3 local, const float rot_x, const Vector3 pivot,
                   const Matrix body)
{
    Matrix m = MatrixScale(size.x, size.y, size.z);
    m = MatrixMultiply(m, MatrixTranslate(local.x * size.x, local.y * size.y, local.z * size.z));
    m = MatrixMultiply(m, MatrixRotateX(rot_x));
    m = MatrixMultiply(m, MatrixTranslate(pivot.x, pivot.y, pivot.z));
    return MatrixMultiply(m, body);
}

static void cube(const game_t *const game, const Matrix transform, const Color color)
{
    render_draw_mesh(game, game->render.unit_cube, transform, color);
}

static void glow_cube(const game_t *const game, const Matrix transform, const Color color)
{
    render_draw_mesh(game, game->render.unit_cube_glow, transform, color);
}

/* ========================================================================== */
/* People                                                                     */
/* ========================================================================== */

static Vector3 gun_size(const weapon_id_t weapon)
{
    switch (weapon)
    {
    case WEAPON_SMG:
        return CLITERAL(Vector3)
        {
            0.07f, 0.16f, 0.42f
        }
        ;
    case WEAPON_SHOTGUN:
        return CLITERAL(Vector3)
        {
            0.07f, 0.11f, 0.85f
        }
        ;
    case WEAPON_RIFLE:
        return CLITERAL(Vector3)
        {
            0.07f, 0.14f, 0.82f
        }
        ;
    case WEAPON_GRENADE:
        return CLITERAL(Vector3)
        {
            0.12f, 0.14f, 0.12f
        }
        ;
    default:
        return CLITERAL(Vector3)
        {
            0.06f, 0.12f, 0.24f
        }
        ;
    }
}

/* A box from `from` toward `to`, `width` x `height` thick. */
static void beam(const game_t *const game, const Vector3 from, const Vector3 to, const float width,
                 const float height, const Color color)
{
    const Vector3 d = { to.x - from.x, to.y - from.y, to.z - from.z };
    const float length = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    if (length < 0.01f)
    {
        return;
    }
    const float yaw = atan2f(d.x, d.z);
    const float pitch = -asinf(d.y / length);
    Matrix m = MatrixScale(width, height, length);
    m = MatrixMultiply(m, MatrixTranslate(0.0f, -height * 0.5f, length * 0.5f));
    m = MatrixMultiply(m, MatrixRotateX(pitch));
    m = MatrixMultiply(m, MatrixRotateY(yaw));
    m = MatrixMultiply(m, MatrixTranslate(from.x, from.y, from.z));
    cube(game, m, color);
}

void models_draw_window_gun(const game_t *const game, const entity_t *const person)
{
    Vector3 window;
    Vector3 muzzle;
    if (!weapon_window(game, person, true, &window, &muzzle))
    {
        return;
    }
    const Vector3 d = { muzzle.x - window.x, muzzle.y - window.y, muzzle.z - window.z };
    const Vector3 grip = { window.x + d.x * 0.6f, window.y + d.y * 0.6f, window.z + d.z * 0.6f };
    beam(game, window, grip, 0.13f, 0.13f, person->shirt);                    /* sleeve */
    const Vector3 gun = gun_size(person->weapon);
    const Vector3 tip = { grip.x + d.x / 0.55f * gun.z, grip.y + d.y / 0.55f * gun.z,
                          grip.z + d.z / 0.55f * gun.z };
    beam(game, grip, tip, gun.x, gun.y, CLITERAL(Color){ 30, 30, 34, 255 });  /* gun */
    if (person->muzzle_timer > 0.0f)
    {
        Matrix flash = MatrixScale(0.22f, 0.22f, 0.22f);
        flash = MatrixMultiply(flash, MatrixTranslate(tip.x, tip.y - 0.11f, tip.z));
        glow_cube(game, flash, CLITERAL(Color){ 255, 210, 120, 255 });
    }
}

void models_draw_human(const game_t *const game, const entity_t *const person)
{
    const Vector3 position = entity_lerp_position(person, game->alpha);
    const bool fallen = person->state == HUMAN_STATE_DEAD || person->state == HUMAN_STATE_KNOCKED ||
                        person->fall_angle > 0.01f;
    Matrix body;
    if (fallen)
    {
        const float lift = 0.14f * sinf(person->fall_angle);
        body = MatrixMultiply(MatrixRotateX(person->fall_angle), MatrixRotateY(person->fall_yaw));
        body = MatrixMultiply(body, MatrixTranslate(position.x, position.y + lift, position.z));
    }
    else
    {
        const float yaw = entity_lerp_yaw(person, game->alpha);
        body =
            MatrixMultiply(MatrixRotateY(yaw), MatrixTranslate(position.x, position.y, position.z));
    }

    const float flash = person->hit_flash > 0.0f ? person->hit_flash / 0.15f : 0.0f;
    const Color red =
    {
        230, 40, 30, 255
    }
    ;
    const Color shirt = mix_color(person->shirt, red, flash * 0.7f);
    const Color pants = person->pants;
    const Color skin = mix_color(person->skin, red, flash * 0.5f);

    const bool crouch = person->crouching && !fallen;
    const float speed = fallen ? 0.0f : person->move_speed;
    const float stride = fminf(speed / 4.5f, 1.0f);
    const float swing = sinf(person->anim_phase) * 0.65f * stride;
    const float hip = crouch ? 0.55f : 0.92f;
    const float leg_length = crouch ? 0.62f : 0.92f;
    const float lean = crouch ? 0.30f : fminf(speed * 0.035f, 0.25f);

    /* Legs. */
    const float leg_rest = crouch ? -0.55f : 0.0f;
    cube(game,
         limb(CLITERAL(Vector3)
         {
             0.19f, leg_length, 0.22f
         }
         , CLITERAL(Vector3)
         {
             0.0f, -1.0f, 0.0f
         }
         ,
              leg_rest - swing, CLITERAL(Vector3)
              {
                  0.11f, hip, 0.0f
              }
              , body),
         pants);
    cube(game,
         limb(CLITERAL(Vector3)
         {
             0.19f, leg_length, 0.22f
         }
         , CLITERAL(Vector3)
         {
             0.0f, -1.0f, 0.0f
         }
         ,
              leg_rest + swing, CLITERAL(Vector3)
              {
                  -0.11f, hip, 0.0f
              }
              , body),
         pants);
    /* Shoes. */
    const Color shoe =
    {
        30, 28, 26, 255
    }
    ;
    cube(game,
         limb(CLITERAL(Vector3)
         {
             0.2f, 0.1f, 0.3f
         }
         , CLITERAL(Vector3)
         {
             0.0f, 0.0f, 0.15f
         }
         , 0.0f,
              CLITERAL(Vector3)
              {
                  0.11f, 0.0f, -sinf(-swing) * 0.4f
              }
              , body),
         shoe);
    cube(game,
         limb(CLITERAL(Vector3)
         {
             0.2f, 0.1f, 0.3f
         }
         , CLITERAL(Vector3)
         {
             0.0f, 0.0f, 0.15f
         }
         , 0.0f,
              CLITERAL(Vector3)
              {
                  -0.11f, 0.0f, -sinf(swing) * 0.4f
              }
              , body),
         shoe);

    /* Torso leans from the hips. */
    const Matrix torso_frame =
        MatrixMultiply(MatrixMultiply(MatrixRotateX(lean), MatrixTranslate(0.0f, hip, 0.0f)), body);
    const float torso_height = crouch ? 0.55f : 0.6f;
    cube(game,
         limb(CLITERAL(Vector3)
         {
             0.44f, torso_height, 0.25f
         }
         ,
              CLITERAL(Vector3)
              {
                  0.0f, 0.0f, 0.0f
              }
              , 0.0f, CLITERAL(Vector3)
              {
                  0.0f, 0.0f, 0.0f
              }
              ,
              torso_frame),
         shirt);
    if (person->outfit == 1)
    {
        /* Jacket: open front showing a lighter shirt. */
        cube(game,
             limb(CLITERAL(Vector3)
             {
                 0.14f, torso_height - 0.06f, 0.02f
             }
             ,
                  CLITERAL(Vector3)
                  {
                      0.0f, 0.0f, 0.0f
                  }
                  , 0.0f,
                  CLITERAL(Vector3)
                  {
                      0.0f, 0.03f, 0.125f
                  }
                  , torso_frame),
             CLITERAL(Color)
             {
                 220, 216, 206, 255
             }
             );
    }
    /* Belt. */
    cube(game,
         limb(CLITERAL(Vector3)
         {
             0.45f, 0.06f, 0.26f
         }
         , CLITERAL(Vector3)
         {
             0.0f, 0.0f, 0.0f
         }
         , 0.0f,
              CLITERAL(Vector3)
              {
                  0.0f, 0.0f, 0.0f
              }
              , torso_frame),
         darker(pants, 0.6f));

    /* Head. */
    const float neck = torso_height + 0.02f;
    cube(game,
         limb(CLITERAL(Vector3)
         {
             0.23f, 0.26f, 0.24f
         }
         , CLITERAL(Vector3)
         {
             0.0f, 0.0f, 0.0f
         }
         , 0.0f,
              CLITERAL(Vector3)
              {
                  0.0f, neck, 0.0f
              }
              , torso_frame),
         skin);
    switch (person->outfit)
    {
    case 2: /* cap with a brim */
        cube(game,
             limb(CLITERAL(Vector3)
             {
                 0.25f, 0.09f, 0.26f
             }
             , CLITERAL(Vector3)
             {
                 0.0f, 0.0f, 0.0f
             }
             ,
                  0.0f, CLITERAL(Vector3)
                  {
                      0.0f, neck + 0.22f, 0.0f
                  }
                  , torso_frame),
             person->hair);
        cube(game,
             limb(CLITERAL(Vector3)
             {
                 0.22f, 0.03f, 0.12f
             }
             , CLITERAL(Vector3)
             {
                 0.0f, 0.0f, 0.0f
             }
             ,
                  0.0f, CLITERAL(Vector3)
                  {
                      0.0f, neck + 0.22f, 0.17f
                  }
                  , torso_frame),
             person->hair);
        break;
    case 3: /* bandana over hair */
        cube(game,
             limb(CLITERAL(Vector3)
             {
                 0.25f, 0.07f, 0.26f
             }
             , CLITERAL(Vector3)
             {
                 0.0f, 0.0f, 0.0f
             }
             ,
                  0.0f, CLITERAL(Vector3)
                  {
                      0.0f, neck + 0.2f, 0.0f
                  }
                  , torso_frame),
             person->hair);
        break;
    default:
        cube(game,
             limb(CLITERAL(Vector3)
             {
                 0.25f, 0.07f, 0.26f
             }
             , CLITERAL(Vector3)
             {
                 0.0f, 0.0f, 0.0f
             }
             ,
                  0.0f, CLITERAL(Vector3)
                  {
                      0.0f, neck + 0.22f, -0.01f
                  }
                  , torso_frame),
             person->hair);
        cube(game,
             limb(CLITERAL(Vector3)
             {
                 0.25f, 0.16f, 0.05f
             }
             , CLITERAL(Vector3)
             {
                 0.0f, 0.0f, 0.0f
             }
             ,
                  0.0f, CLITERAL(Vector3)
                  {
                      0.0f, neck + 0.12f, -0.12f
                  }
                  , torso_frame),
             person->hair);
        break;
    }

    /* Arms: swinging, or up and aiming. */
    const bool armed = person->weapon != WEAPON_NONE;
    const bool aiming = armed && !fallen && (person->aiming || person->muzzle_timer > -0.4f) &&
                        person->state == HUMAN_STATE_ACTIVE;
    const float shoulder = torso_height - 0.05f;
    const float recoil = person->recoil * 0.12f;
    float right_arm = swing * 0.8f;
    float left_arm = -swing * 0.8f;
    if (aiming)
    {
        const float pitch = fmaxf(-1.0f, fminf(1.0f, person->aim_pitch));
        right_arm = -(PI * 0.5f + pitch) - recoil - lean;
        left_arm = -(PI * 0.5f + pitch) + 0.25f - lean;
    }
    else if (armed)
    {
        right_arm = -0.35f;
    }
    const Vector3 arm_size =
    {
        0.12f, 0.6f, 0.14f
    }
    ;
    /* Body space +x is the character's left (raylib axes), so the gun arm
     * hangs from -x. */
    cube(game,
         limb(arm_size, CLITERAL(Vector3)
         {
             0.0f, -1.0f, 0.0f
         }
         , right_arm,
              CLITERAL(Vector3)
              {
                  -0.29f, shoulder, 0.0f
              }
              , torso_frame),
         shirt);
    cube(game,
         limb(arm_size, CLITERAL(Vector3)
         {
             0.0f, -1.0f, 0.0f
         }
         , left_arm,
              CLITERAL(Vector3)
              {
                  aiming ? 0.22f : 0.29f, shoulder, aiming ? 0.05f : 0.0f
              }
              ,
              torso_frame),
         shirt);
    /* Hands. */
    cube(game,
         limb(CLITERAL(Vector3)
         {
             0.1f, 0.1f, 0.1f
         }
         , CLITERAL(Vector3)
         {
             0.0f, -7.0f, 0.0f
         }
         ,
              right_arm, CLITERAL(Vector3)
              {
                  -0.29f, shoulder, 0.0f
              }
              , torso_frame),
         skin);

    /* The gun sits in the right hand and points down the arm. */
    if (armed && !fallen)
    {
        const Vector3 size = gun_size(person->weapon);
        const Color metal = person->weapon == WEAPON_GRENADE ? CLITERAL(Color)
        {
            60, 80, 50, 255
        }
                                                             : CLITERAL(Color)
                                                             {
                                                                 38, 38, 42, 255
                                                             }
                                                             ;
        Matrix gun = MatrixScale(size.x, size.y, size.z);
        /* Grip in the hand, barrel out in front of it. */
        gun = MatrixMultiply(gun, MatrixTranslate(0.0f, -size.y * 0.5f, size.z * 0.5f - 0.04f));
        gun = MatrixMultiply(gun, MatrixRotateX(right_arm + PI * 0.5f));
        const float reach = 0.66f;
        const Vector3 hand =
        {
            -0.29f, shoulder - cosf(right_arm) * reach,
                               -sinf(right_arm) * reach
                               }
                               ;
        gun = MatrixMultiply(gun, MatrixTranslate(hand.x, hand.y, hand.z));
        gun = MatrixMultiply(gun, torso_frame);
        cube(game, gun, metal);
        if (person->muzzle_timer > 0.0f)
        {
            Matrix flash_m = MatrixScale(0.12f, 0.12f, 0.2f);
            flash_m = MatrixMultiply(flash_m, MatrixTranslate(0.0f, -0.06f, size.z + 0.02f));
            flash_m = MatrixMultiply(flash_m, MatrixRotateX(right_arm + PI * 0.5f));
            flash_m = MatrixMultiply(flash_m, MatrixTranslate(hand.x, hand.y, hand.z));
            flash_m = MatrixMultiply(flash_m, torso_frame);
            glow_cube(game, flash_m, CLITERAL(Color)
            {
                255, 210, 120, 255
            }
            );
        }
    }

    /* Named targets wear a glowing marker overhead. */
    if ((person->flags & ENTITY_FLAG_BOSS) != 0u && !fallen)
    {
        const float bob = sinf((float)game->time * 3.0f) * 0.1f;
        const Matrix marker = MatrixMultiply(
            MatrixScale(0.25f, 0.25f, 0.25f),
            MatrixMultiply(MatrixRotateY((float)game->time * 2.0f),
                           MatrixTranslate(position.x, position.y + 2.35f + bob, position.z)));
        glow_cube(game, marker, CLITERAL(Color)
        {
            255, 60, 40, 255
        }
        );
    }
}

/* ========================================================================== */
/* Vehicles                                                                   */
/* ========================================================================== */

static Matrix car_part(const Vector3 size, const Vector3 center_bottom, const Matrix body)
{
    Matrix m = MatrixScale(size.x, size.y, size.z);
    m = MatrixMultiply(m, MatrixTranslate(center_bottom.x, center_bottom.y, center_bottom.z));
    return MatrixMultiply(m, body);
}

void models_draw_vehicle(const game_t *const game, const entity_t *const car)
{
    const vehicle_def_t *const def = vehicle_def(car->model);
    const Vector3 position = entity_lerp_position(car, game->alpha);
    const float yaw = entity_lerp_yaw(car, game->alpha);
    const bool wrecked = (car->flags & ENTITY_FLAG_WRECKED) != 0u;
    Matrix body = MatrixMultiply(MatrixRotateZ(car->body_roll), MatrixRotateX(car->body_pitch));
    body = MatrixMultiply(body, MatrixRotateY(yaw));
    body = MatrixMultiply(body, MatrixTranslate(position.x, position.y, position.z));

    const float w = def->size.x;
    const float h = def->size.y;
    const float l = def->size.z;
    const float clearance = 0.28f;
    Color paint = car->paint;
    if (car->hit_flash > 0.0f && !wrecked)
    {
        paint = mix_color(paint, WHITE, car->hit_flash * 0.6f);
    }
    if (car->burn_timer > 0.0f)
    {
        paint = mix_color(paint, CLITERAL(Color)
        {
            30, 26, 24, 255
        }
        ,
                          1.0f - car->burn_timer / CAR_BURN_SECONDS);
    }
    const Color glass =
        wrecked ? CLITERAL(Color)
        {
            20, 20, 20, 255
        }
        : CLITERAL(Color)
        {
            44, 56, 70, 255
        }
        ;
    const Color trim =
    {
        30, 30, 32, 255
    }
    ;
    const float body_h = h * def->body_height;
    const bool boxy = car->model == VEHICLE_VAN || car->model == VEHICLE_TRUCK;

    /* Lower body and bumpers. */
    cube(game,
         car_part(CLITERAL(Vector3)
         {
             w, body_h, l
         }
         , CLITERAL(Vector3)
         {
             0.0f, clearance, 0.0f
         }
         ,
                  body),
         paint);
    cube(game,
         car_part(CLITERAL(Vector3)
         {
             w + 0.04f, 0.16f, 0.14f
         }
         ,
                  CLITERAL(Vector3)
                  {
                      0.0f, clearance + 0.05f, l * 0.5f
                  }
                  , body),
         trim);
    cube(game,
         car_part(CLITERAL(Vector3)
         {
             w + 0.04f, 0.16f, 0.14f
         }
         ,
                  CLITERAL(Vector3)
                  {
                      0.0f, clearance + 0.05f, -l * 0.5f
                  }
                  , body),
         trim);

    /* Glasshouse: cabin with a roof slab. */
    const float cabin_len = l * (def->cabin_front - def->cabin_back);
    const float cabin_mid = l * (def->cabin_front + def->cabin_back) * 0.5f;
    const float cabin_h = h - clearance - body_h;
    cube(game,
         car_part(CLITERAL(Vector3)
         {
             w * 0.88f, cabin_h - 0.06f, cabin_len
         }
         ,
                  CLITERAL(Vector3)
                  {
                      0.0f, clearance + body_h, cabin_mid
                  }
                  , body),
         glass);
    cube(game,
         car_part(CLITERAL(Vector3)
         {
             w * 0.86f, 0.07f, cabin_len * 0.92f
         }
         ,
                  CLITERAL(Vector3)
                  {
                      0.0f, h - 0.07f, cabin_mid
                  }
                  , body),
         paint);
    if (boxy)
    {
        /* Cargo box behind the cab. */
        const float cargo_len = l * (def->cabin_back + 0.5f) - 0.1f;
        const Color cargo =
            car->model == VEHICLE_TRUCK ? CLITERAL(Color)
            {
                226, 222, 210, 255
            }
            : paint;
        cube(game,
             car_part(CLITERAL(Vector3)
             {
                 w, h - clearance + 0.1f, cargo_len
             }
             ,
                      CLITERAL(Vector3)
                      {
                          0.0f, clearance, -l * 0.5f + cargo_len * 0.5f
                      }
                      , body),
             wrecked ? paint : cargo);
    }

    /* Wheels: spin about their axle, the front pair steers. */
    const float radius = 0.34f;
    const float half_track = w * 0.5f - 0.1f;
    const float axle = def->wheelbase * 0.5f;
    for (int wheel = 0; wheel < 4; ++wheel)
    {
        const float side = (wheel & 1) ? 1.0f : -1.0f;
        const float end = (wheel & 2) ? 1.0f : -1.0f;
        const float steer = end > 0.0f ? -car->steer * CAR_MAX_STEER * 0.8f : 0.0f;
        Matrix m = MatrixScale(radius * 2.0f, 0.24f, radius * 2.0f);
        m = MatrixMultiply(m, MatrixTranslate(0.0f, -0.12f, 0.0f));
        m = MatrixMultiply(m, MatrixRotateZ(PI * 0.5f));
        m = MatrixMultiply(m, MatrixRotateX(car->wheel_spin));
        m = MatrixMultiply(m, MatrixRotateY(steer));
        m = MatrixMultiply(m, MatrixTranslate(half_track * side, radius, axle * end));
        m = MatrixMultiply(m, body);
        render_draw_mesh(game, game->render.unit_cylinder, m, CLITERAL(Color)
        {
            26, 26, 28, 255
        }
        );
    }

    if (wrecked)
    {
        return;
    }

    /* Lights. */
    const float light_y = clearance + body_h * 0.55f;
    const Color head =
    {
        255, 244, 214, 255
    }
    ;
    const bool braking = car->ctl_brake > 0.1f || car->ctl_throttle < -0.1f;
    const Color tail =
        braking ? CLITERAL(Color)
        {
            255, 40, 30, 255
        }
        : CLITERAL(Color)
        {
            150, 20, 18, 255
        }
        ;
    for (int side = -1; side <= 1; side += 2)
    {
        glow_cube(game,
                  car_part(CLITERAL(Vector3)
                  {
                      0.32f, 0.13f, 0.06f
                  }
                  ,
                           CLITERAL(Vector3)
                           {
                               (float)side * w * 0.33f, light_y, l * 0.5f + 0.01f
                           }
                           ,
                           body),
                  head);
        glow_cube(game,
                  car_part(CLITERAL(Vector3)
                  {
                      0.30f, 0.12f, 0.06f
                  }
                  ,
                           CLITERAL(Vector3)
                           {
                               (float)side * w * 0.35f, light_y, -l * 0.5f - 0.01f
                           }
                           ,
                           body),
                  tail);
    }
    if (car->model == VEHICLE_POLICE)
    {
        const bool on = (car->flags & ENTITY_FLAG_SIREN) != 0u;
        const bool phase = fmodf(car->siren_phase, 0.5f) < 0.25f;
        const Color red =
            on && phase ? CLITERAL(Color)
            {
                255, 30, 30, 255
            }
            : CLITERAL(Color)
            {
                90, 20, 20, 255
            }
            ;
        const Color blue =
            on && !phase ? CLITERAL(Color)
            {
                40, 90, 255, 255
            }
            : CLITERAL(Color)
            {
                20, 30, 90, 255
            }
            ;
        glow_cube(game,
                  car_part(CLITERAL(Vector3)
                  {
                      w * 0.35f, 0.12f, 0.25f
                  }
                  ,
                           CLITERAL(Vector3)
                           {
                               -w * 0.2f, h, cabin_mid
                           }
                           , body),
                  red);
        glow_cube(game,
                  car_part(CLITERAL(Vector3)
                  {
                      w * 0.35f, 0.12f, 0.25f
                  }
                  ,
                           CLITERAL(Vector3)
                           {
                               w * 0.2f, h, cabin_mid
                           }
                           , body),
                  blue);
        cube(game,
             car_part(CLITERAL(Vector3)
             {
                 w + 0.02f, 0.18f, l * 0.5f
             }
             ,
                      CLITERAL(Vector3)
                      {
                          0.0f, clearance + body_h * 0.35f, 0.0f
                      }
                      , body),
             CLITERAL(Color)
             {
                 230, 230, 230, 255
             }
             );
    }
    else if (car->model == VEHICLE_TAXI)
    {
        glow_cube(game,
                  car_part(CLITERAL(Vector3)
                  {
                      0.6f, 0.2f, 0.25f
                  }
                  ,
                           CLITERAL(Vector3)
                           {
                               0.0f, h, cabin_mid
                           }
                           , body),
                  CLITERAL(Color)
                  {
                      255, 220, 80, 255
                  }
                  );
    }
    else if (car->model == VEHICLE_SPORTS)
    {
        cube(game,
             car_part(CLITERAL(Vector3)
             {
                 w * 0.9f, 0.06f, 0.3f
             }
             ,
                      CLITERAL(Vector3)
                      {
                          0.0f, clearance + body_h + 0.25f, -l * 0.46f
                      }
                      , body),
             trim);
    }
}

/* ========================================================================== */
/* Pickups and grenades                                                       */
/* ========================================================================== */

void models_draw_pickup(const game_t *const game, const entity_t *const pickup)
{
    const float bob = 0.35f + sinf(pickup->angle * 1.5f) * 0.1f;
    const Matrix base = MatrixMultiply(
        MatrixRotateY(pickup->angle),
        MatrixTranslate(pickup->position.x, pickup->position.y + bob, pickup->position.z));
    /* Blink when about to vanish. */
    if (pickup->lifetime > 0.0f && pickup->lifetime < 4.0f && fmodf(pickup->lifetime, 0.4f) < 0.15f)
    {
        return;
    }
    switch (pickup->pickup_kind)
    {
    case PICKUP_CASH:
        cube(game,
             car_part(CLITERAL(Vector3)
             {
                 0.34f, 0.14f, 0.18f
             }
             ,
                      CLITERAL(Vector3)
                      {
                          0.0f, 0.0f, 0.0f
                      }
                      , base),
             CLITERAL(Color)
             {
                 90, 170, 90, 255
             }
             );
        glow_cube(game,
                  car_part(CLITERAL(Vector3)
                  {
                      0.36f, 0.04f, 0.06f
                  }
                  ,
                           CLITERAL(Vector3)
                           {
                               0.0f, 0.05f, 0.0f
                           }
                           , base),
                  CLITERAL(Color)
                  {
                      160, 255, 160, 255
                  }
                  );
        break;
    case PICKUP_HEALTH:
        cube(game,
             car_part(CLITERAL(Vector3)
             {
                 0.34f, 0.26f, 0.2f
             }
             ,
                      CLITERAL(Vector3)
                      {
                          0.0f, 0.0f, 0.0f
                      }
                      , base),
             CLITERAL(Color)
             {
                 240, 240, 236, 255
             }
             );
        glow_cube(game,
                  car_part(CLITERAL(Vector3)
                  {
                      0.22f, 0.07f, 0.22f
                  }
                  ,
                           CLITERAL(Vector3)
                           {
                               0.0f, 0.095f, 0.0f
                           }
                           , base),
                  CLITERAL(Color)
                  {
                      255, 40, 40, 255
                  }
                  );
        glow_cube(game,
                  car_part(CLITERAL(Vector3)
                  {
                      0.07f, 0.22f, 0.22f
                  }
                  ,
                           CLITERAL(Vector3)
                           {
                               0.0f, 0.02f, 0.0f
                           }
                           , base),
                  CLITERAL(Color)
                  {
                      255, 40, 40, 255
                  }
                  );
        break;
    case PICKUP_ARMOR:
        cube(game,
             car_part(CLITERAL(Vector3)
             {
                 0.4f, 0.45f, 0.14f
             }
             ,
                      CLITERAL(Vector3)
                      {
                          0.0f, 0.0f, 0.0f
                      }
                      , base),
             CLITERAL(Color)
             {
                 50, 80, 140, 255
             }
             );
        break;
    default:
    {
        const Vector3 size = gun_size(pickup->pickup_weapon);
        cube(game, car_part(size, CLITERAL(Vector3)
        {
            0.0f, 0.0f, 0.0f
        }
        , base),
             CLITERAL(Color)
             {
                 40, 40, 44, 255
             }
             );
        glow_cube(game,
                  car_part(CLITERAL(Vector3)
                  {
                      0.08f, 0.04f, 0.08f
                  }
                  ,
                           CLITERAL(Vector3)
                           {
                               0.0f, size.y, 0.0f
                           }
                           , base),
                  CLITERAL(Color)
                  {
                      255, 210, 120, 255
                  }
                  );
        break;
    }
    }
}

void models_draw_grenade(const game_t *const game, const entity_t *const grenade)
{
    const Vector3 position = entity_lerp_position(grenade, game->alpha);
    const Matrix base = MatrixMultiply(MatrixRotateX(grenade->angle),
                                       MatrixTranslate(position.x, position.y, position.z));
    cube(game,
         car_part(CLITERAL(Vector3)
         {
             0.14f, 0.18f, 0.14f
         }
         , CLITERAL(Vector3)
         {
             0.0f, -0.09f, 0.0f
         }
         ,
                  base),
         CLITERAL(Color)
         {
             60, 80, 50, 255
         }
         );
    const bool blink = fmodf(grenade->fuse, 0.3f) < 0.12f;
    glow_cube(game,
              car_part(CLITERAL(Vector3)
              {
                  0.06f, 0.06f, 0.06f
              }
              ,
                       CLITERAL(Vector3)
                       {
                           0.0f, 0.09f, 0.0f
                       }
                       , base),
              blink ? CLITERAL(Color)
              {
                  255, 50, 40, 255
              }
              : CLITERAL(Color)
              {
                  80, 20, 20, 255
              }
              );
}
