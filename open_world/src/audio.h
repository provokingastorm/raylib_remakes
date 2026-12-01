/*
 * audio.h
 * ----------------------------------------------------------------------------
 * Audio system.  There are no audio files: every sound effect and both
 * music loops are synthesized into raylib Waves at startup from oscillator,
 * noise and envelope recipes (the same small synth as the other games).
 *
 * Effects in the world are positional: audio_play_at scales the volume by
 * distance from the camera and pans by which side the sound is on.
 *
 * Continuous sounds (the player's engine, the nearest police siren, car
 * horns and the low hum of the city) change all the time, so they are one
 * raylib AudioStream refilled on the main thread by audio_update.
 *
 * Each effect owns several aliased voices (LoadSoundAlias) played round
 * robin, so rapid gunfire overlaps instead of cutting itself off.
 * ----------------------------------------------------------------------------
 */

#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>

#include "raylib.h"
#include "entity.h"

#define AUDIO_VOICES_PER_SOUND  6

typedef enum sfx_id_e
{
    SFX_PISTOL = 0,
    SFX_SMG,
    SFX_SHOTGUN,
    SFX_RIFLE,
    SFX_RELOAD,
    SFX_EMPTY,
    SFX_SWITCH,
    SFX_THROW,
    SFX_CLINK,
    SFX_RICOCHET,
    SFX_EXPLOSION,
    SFX_IGNITE,
    SFX_CRASH,
    SFX_BUMP,
    SFX_THUD,
    SFX_DOOR,
    SFX_HURT,
    SFX_DEATH,
    SFX_CASH,
    SFX_PICKUP,
    SFX_HEAT_UP,
    SFX_HEAT_CLEAR,
    SFX_MISSION_START,
    SFX_MISSION_PASSED,
    SFX_MISSION_FAILED,
    SFX_OBJECTIVE,
    SFX_MENU_MOVE,
    SFX_MENU_CONFIRM,
    SFX_MENU_BACK,
    SFX_COUNT
} sfx_id_t;

typedef enum music_id_e
{
    MUSIC_NONE = -1,
    MUSIC_TITLE = 0,
    MUSIC_ACTION,
    MUSIC_COUNT
} music_id_t;

typedef struct audio_state_s
{
    bool        ready;
    Sound       sounds[SFX_COUNT];
    Sound       voices[SFX_COUNT][AUDIO_VOICES_PER_SOUND];
    int         next_voice[SFX_COUNT];
    Sound       music[MUSIC_COUNT];
    music_id_t  current_music;
    float       music_volume;
    float       music_target;
    float       sfx_volume;
    AudioStream stream;
    bool        stream_ready;

    /* Stream voices (targets set per frame, smoothed per sample). */
    float engine_phase;
    float engine_sub_phase;
    float engine_frequency;
    float engine_target_frequency;
    float engine_volume;
    float engine_target_volume;
    float engine_filter;
    float siren_phase;
    float siren_time;
    float siren_volume;
    float siren_target_volume;
    float horn_phase;
    float horn_volume;
    float horn_target_volume;
    float hum_filter;
    float hum_volume;
} audio_state_t;

void audio_init(game_t *game);
void audio_shutdown(game_t *game);

/* Music, the continuous stream.  Call once per frame. */
void audio_update(game_t *game);

/* Plays a non-positional effect (menus, HUD events). */
void audio_play(game_t *game, sfx_id_t sfx, float pitch_variation);

/* Plays an effect at a world position. */
void audio_play_at(game_t *game, sfx_id_t sfx, Vector3 position, float volume,
                   float pitch_variation);

void audio_play_music(game_t *game, music_id_t music);

#endif /* AUDIO_H */
