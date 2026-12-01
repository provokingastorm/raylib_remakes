/*
 * rig.h
 * ----------------------------------------------------------------------------
 * Procedural character rig.  There are no sprite sheets: every fighter is a
 * little skeleton (hip, chest, head, elbows, hands, knees, feet) whose pose
 * is computed every frame from the entity's state, state time and attack,
 * then drawn as outlined capsules and circles.
 *
 * A rig_look_t describes how one character is dressed: colors, hair,
 * headwear and an optional weapon.  Players and enemies share the same rig,
 * so a new enemy is a new look plus a scale, not new art.
 * ----------------------------------------------------------------------------
 */

#ifndef RIG_H
#define RIG_H

#include <stdbool.h>

#include "entity.h"

typedef enum hair_style_e
{
    HAIR_NONE = 0,     /* bald                                               */
    HAIR_SHORT,
    HAIR_SPIKY,
    HAIR_MOHAWK,
    HAIR_PONYTAIL,
    HAIR_LONG
} hair_style_t;

typedef enum headwear_e
{
    HEADWEAR_NONE = 0,
    HEADWEAR_HEADBAND,
    HEADWEAR_CAP,
    HEADWEAR_BEANIE,
    HEADWEAR_HELMET,   /* roller derby helmet                                */
    HEADWEAR_FEDORA
} headwear_t;

typedef enum weapon_e
{
    WEAPON_NONE = 0,
    WEAPON_KNIFE,
    WEAPON_BOTTLE,
    WEAPON_PIPE,
    WEAPON_CHAIN,
    WEAPON_CANE
} weapon_t;

typedef struct rig_look_s
{
    Color        skin;
    Color        hair;
    Color        top;          /* shirt / jacket                             */
    Color        top_accent;   /* stripe, collar, vest                       */
    Color        bottom;       /* pants                                      */
    Color        shoes;
    Color        accent;       /* headwear, gloves, wraps                    */
    hair_style_t hair_style;
    headwear_t   headwear;
    weapon_t     weapon;
    float        bulk;         /* 1 = normal build, > 1 = wider torso/limbs  */
    bool         gloves;       /* hands drawn in the accent color            */
    bool         skates;       /* roller skates instead of shoes             */
    bool         sunglasses;
    bool         beard;
} rig_look_t;

/* Draws a fighter entity with its feet at `feet` (screen space).  `look`
 * comes from the roster.  Handles hit flash, invulnerability blinking and
 * every state / attack pose. */
void rig_draw_entity(const entity_t *entity, const rig_look_t *look,
                     Vector2 feet);

/* Draws a standalone idle or victory pose (title and select screens). */
void rig_draw_showcase(const rig_look_t *look, Vector2 feet, float scale,
                       int facing, float time, bool cheering);

#endif /* RIG_H */
