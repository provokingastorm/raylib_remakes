/*
 * audio.c
 * ----------------------------------------------------------------------------
 * Procedural audio (see audio.h).
 *
 * The synth
 *   A sound is a list of voices mixed into one float buffer.  A voice is an
 *   oscillator (sine, square, saw, triangle or noise) with an exponential
 *   pitch sweep, optional arpeggio steps, a one pole low pass filter and an
 *   attack / squared decay envelope.  The buffer is soft clipped into 16 bit
 *   PCM and handed to raylib as a Wave.
 *
 * The music
 *   Each track is four bars of sixteenth note steps: a kick / snare / hat
 *   pattern, a bass line that follows a four chord progression and a quiet
 *   arpeggio on top, rendered once at startup and looped.
 * ----------------------------------------------------------------------------
 */

#include "audio.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "petelib_random.h"
#include "petelib_synth.h"

#include "game.h"

#define SAMPLE_RATE 22050
#define MAX_SFX_SECONDS 1.2f
#define TWO_PI 6.28318530718f
#define MAX_VOICES 4
#define MAX_ARP_STEPS 4
#define MUSIC_BARS 4
#define STEPS_PER_BAR 16
#define REST (-100)

typedef pl_synth_oscillator_t oscillator_t;
#define OSC_SINE PL_SYNTH_OSCILLATOR_SINE
#define OSC_SQUARE PL_SYNTH_OSCILLATOR_SQUARE
#define OSC_SAW PL_SYNTH_OSCILLATOR_SAW
#define OSC_TRIANGLE PL_SYNTH_OSCILLATOR_TRIANGLE
#define OSC_NOISE PL_SYNTH_OSCILLATOR_NOISE

typedef pl_synth_voice_t synth_voice_t;

typedef struct synth_sound_s
{
    int voice_count;
    synth_voice_t voices[MAX_VOICES];
}
synth_sound_t;

/* ========================================================================== */
/* Sound effect recipes                                                       */
/* ========================================================================== */

static const synth_sound_t sfx_recipes[SFX_COUNT] =
{
    [SFX_SWING] =
    {
        1,
                    {
                        {
                            OSC_NOISE, 0, 0, 0.12f, 0.04f, 0.30f, 0.22f, 0, 0, 0,
                            {
                                0
                            }
                        }
                        ,
                    }
                    }
                    ,
    [SFX_HIT_LIGHT] =
    {
        2,
                        {
                            {
                                OSC_NOISE, 0, 0, 0.06f, 0.002f, 0.55f, 0.55f, 0, 0, 0,
                                {
                                    0
                                }
                            }
                            ,
                            {
                                OSC_SINE, 190.0f, 60.0f, 0.09f, 0.002f, 0.70f, 1.0f, 0, 0, 0,
                                {
                                    0
                                }
                            }
                            ,
                        }
                        }
                        ,
    [SFX_HIT_HEAVY] =
    {
        3,
                        {
                            {
                                OSC_NOISE, 0, 0, 0.16f, 0.002f, 0.65f, 0.35f, 0, 0, 0,
                                {
                                    0
                                }
                            }
                            ,
                            {
                                OSC_SINE, 150.0f, 38.0f, 0.22f, 0.002f, 0.95f, 1.0f, 0, 0, 0,
                                {
                                    0
                                }
                            }
                            ,
                            {
                                OSC_SQUARE,
                              95.0f,
                              50.0f,
                              0.12f,
                              0.002f,
                              0.20f,
                              0.30f,
                              0,
                              0,
                              0,
                              {
                                  0
                              }
                              }
                              ,
                        }
                        }
                        ,
    [SFX_JUMP] =
    {
        1,
                   {
                       {
                           OSC_SQUARE, 230.0f, 520.0f, 0.10f, 0.005f, 0.16f, 0.45f, 0, 0, 0,
                           {
                               0
                           }
                       }
                       ,
                   }
                   }
                   ,
    [SFX_LAND] =
    {
        2,
                   {
                       {
                           OSC_NOISE, 0, 0, 0.07f, 0.002f, 0.40f, 0.12f, 0, 0, 0,
                           {
                               0
                           }
                       }
                       ,
                       {
                           OSC_SINE, 90.0f, 45.0f, 0.07f, 0.002f, 0.45f, 1.0f, 0, 0, 0,
                           {
                               0
                           }
                       }
                       ,
                   }
                   }
                   ,
    [SFX_PICKUP_FOOD] =
    {
        1,
                          {
                              {
                                  OSC_SQUARE,
                                523.0f,
                                0,
                                0.20f,
                                0.005f,
                                0.20f,
                                0.6f,
                                0,
                                0.05f,
                                4,
                                {
                                    1.0f, 1.26f, 1.5f, 2.0f
                                }
                                }
                                ,
                          }
                          }
                          ,
    [SFX_PICKUP_COIN] =
    {
        1,
                          {
                              {
                                  OSC_SQUARE,
                                988.0f,
                                0,
                                0.22f,
                                0.002f,
                                0.18f,
                                0.7f,
                                0,
                                0.05f,
                                2,
                                {
                                    1.0f, 1.335f, 0, 0
                                }
                                }
                                ,
                          }
                          }
                          ,
    [SFX_BREAK] =
    {
        2,
                    {
                        {
                            OSC_NOISE, 0, 0, 0.26f, 0.002f, 0.60f, 0.45f, 0, 0, 0,
                            {
                                0
                            }
                        }
                        ,
                        {
                            OSC_SAW, 170.0f, 70.0f, 0.15f, 0.002f, 0.20f, 0.4f, 0, 0, 0,
                            {
                                0
                            }
                        }
                        ,
                    }
                    }
                    ,
    [SFX_SPECIAL] =
    {
        2,
                      {
                          {
                              OSC_SAW, 200.0f, 900.0f, 0.30f, 0.01f, 0.25f, 0.5f, 0, 0, 0,
                              {
                                  0
                              }
                          }
                          ,
                          {
                              OSC_NOISE, 0, 0, 0.30f, 0.05f, 0.18f, 0.25f, 0, 0, 0,
                              {
                                  0
                              }
                          }
                          ,
                      }
                      }
                      ,
    [SFX_ENEMY_DOWN] =
    {
        2,
                         {
                             {
                                 OSC_SINE,
                               320.0f,
                               70.0f,
                               0.26f,
                               0.002f,
                               0.40f,
                               1.0f,
                               0,
                               0,
                               0,
                               {
                                   0
                               }
                               }
                               ,
                             {
                                 OSC_NOISE, 0, 0, 0.20f, 0.002f, 0.25f, 0.18f, 0, 0, 0,
                                 {
                                     0
                                 }
                             }
                             ,
                         }
                         }
                         ,
    [SFX_PLAYER_HURT] =
    {
        1,
                          {
                              {
                                  OSC_SQUARE,
                                420.0f,
                                170.0f,
                                0.16f,
                                0.002f,
                                0.22f,
                                0.5f,
                                0,
                                0,
                                0,
                                {
                                    0
                                }
                                }
                                ,
                          }
                          }
                          ,
    [SFX_GLASS] =
    {
        3,
                    {
                        {
                            OSC_NOISE, 0, 0, 0.20f, 0.001f, 0.35f, 0.9f, 0, 0, 0,
                            {
                                0
                            }
                        }
                        ,
                        {
                            OSC_SINE, 2400.0f, 1900.0f, 0.16f, 0.001f, 0.14f, 1.0f, 0, 0, 0,
                            {
                                0
                            }
                        }
                        ,
                        {
                            OSC_SINE,
                          3150.0f,
                          2900.0f,
                          0.12f,
                          0.001f,
                          0.10f,
                          1.0f,
                          0.02f,
                          0,
                          0,
                          {
                              0
                          }
                          }
                          ,
                    }
                    }
                    ,
    [SFX_SHOCKWAVE] =
    {
        2,
                        {
                            {
                                OSC_NOISE, 0, 0, 0.45f, 0.002f, 0.70f, 0.10f, 0, 0, 0,
                                {
                                    0
                                }
                            }
                            ,
                            {
                                OSC_SINE, 75.0f, 30.0f, 0.45f, 0.002f, 0.85f, 1.0f, 0, 0, 0,
                                {
                                    0
                                }
                            }
                            ,
                        }
                        }
                        ,
    [SFX_MENU_MOVE] =
    {
        1,
                        {
                            {
                                OSC_SQUARE, 660.0f, 0, 0.05f, 0.002f, 0.14f, 0.6f, 0, 0, 0,
                                {
                                    0
                                }
                            }
                            ,
                        }
                        }
                        ,
    [SFX_MENU_CONFIRM] =
    {
        1,
                           {
                               {
                                   OSC_SQUARE,
                                 660.0f,
                                 0,
                                 0.16f,
                                 0.002f,
                                 0.18f,
                                 0.6f,
                                 0,
                                 0.05f,
                                 2,
                                 {
                                     1.0f, 1.5f, 0, 0
                                 }
                                 }
                                 ,
                           }
                           }
                           ,
    [SFX_GO] =
    {
        1,
                 {
                     {
                         OSC_SQUARE,
                       880.0f,
                       0,
                       0.30f,
                       0.002f,
                       0.18f,
                       0.6f,
                       0,
                       0.08f,
                       4,
                       {
                           1.0f, 0.0f, 1.0f, 0.0f
                       }
                       }
                       ,
                 }
                 }
                 ,
    [SFX_BOSS_ROAR] =
    {
        2,
                        {
                            {
                                OSC_SAW, 120.0f, 65.0f, 0.85f, 0.05f, 0.40f, 0.25f, 0, 0, 0,
                                {
                                    0
                                }
                            }
                            ,
                            {
                                OSC_NOISE, 0, 0, 0.80f, 0.08f, 0.30f, 0.15f, 0, 0, 0,
                                {
                                    0
                                }
                            }
                            ,
                        }
                        }
                        ,
    [SFX_ONE_UP] =
    {
        1,
                     {
                         {
                             OSC_SQUARE,
                           523.0f,
                           0,
                           0.48f,
                           0.002f,
                           0.20f,
                           0.6f,
                           0,
                           0.08f,
                           4,
                           {
                               1.0f, 1.26f, 1.5f, 2.0f
                           }
                           }
                           ,
                     }
                     }
                     ,
}
;

/* Synth implementation is provided by petelib_synth. */

static float recipe_length(const synth_sound_t *const recipe)
{
    float length = 0.0f;
    for (int index = 0; index < recipe->voice_count; ++index)
    {
        const float end = recipe->voices[index].delay + recipe->voices[index].duration;
        length = end > length ? end : length;
    }
    return length < MAX_SFX_SECONDS ? length : MAX_SFX_SECONDS;
}

static Sound build_sfx(const synth_sound_t *const recipe)
{
    static float buffer[(int)(SAMPLE_RATE * MAX_SFX_SECONDS) + 1];
    const int sample_count = (int)(recipe_length(recipe) * (float)SAMPLE_RATE) + 1;
    memset(buffer, 0, sizeof(float) * (size_t)sample_count);
    for (int index = 0; index < recipe->voice_count; ++index)
    {
        pl_synth_render_voice(buffer, sample_count, 0, &recipe->voices[index], SAMPLE_RATE, false);
    }
    Wave wave = pl_synth_make_wave(buffer, sample_count, SAMPLE_RATE);
    const Sound sound = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return sound;
}

/* ========================================================================== */
/* Music                                                                      */
/* ========================================================================== */

typedef struct music_recipe_s
{
    float beats_per_minute;
    float root_hz;                   /* bass root of bar 1      */
    int chord_roots[MUSIC_BARS];     /* semitones from root     */
    int bass_pattern[STEPS_PER_BAR]; /* semitones, REST = none  */
    int kick_pattern[STEPS_PER_BAR];
    int snare_pattern[STEPS_PER_BAR];
    int arp_pattern[STEPS_PER_BAR]; /* semitones above chord   */
    float arp_volume;
}
music_recipe_t;

static const music_recipe_t music_recipes[MUSIC_COUNT] =
{
    [MUSIC_TITLE] =
    {
        104.0f, 110.0f,
        {
            0, -4, -2, -5
        }
        ,
        {
            0, REST, 0, REST, 12, REST, 0, REST, 0, REST, 0, 7, REST, 10, 12, REST
        }
        ,
        {
            1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0
        }
        ,
        {
            0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0
        }
        ,
        {
            12, REST, 15, REST, 19, REST, 15, REST, 12, REST, 15, REST, 19, REST, 24, REST
        }
        ,
        0.06f,
    }
    ,
    [MUSIC_DOCKS] =
    {
        128.0f, 82.41f,
        {
            0, 0, -4, -2
        }
        ,
        {
            0, REST, 12, 0, REST, 0, 12, REST, 0, REST, 12, 0, 7, REST, 12, 10
        }
        ,
        {
            1, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 0
        }
        ,
        {
            0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1
        }
        ,
        {
            24, 19, 15, 12, 24, 19, 15, 12, 22, 19, 15, 10, 22, 19, 15, 10
        }
        ,
        0.045f,
    }
    ,
    [MUSIC_MARKET] =
    {
        136.0f, 73.42f,
        {
            0, 3, -2, 5
        }
        ,
        {
            0, 0, REST, 12, REST, 0, 10, REST, 0, 0, REST, 12, REST, 7, 10, 12
        }
        ,
        {
            1, 0, 0, 1, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 1, 0
        }
        ,
        {
            0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0
        }
        ,
        {
            12, REST, 19, 15, REST, 22, 19, REST, 12, REST, 17, 15, REST, 19, 24, REST
        }
        ,
        0.05f,
    }
    ,
    [MUSIC_ROOFTOPS] =
    {
        146.0f, 110.0f,
        {
            0, -4, 3, -2
        }
        ,
        {
            0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 0, 12, 7, 19, 10, 22
        }
        ,
        {
            1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0
        }
        ,
        {
            0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0
        }
        ,
        {
            24, 22, 19, 15, 24, 22, 19, 15, 24, 22, 19, 15, 27, 24, 22, 19
        }
        ,
        0.045f,
    }
    ,
}
;

static float semitones(const float base_hz, const int offset)
{
    return base_hz * powf(2.0f, (float)offset / 12.0f);
}

static Sound build_music(const music_recipe_t *const recipe)
{
    const float step_seconds = 60.0f / recipe->beats_per_minute / 4.0f;
    const int total_steps = MUSIC_BARS * STEPS_PER_BAR;
    const int sample_count = (int)(step_seconds * (float)total_steps * (float)SAMPLE_RATE);
    float *const buffer =
        (float *)MemAlloc((unsigned int)sample_count * (unsigned int)sizeof(float));

    for (int step = 0; step < total_steps; ++step)
    {
        const int bar = step / STEPS_PER_BAR;
        const int beat = step % STEPS_PER_BAR;
        const int start = (int)((float)step * step_seconds * (float)SAMPLE_RATE);
        const float chord_hz = semitones(recipe->root_hz, recipe->chord_roots[bar]);

        if (recipe->kick_pattern[beat])
        {
            const synth_voice_t kick =
            {
                OSC_SINE, 130.0f, 42.0f, 0.16f, 0.002f, 0.85f,
                                         1.0f,     0,      0,     0,
                                         {
                                             0
                                         }
                                         }
                                         ;
            pl_synth_render_voice(buffer, sample_count, start, &kick, SAMPLE_RATE, false);
        }
        if (recipe->snare_pattern[beat])
        {
            const synth_voice_t snare =
            {
                OSC_NOISE, 0, 0, 0.14f, 0.002f, 0.40f,
                                          0.5f,      0, 0, 0,
                                          {
                                              0
                                          }
                                          }
                                          ;
            const synth_voice_t body =
            {
                OSC_SINE, 200.0f, 150.0f, 0.08f, 0.002f, 0.25f,
                                         1.0f,     0,      0,      0,
                                         {
                                             0
                                         }
                                         }
                                         ;
            pl_synth_render_voice(buffer, sample_count, start, &snare, SAMPLE_RATE, false);
            pl_synth_render_voice(buffer, sample_count, start, &body, SAMPLE_RATE, false);
        }
        if ((beat % 2) == 0)
        {
            const synth_voice_t hat =
            {
                OSC_NOISE, 0,      0,
                                        0.03f,     0.001f, (beat % 4) == 2 ? 0.12f : 0.07f,
                                        0.95f,     0,      0,
                                        0,
                                        {
                                            0
                                        }
                                        }
                                        ;
            pl_synth_render_voice(buffer, sample_count, start, &hat, SAMPLE_RATE, false);
        }
        if (recipe->bass_pattern[beat] != REST)
        {
            const synth_voice_t bass =
            {
                OSC_SAW, semitones(chord_hz, recipe->bass_pattern[beat]),
                                         0,       step_seconds * 0.95f,
                                         0.004f,  0.32f,
                                         0.18f,   0,
                                         0,       0,
                                         {
                                             0
                                         }
                                         }
                                         ;
            pl_synth_render_voice(buffer, sample_count, start, &bass, SAMPLE_RATE, false);
        }
        /* The arpeggio only plays in the back half for a call and answer. */
        if (bar >= 2 && recipe->arp_pattern[beat] != REST)
        {
            const synth_voice_t arp =
            {
                OSC_SQUARE, semitones(chord_hz, recipe->arp_pattern[beat]),
                                        0,          step_seconds * 0.8f,
                                        0.003f,     recipe->arp_volume,
                                        0.35f,      0,
                                        0,          0,
                                        {
                                            0
                                        }
                                        }
                                        ;
            pl_synth_render_voice(buffer, sample_count, start, &arp, SAMPLE_RATE, false);
        }
    }

    /* Bars 1-2 also get a soft pad so the opening is not bare. */
    for (int bar = 0; bar < 2; ++bar)
    {
        const float chord_hz = semitones(recipe->root_hz, recipe->chord_roots[bar]);
        const int start = (int)((float)(bar * STEPS_PER_BAR) * step_seconds * (float)SAMPLE_RATE);
        const int intervals[3] =
        {
            12, 15, 19
        }
        ;
        for (int note = 0; note < 3; ++note)
        {
            const synth_voice_t pad =
            {
                OSC_TRIANGLE,
                                        semitones(chord_hz, intervals[note]),
                                        0,
                                        step_seconds * (float)STEPS_PER_BAR,
                                        0.3f,
                                        0.05f,
                                        0.5f,
                                        0,
                                        0,
                                        0,
                                        {
                                            0
                                        }
                                        }
                                        ;
            pl_synth_render_voice(buffer, sample_count, start, &pad, SAMPLE_RATE, false);
        }
    }

    Wave wave = pl_synth_make_wave(buffer, sample_count, SAMPLE_RATE);
    MemFree(buffer);
    const Sound sound = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return sound;
}

/* ========================================================================== */
/* Public API                                                                 */
/* ========================================================================== */

void audio_init(game_t *const game)
{
    audio_state_t *const audio = &game->audio;
    memset(audio, 0, sizeof(*audio));
    audio->current_music = MUSIC_NONE;
    audio->music_volume = 0.55f;
    audio->sfx_volume = 0.8f;
    audio->ready = IsAudioDeviceReady();
    if (!audio->ready)
    {
        return;
    }
    pl_synth_set_noise_seed(0x1234567u);

    for (int sfx = 0; sfx < SFX_COUNT; ++sfx)
    {
        audio->sounds[sfx] = build_sfx(&sfx_recipes[sfx]);
        for (int voice = 0; voice < AUDIO_VOICES_PER_SOUND; ++voice)
        {
            audio->voices[sfx][voice] = LoadSoundAlias(audio->sounds[sfx]);
        }
    }
    for (int track = 0; track < MUSIC_COUNT; ++track)
    {
        audio->music[track] = build_music(&music_recipes[track]);
    }
}

void audio_shutdown(game_t *const game)
{
    audio_state_t *const audio = &game->audio;
    if (!audio->ready)
    {
        return;
    }
    for (int track = 0; track < MUSIC_COUNT; ++track)
    {
        StopSound(audio->music[track]);
        UnloadSound(audio->music[track]);
    }
    for (int sfx = 0; sfx < SFX_COUNT; ++sfx)
    {
        for (int voice = 0; voice < AUDIO_VOICES_PER_SOUND; ++voice)
        {
            UnloadSoundAlias(audio->voices[sfx][voice]);
        }
        UnloadSound(audio->sounds[sfx]);
    }
    audio->ready = false;
}

void audio_update(game_t *const game)
{
    audio_state_t *const audio = &game->audio;
    if (!audio->ready || audio->current_music == MUSIC_NONE)
    {
        return;
    }
    const Sound track = audio->music[audio->current_music];
    if (!IsSoundPlaying(track))
    {
        SetSoundVolume(track, audio->music_volume);
        PlaySound(track);
    }
}

void audio_play(game_t *const game, const sfx_id_t sfx, const float pitch_variation)
{
    audio_state_t *const audio = &game->audio;
    if (!audio->ready || sfx < 0 || sfx >= SFX_COUNT)
    {
        return;
    }
    const int voice = audio->next_voice[sfx];
    audio->next_voice[sfx] = (voice + 1) % AUDIO_VOICES_PER_SOUND;
    const Sound sound = audio->voices[sfx][voice];
    SetSoundPitch(sound, 1.0f + pl_random_float_range(-pitch_variation, pitch_variation));
    SetSoundVolume(sound, audio->sfx_volume);
    PlaySound(sound);
}

void audio_play_music(game_t *const game, const music_id_t music)
{
    audio_state_t *const audio = &game->audio;
    if (!audio->ready || music == audio->current_music)
    {
        return;
    }
    if (audio->current_music != MUSIC_NONE)
    {
        StopSound(audio->music[audio->current_music]);
    }
    audio->current_music = music;
}

music_id_t audio_music_for_theme(const stage_theme_t theme)
{
    switch (theme)
    {
    case STAGE_THEME_MARKET:
        return MUSIC_MARKET;
    case STAGE_THEME_ROOFTOPS:
        return MUSIC_ROOFTOPS;
    case STAGE_THEME_DOCKS:
    default:
        return MUSIC_DOCKS;
    }
}
