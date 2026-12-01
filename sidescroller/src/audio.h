/*
 * audio.h
 * ----------------------------------------------------------------------------
 * Audio system.  There are no audio files: every sound effect and every
 * music loop is synthesized into a raylib Wave at startup from a handful of
 * oscillator / noise / envelope parameters, then played through raylib's
 * normal Sound API.
 *
 * Each effect owns several aliased voices (LoadSoundAlias) played round
 * robin, so rapid hits overlap instead of cutting each other off.
 * ----------------------------------------------------------------------------
 */

#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>

#include "entity.h"
#include "level.h"

#define AUDIO_VOICES_PER_SOUND 4

typedef enum sfx_id_e
{
    SFX_SWING = 0,
    SFX_HIT_LIGHT,
    SFX_HIT_HEAVY,
    SFX_JUMP,
    SFX_LAND,
    SFX_PICKUP_FOOD,
    SFX_PICKUP_COIN,
    SFX_BREAK,
    SFX_SPECIAL,
    SFX_ENEMY_DOWN,
    SFX_PLAYER_HURT,
    SFX_GLASS,
    SFX_SHOCKWAVE,
    SFX_MENU_MOVE,
    SFX_MENU_CONFIRM,
    SFX_GO,
    SFX_BOSS_ROAR,
    SFX_ONE_UP,
    SFX_COUNT
} sfx_id_t;

typedef enum music_id_e
{
    MUSIC_NONE = -1,
    MUSIC_TITLE = 0,
    MUSIC_DOCKS,
    MUSIC_MARKET,
    MUSIC_ROOFTOPS,
    MUSIC_COUNT
} music_id_t;

typedef struct audio_state_s
{
    bool       ready;                 /* audio device opened successfully    */
    Sound      sounds[SFX_COUNT];
    Sound      voices[SFX_COUNT][AUDIO_VOICES_PER_SOUND];
    int        next_voice[SFX_COUNT];
    Sound      music[MUSIC_COUNT];
    music_id_t current_music;
    float      music_volume;
    float      sfx_volume;
} audio_state_t;

void audio_init(game_t *game);
void audio_shutdown(game_t *game);

/* Keeps the music loop going.  Call once per frame. */
void audio_update(game_t *game);

/* Plays an effect with a random pitch wobble of +/- pitch_variation. */
void audio_play(game_t *game, sfx_id_t sfx, float pitch_variation);

void audio_play_music(game_t *game, music_id_t music);
music_id_t audio_music_for_theme(stage_theme_t theme);

#endif /* AUDIO_H */
