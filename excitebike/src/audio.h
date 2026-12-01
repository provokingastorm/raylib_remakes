/*
 * audio.h
 * ----------------------------------------------------------------------------
 * Audio system.  There are no audio files: every sound effect and every
 * music loop is synthesized into a raylib Wave at startup from oscillator,
 * noise and envelope parameters.
 *
 * Engines are different: they change pitch continuously, so they are one
 * raylib AudioStream that audio_update refills on the main thread with a
 * small two stroke engine model, mixing the player's bike with the nearest
 * rivals (quieter, by distance).
 *
 * Each effect owns several aliased voices (LoadSoundAlias) played round
 * robin, so rapid repeats overlap instead of cutting each other off.
 * ----------------------------------------------------------------------------
 */

#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>

#include "entity.h"

#define AUDIO_VOICES_PER_SOUND  4
#define AUDIO_ENGINE_VOICES     3

typedef enum sfx_id_e
{
    SFX_TAKEOFF = 0,
    SFX_LAND,
    SFX_PERFECT,
    SFX_ROUGH,
    SFX_CRASH,
    SFX_BUMP,
    SFX_LANE,
    SFX_OVERHEAT,
    SFX_RECOVER,
    SFX_SPLASH,
    SFX_MUD,
    SFX_BALE,
    SFX_COUNT_BEEP,
    SFX_GO,
    SFX_LAP,
    SFX_FINAL_LAP,
    SFX_FINISH,
    SFX_OVERTAKE,
    SFX_HEAT_WARNING,
    SFX_MENU_MOVE,
    SFX_MENU_CONFIRM,
    SFX_MENU_BACK,
    SFX_FANFARE,
    SFX_COUNT
} sfx_id_t;

typedef enum music_id_e
{
    MUSIC_NONE = -1,
    MUSIC_TITLE = 0,
    MUSIC_MESA,
    MUSIC_PINES,
    MUSIC_SALT,
    MUSIC_COUNT
} music_id_t;

/* One engine voice's state (phase and smoothed parameters). */
typedef struct engine_voice_s
{
    float phase;
    float sub_phase;
    float frequency;          /* smoothed, Hz                                */
    float volume;             /* smoothed                                    */
    float target_frequency;
    float target_volume;
    float roughness;          /* 0..1 extra noise (stalled, rough ground)    */
    float filter;
} engine_voice_t;

typedef struct audio_state_s
{
    bool           ready;                 /* audio device opened             */
    Sound          sounds[SFX_COUNT];
    Sound          voices[SFX_COUNT][AUDIO_VOICES_PER_SOUND];
    int            next_voice[SFX_COUNT];
    Sound          music[MUSIC_COUNT];
    music_id_t     current_music;
    float          music_volume;
    float          sfx_volume;
    AudioStream    engine_stream;
    bool           engine_ready;
    engine_voice_t engines[AUDIO_ENGINE_VOICES];
    float          engine_master;         /* fades engines in and out        */
} audio_state_t;

void audio_init(game_t *game);
void audio_shutdown(game_t *game);

/* Keeps music looping and refills the engine stream.  Call once per frame. */
void audio_update(game_t *game);

/* Plays an effect with a random pitch wobble of +/- pitch_variation. */
void audio_play(game_t *game, sfx_id_t sfx, float pitch_variation);
void audio_play_volume(game_t *game, sfx_id_t sfx, float pitch_variation, float volume);

/* Plays an effect at an exact pitch (1 = as synthesized). */
void audio_play_pitched(game_t *game, sfx_id_t sfx, float pitch, float volume);

void audio_play_music(game_t *game, music_id_t music);
music_id_t audio_music_for_venue(int venue);

#endif /* AUDIO_H */
