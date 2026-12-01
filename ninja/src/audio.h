/*
 * audio.h
 * ----------------------------------------------------------------------------
 * Audio system.  There are no audio files: every sound effect and every
 * music loop is synthesized into a raylib Wave at startup from oscillator,
 * noise and envelope parameters, then played through raylib's Sound API.
 *
 * The music is written as short text patterns over Japanese pentatonic
 * scales (yo, in, hirajoshi) and voiced with a plucked string, a breathy
 * flute, a drone and taiko / wood block percussion.
 *
 * Each effect owns several aliased voices (LoadSoundAlias) played round
 * robin, so rapid repeats overlap instead of cutting each other off.
 * ----------------------------------------------------------------------------
 */

#ifndef AUDIO_H
#define AUDIO_H

#include <stdbool.h>

#include "entity.h"

#define AUDIO_VOICES_PER_SOUND 4

typedef enum sfx_id_e
{
    SFX_JUMP = 0,
    SFX_WALL_JUMP,
    SFX_LAND,
    SFX_HOOK,
    SFX_RELEASE,
    SFX_WHIFF,
    SFX_DRUM,
    SFX_LANTERN,
    SFX_GATE_OPEN,
    SFX_EXIT,
    SFX_CHARM,
    SFX_DEATH,
    SFX_CREAK,
    SFX_CRUMBLE,
    SFX_ARROW,
    SFX_THUNK,
    SFX_THROW,
    SFX_STOMP,
    SFX_ALERT,
    SFX_MENU_MOVE,
    SFX_MENU_CONFIRM,
    SFX_MENU_BACK,
    SFX_CLEAR,
    SFX_COUNT
} sfx_id_t;

typedef enum music_id_e
{
    MUSIC_NONE = -1,
    MUSIC_TITLE = 0,
    MUSIC_OUTER_WALL,
    MUSIC_FESTIVAL,
    MUSIC_KEEP,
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
void audio_play_volume(game_t *game, sfx_id_t sfx, float pitch_variation, float volume);

/* Plays an effect at an exact pitch (1 = as synthesized). */
void audio_play_pitched(game_t *game, sfx_id_t sfx, float pitch, float volume);

void audio_play_music(game_t *game, music_id_t music);
music_id_t audio_music_for_district(int district);

#endif /* AUDIO_H */
