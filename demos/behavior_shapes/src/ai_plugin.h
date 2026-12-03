/*
 * ai_plugin.h
 * ----------------------------------------------------------------------------
 * The behavior plugin: the demo's AI lives behind a petelib plugin
 * descriptor.  On load it builds one shared pl_behavior_tree_t plus three
 * styles (grunt, elite, coward) into the plugin's host owned state block.
 * The game reaches it only through ai_api_t, fetched by name from the
 * plugin registry.
 *
 * Tree (PRIORITY = first relevant child wins, re-checked every tick):
 *
 *   root                         PRIORITY
 *   |- panic!                    IMPULSE -> flee     stimulus HURT
 *   |- combat                    PRIORITY            tag COMBAT
 *   |  |- throw grenade          action, cooldown, non-interruptible
 *   |  |- flee                   action  (weak or hurt)
 *   |  |- cower                  action  (coward style only)
 *   |  |- charge                 action, max run time + cooldown
 *   |  |- strafe                 action
 *   |  '- hold ground            action
 *   |- investigate noise         SEQUENCE            stimulus NOISE
 *   |  |- walk to noise
 *   |  '- look around
 *   |- search                    SEQUENCE            tag ALERT
 *   |  |- walk to last seen
 *   |  '- look around
 *   '- idle                      RANDOM              tag IDLE
 *      |- wander  (weight 3)
 *      |- spin    (weight 1)
 *      '- rest    (weight 1)
 * ----------------------------------------------------------------------------
 */

#ifndef BEHAVIOR_SHAPES_AI_PLUGIN_H
#define BEHAVIOR_SHAPES_AI_PLUGIN_H

#include "game.h"
#include "petelib_behavior.h"
#include "petelib_plugin.h"

#define AI_PLUGIN_NAME "behavior_ai"
#define AI_PLUGIN_VERSION 1

/* Node indices the game and the panel care about. */
typedef struct ai_nodes_s
{
    int root;
    int panic;
    int combat;
    int grenade;
    int flee;
    int cower;
    int charge;
    int strafe;
    int hold;
    int investigate;
    int search;
    int idle;
}
ai_nodes_t;

/* The plugin's state block (allocated by the registry, owned by the host). */
typedef struct ai_state_s
{
    pl_behavior_tree_t tree;
    ai_nodes_t nodes;
    pl_behavior_style_t grunt_style;
    pl_behavior_style_t elite_style;
    pl_behavior_style_t coward_style;
}
ai_state_t;

/* What the plugin offers the game. */
typedef struct ai_api_s
{
    /* Gives an agent a fresh brain running the shared tree with the style
     * that matches its kind. */
    void (*init_brain)(ai_state_t *state, entity_t *agent);

    /* The style for an agent kind (NULL for non agents). */
    const pl_behavior_style_t *(*style_for)(const ai_state_t *state, entity_kind_t kind);

    /* Short label for a kind, e.g. "grunt". */
    const char *(*kind_name)(entity_kind_t kind);
}
ai_api_t;

/* The descriptor to register with pl_plugin_add_static. */
const pl_plugin_desc_t *ai_plugin_desc(void);

#endif /* BEHAVIOR_SHAPES_AI_PLUGIN_H */
