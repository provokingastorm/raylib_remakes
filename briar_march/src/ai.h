#ifndef BRIAR_MARCH_AI_H
#define BRIAR_MARCH_AI_H

#include "battle.h"
#include "petelib_behavior.h"

typedef struct {
    pl_behavior_tree_t tree;
    pl_behavior_actor_t actor;
    battle *game;
    order plan;
} commander;

void commander_init(commander *brain, battle *game);
void commander_step(commander *brain);

#endif
