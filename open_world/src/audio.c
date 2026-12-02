/*
 * audio.c
 * ----------------------------------------------------------------------------
 * Procedural audio (see audio.h).
 *
 * The synth
 *   A sound is a list of voices mixed into one float buffer.  A voice is an
 *   oscillator (sine, square, saw, triangle or noise) with an exponential
 *   pitch sweep, optional arpeggio steps and vibrato, a one pole low pass
 *   filter and either a plucked (decaying) or a held (sustained) envelope.
 *   The mix is soft clipped into 16 bit PCM and handed to raylib as a Wave.
 *
 * The music
 *   Each loop is eight bars of eighth notes written as text, one character
 *   per eighth:
 *     '0'..'9', 'a'..'e'   scale degree (7 per octave)
 *     '.'                  rest
 *     '-'                  hold the previous lead note
 *   Drum lines use 'K' kick, 'S' snare, 'h' hi-hat.
 *
 * The stream
 *   Engine: a saw plus a narrow pulse plus a sub octave, low passed harder
 *   off the throttle, pitch following speed through gears.  Siren: a sine
 *   whose pitch wails up and down.  Horn: two detuned squares.  Hum: brown
 *   noise, the city in the distance.
 * ----------------------------------------------------------------------------
 */

#include "audio.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "petelib_random.h"
#include "petelib_synth.h"

#include "game.h"
#include "netgame.h"
#include "human.h"
#include "mission.h"
#include "vehicle.h"

#define SAMPLE_RATE 22050
#define MAX_SFX_SECONDS 1.6f
#define MAX_SFX_SAMPLES (SAMPLE_RATE * 16 / 10 + 1) /* MAX_SFX_SECONDS, as a constant */
#define TWO_PI 6.28318530718f
#define MAX_VOICES 4
#define MAX_ARP_STEPS 6
#define MUSIC_STEPS 64
#define STREAM_FRAMES 1024
#define SIREN_HEARING 160.0f

typedef pl_synth_oscillator_t oscillator_t;
#define OSC_SINE PL_SYNTH_OSCILLATOR_SINE
#define OSC_SQUARE PL_SYNTH_OSCILLATOR_SQUARE
#define OSC_SAW PL_SYNTH_OSCILLATOR_SAW
#define OSC_TRIANGLE PL_SYNTH_OSCILLATOR_TRIANGLE
#define OSC_NOISE PL_SYNTH_OSCILLATOR_NOISE

typedef pl_synth_envelope_t envelope_t;
#define ENVELOPE_DECAY PL_SYNTH_ENVELOPE_DECAY
#define ENVELOPE_HOLD PL_SYNTH_ENVELOPE_HOLD

typedef pl_synth_voice_t synth_voice_t;

typedef struct synth_sound_s
{
    int voice_count;
    synth_voice_t voices[MAX_VOICES];
    float hearing; /* meters until silent (positional)    */
}
synth_sound_t;

#define TONE(osc, f0, f1, dur, att, vol, lp)                                                       \
    { osc, f0, f1, dur, att, vol, lp, 0.0f, 0.0f, 0, { 0 }, ENVELOPE_DECAY, 0.0f, 0.0f, 0.0f }

#define DELAYED(osc, f0, f1, dur, att, vol, lp, delay)                                             \
    { osc, f0, f1, dur, att, vol, lp, delay, 0.0f, 0, { 0 }, ENVELOPE_DECAY, 0.0f, 0.0f, 0.0f }

/* ========================================================================== */
/* Recipes                                                                    */
/* ========================================================================== */

static const synth_sound_t sfx_recipes[SFX_COUNT] =
{
    [SFX_PISTOL] =
    {
        3,
                     {
                         TONE(OSC_NOISE, 0.0f, 0.0f, 0.20f, 0.001f, 0.85f, 0.45f),
                         TONE(OSC_SINE, 190.0f, 55.0f, 0.12f, 0.001f, 0.55f, 1.0f),
                         TONE(OSC_SQUARE, 1400.0f, 600.0f, 0.02f, 0.001f, 0.15f, 0.8f),
                     }
                     ,
                     160.0f
                     }
                     ,
    [SFX_SMG] =
    {
        2,
                  {
                      TONE(OSC_NOISE, 0.0f, 0.0f, 0.10f, 0.001f, 0.75f, 0.55f),
                      TONE(OSC_SINE, 240.0f, 80.0f, 0.07f, 0.001f, 0.45f, 1.0f),
                  }
                  ,
                  150.0f
                  }
                  ,
    [SFX_SHOTGUN] =
    {
        3,
                      {
                          TONE(OSC_NOISE, 0.0f, 0.0f, 0.42f, 0.001f, 1.0f, 0.30f),
                          TONE(OSC_SINE, 130.0f, 38.0f, 0.30f, 0.001f, 0.70f, 1.0f),
                          TONE(OSC_NOISE, 0.0f, 0.0f, 0.06f, 0.001f, 0.40f, 0.9f),
                      }
                      ,
                      180.0f
                      }
                      ,
    [SFX_RIFLE] =
    {
        3,
                    {
                        TONE(OSC_NOISE, 0.0f, 0.0f, 0.24f, 0.001f, 0.85f, 0.60f),
                        TONE(OSC_SAW, 320.0f, 70.0f, 0.12f, 0.001f, 0.30f, 0.5f),
                        TONE(OSC_SINE, 150.0f, 45.0f, 0.16f, 0.001f, 0.50f, 1.0f),
                    }
                    ,
                    200.0f
                    }
                    ,
    [SFX_RELOAD] =
    {
        3,
                     {
                         TONE(OSC_SQUARE, 1900.0f, 1500.0f, 0.025f, 0.001f, 0.18f, 0.7f),
                         DELAYED(OSC_NOISE, 0.0f, 0.0f, 0.05f, 0.001f, 0.30f, 0.5f, 0.2f),
                         DELAYED(OSC_SQUARE, 1300.0f, 1700.0f, 0.03f, 0.001f, 0.20f, 0.7f, 0.35f),
                     }
                     ,
                     30.0f
                     }
                     ,
    [SFX_EMPTY] =
    {
        1,
                    {
                        TONE(OSC_SQUARE, 1300.0f, 1100.0f, 0.03f, 0.001f, 0.15f, 0.7f),
                    }
                    ,
                    20.0f
                    }
                    ,
    [SFX_SWITCH] =
    {
        2,
                     {
                         TONE(OSC_TRIANGLE, 900.0f, 650.0f, 0.05f, 0.001f, 0.25f, 0.9f),
                         DELAYED(OSC_NOISE, 0.0f, 0.0f, 0.04f, 0.001f, 0.2f, 0.4f, 0.05f),
                     }
                     ,
                     20.0f
                     }
                     ,
    [SFX_THROW] =
    {
        1,
                    {
                        TONE(OSC_NOISE, 0.0f, 0.0f, 0.20f, 0.06f, 0.35f, 0.18f),
                    }
                    ,
                    25.0f
                    }
                    ,
    [SFX_CLINK] =
    {
        1,
                    {
                        TONE(OSC_TRIANGLE, 2300.0f, 2000.0f, 0.07f, 0.001f, 0.25f, 1.0f),
                    }
                    ,
                    30.0f
                    }
                    ,
    [SFX_RICOCHET] =
    {
        1,
                       {
                           TONE(OSC_SINE, 2600.0f, 900.0f, 0.20f, 0.001f, 0.18f, 1.0f),
                       }
                       ,
                       60.0f
                       }
                       ,
    [SFX_EXPLOSION] =
    {
        4,
                        {
                            TONE(OSC_NOISE, 0.0f, 0.0f, 1.4f, 0.002f, 1.0f, 0.10f),
                            TONE(OSC_SINE, 80.0f, 24.0f, 1.0f, 0.002f, 0.9f, 1.0f),
                            TONE(OSC_NOISE, 0.0f, 0.0f, 0.35f, 0.001f, 0.6f, 0.55f),
                            DELAYED(OSC_NOISE, 0.0f, 0.0f, 0.9f, 0.05f, 0.25f, 0.05f, 0.4f),
                        }
                        ,
                        300.0f
                        }
                        ,
    [SFX_IGNITE] =
    {
        2,
                     {
                         TONE(OSC_NOISE, 0.0f, 0.0f, 0.7f, 0.12f, 0.6f, 0.15f),
                         TONE(OSC_SINE, 110.0f, 55.0f, 0.4f, 0.05f, 0.4f, 1.0f),
                     }
                     ,
                     80.0f
                     }
                     ,
    [SFX_CRASH] =
    {
        4,
                    {
                        TONE(OSC_NOISE, 0.0f, 0.0f, 0.5f, 0.002f, 0.7f, 0.30f),
                        TONE(OSC_SQUARE, 240.0f, 70.0f, 0.3f, 0.002f, 0.2f, 0.4f),
                        TONE(OSC_TRIANGLE, 900.0f, 650.0f, 0.35f, 0.002f, 0.15f, 1.0f),
                        TONE(OSC_SINE, 90.0f, 40.0f, 0.3f, 0.002f, 0.5f, 1.0f),
                    }
                    ,
                    120.0f
                    }
                    ,
    [SFX_BUMP] =
    {
        2,
                   {
                       TONE(OSC_SINE, 170.0f, 90.0f, 0.12f, 0.002f, 0.5f, 1.0f),
                       TONE(OSC_NOISE, 0.0f, 0.0f, 0.07f, 0.002f, 0.3f, 0.3f),
                   }
                   ,
                   60.0f
                   }
                   ,
    [SFX_THUD] =
    {
        2,
                   {
                       TONE(OSC_SINE, 130.0f, 55.0f, 0.14f, 0.002f, 0.7f, 1.0f),
                       TONE(OSC_NOISE, 0.0f, 0.0f, 0.09f, 0.002f, 0.4f, 0.2f),
                   }
                   ,
                   60.0f
                   }
                   ,
    [SFX_DOOR] =
    {
        2,
                   {
                       TONE(OSC_SQUARE, 320.0f, 200.0f, 0.06f, 0.002f, 0.18f, 0.4f),
                       TONE(OSC_NOISE, 0.0f, 0.0f, 0.06f, 0.002f, 0.3f, 0.25f),
                   }
                   ,
                   30.0f
                   }
                   ,
    [SFX_HURT] =
    {
        2,
                   {
                       TONE(OSC_NOISE, 0.0f, 0.0f, 0.10f, 0.002f, 0.35f, 0.35f),
                       TONE(OSC_SINE, 420.0f, 200.0f, 0.10f, 0.002f, 0.2f, 1.0f),
                   }
                   ,
                   40.0f
                   }
                   ,
    [SFX_DEATH] =
    {
        2,
                    {
                        TONE(OSC_SINE, 320.0f, 110.0f, 0.3f, 0.002f, 0.25f, 1.0f),
                        TONE(OSC_NOISE, 0.0f, 0.0f, 0.2f, 0.01f, 0.2f, 0.2f),
                    }
                    ,
                    50.0f
                    }
                    ,
    [SFX_CASH] =
    {
        1,
                   {
                       {
                           OSC_TRIANGLE,
                         1320.0f,
                         0.0f,
                         0.25f,
                         0.002f,
                         0.25f,
                         0.9f,
                         0.0f,
                         0.06f,
                         2,
                         {
                             1.0f, 1.5f, 0.0f, 0.0f, 0.0f, 0.0f
                         }
                         ,
                         ENVELOPE_DECAY,
                         1.5f,
                         0.0f,
                         0.0f
                         }
                         ,
                   }
                   ,
                   30.0f
                   }
                   ,
    [SFX_PICKUP] =
    {
        1,
                     {
                         {
                             OSC_TRIANGLE,
                           880.0f,
                           0.0f,
                           0.22f,
                           0.002f,
                           0.25f,
                           0.9f,
                           0.0f,
                           0.05f,
                           3,
                           {
                               1.0f, 1.26f, 1.5f, 0.0f, 0.0f, 0.0f
                           }
                           ,
                           ENVELOPE_DECAY,
                           1.5f,
                           0.0f,
                           0.0f
                           }
                           ,
                     }
                     ,
                     30.0f
                     }
                     ,
    [SFX_HEAT_UP] =
    {
        1,
                      {
                          {
                              OSC_SQUARE,
                            760.0f,
                            0.0f,
                            0.6f,
                            0.002f,
                            0.13f,
                            0.6f,
                            0.0f,
                            0.15f,
                            4,
                            {
                                1.0f, 1.25f, 1.0f, 1.25f, 0.0f, 0.0f
                            }
                            ,
                            ENVELOPE_HOLD,
                            0.0f,
                            0.0f,
                            0.0f
                            }
                            ,
                      }
                      ,
                      0.0f
                      }
                      ,
    [SFX_HEAT_CLEAR] =
    {
        1,
                         {
                             TONE(OSC_TRIANGLE, 900.0f, 450.0f, 0.45f, 0.01f, 0.22f, 1.0f),
                         }
                         ,
                         0.0f
                         }
                         ,
    [SFX_MISSION_START] =
    {
        2,
                            {
                                {
                                    OSC_SQUARE,
                                  392.0f,
                                  0.0f,
                                  0.55f,
                                  0.002f,
                                  0.12f,
                                  0.6f,
                                  0.0f,
                                  0.12f,
                                  3,
                                  {
                                      1.0f, 1.26f, 1.5f, 0.0f, 0.0f, 0.0f
                                  }
                                  ,
                                  ENVELOPE_DECAY,
                                  1.2f,
                                  0.0f,
                                  0.0f
                                  }
                                  ,
                                TONE(OSC_TRIANGLE, 196.0f, 0.0f, 0.55f, 0.01f, 0.15f, 1.0f),
                            }
                            ,
                            0.0f
                            }
                            ,
    [SFX_MISSION_PASSED] =
    {
        3,
                             {
                                 {
                                     OSC_SQUARE,
                                   392.0f,
                                   0.0f,
                                   1.4f,
                                   0.002f,
                                   0.13f,
                                   0.6f,
                                   0.0f,
                                   0.14f,
                                   6,
                                   {
                                       1.0f, 1.26f, 1.5f, 1.26f, 1.5f, 2.0f
                                   }
                                   ,
                                   ENVELOPE_DECAY,
                                   1.0f,
                                   0.0f,
                                   0.0f
                                   }
                                   ,
                                 {
                                     OSC_TRIANGLE,
                                   196.0f,
                                   0.0f,
                                   1.4f,
                                   0.02f,
                                   0.18f,
                                   1.0f,
                                   0.0f,
                                   0.0f,
                                   0,
                                   {
                                       0
                                   }
                                   ,
                                   ENVELOPE_HOLD,
                                   0.0f,
                                   5.0f,
                                   0.004f
                                   }
                                   ,
                                 TONE(OSC_NOISE, 0.0f, 0.0f, 0.9f, 0.1f, 0.05f, 0.9f),
                             }
                             ,
                             0.0f
                             }
                             ,
    [SFX_MISSION_FAILED] =
    {
        2,
                             {
                                 {
                                     OSC_SQUARE,
                                   440.0f,
                                   0.0f,
                                   1.0f,
                                   0.002f,
                                   0.13f,
                                   0.5f,
                                   0.0f,
                                   0.2f,
                                   4,
                                   {
                                       1.0f, 0.84f, 0.75f, 0.5f, 0.0f, 0.0f
                                   }
                                   ,
                                   ENVELOPE_DECAY,
                                   1.0f,
                                   0.0f,
                                   0.0f
                                   }
                                   ,
                                 TONE(OSC_SAW, 110.0f, 80.0f, 1.0f, 0.02f, 0.12f, 0.3f),
                             }
                             ,
                             0.0f
                             }
                             ,
    [SFX_OBJECTIVE] =
    {
        1,
                        {
                            {
                                OSC_TRIANGLE,
                              660.0f,
                              0.0f,
                              0.3f,
                              0.002f,
                              0.22f,
                              0.9f,
                              0.0f,
                              0.08f,
                              2,
                              {
                                  1.0f, 1.5f, 0.0f, 0.0f, 0.0f, 0.0f
                              }
                              ,
                              ENVELOPE_DECAY,
                              1.5f,
                              0.0f,
                              0.0f
                              }
                              ,
                        }
                        ,
                        0.0f
                        }
                        ,
    [SFX_MENU_MOVE] =
    {
        1,
                        {
                            TONE(OSC_TRIANGLE, 660.0f, 0.0f, 0.05f, 0.002f, 0.20f, 0.8f),
                        }
                        ,
                        0.0f
                        }
                        ,
    [SFX_MENU_CONFIRM] =
    {
        1,
                           {
                               {
                                   OSC_SQUARE,
                                 660.0f,
                                 0.0f,
                                 0.16f,
                                 0.002f,
                                 0.14f,
                                 0.6f,
                                 0.0f,
                                 0.05f,
                                 2,
                                 {
                                     1.0f, 1.5f, 0.0f, 0.0f, 0.0f, 0.0f
                                 }
                                 ,
                                 ENVELOPE_DECAY,
                                 2.0f,
                                 0.0f,
                                 0.0f
                                 }
                                 ,
                           }
                           ,
                           0.0f
                           }
                           ,
    [SFX_MENU_BACK] =
    {
        1,
                        {
                            TONE(OSC_TRIANGLE, 440.0f, 330.0f, 0.10f, 0.002f, 0.20f, 0.8f),
                        }
                        ,
                        0.0f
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
    static float buffer[MAX_SFX_SAMPLES];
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
    float root_hz;
    int scale[7];
    const char *bass;
    const char *lead;
    const char *drums;
}
music_recipe_t;

static const music_recipe_t music_recipes[MUSIC_COUNT] =
{
    [MUSIC_TITLE] =
    {
        96.0f, 73.42f,
        {
            0, 2, 3, 5, 7, 8, 10
        }
        ,
        "0...0.0." "5...5.4." "3...3.3." "4...4.6." "0...0.0." "5...5.4." "3...3.2." "4.......",
        "7---9-a-" "c-------" "a---9-7-" "9-------" "7---9-a-" "c---d---" "e-d-c-a-" "9-------",
        "K..hS..h" "K..hS.hh" "K..hS..h" "K.KhS.hh" "K..hS..h" "K..hS.hh" "K..hS..h" "K.KhS.SS",
    }
    ,
    [MUSIC_ACTION] =
    {
        138.0f, 65.41f,
        {
            0, 2, 3, 5, 7, 8, 10
        }
        ,
        "0.00.0.3" "0.00.0.4" "5.55.5.4" "3.33.2.1" "0.00.0.3" "0.00.0.4" "6.66.5.4" "5.5.4.4.",
        "7.....9." "a...9..." "c.....a." "9...7..." "7.....9." "a...c..." "d...c.a." "9-------",
        "K.hKS.hh" "K.hKS.hh" "K.hKS.hh" "K.hKS.SS" "K.hKS.hh" "K.hKS.hh" "K.hKS.hh" "KKS.SSSS",
    }
    ,
}
;

static float semitones(const float base_hz, const int offset)
{
    return base_hz * powf(2.0f, (float)offset / 12.0f);
}

static int degree_of(const char glyph)
{
    if (glyph >= '0' && glyph <= '9')
    {
        return glyph - '0';
    }
    if (glyph >= 'a' && glyph <= 'e')
    {
        return 10 + (glyph - 'a');
    }
    return -1;
}

static int degree_semitones(const music_recipe_t *const recipe, const int degree)
{
    return recipe->scale[degree % 7] + 12 * (degree / 7);
}

static void render_drum(float *const buffer, const int sample_count, const int start,
                        const char glyph)
{
    switch (glyph)
    {
    case 'K':
    {
        const synth_voice_t body = TONE(OSC_SINE, 140.0f, 40.0f, 0.24f, 0.001f, 0.65f, 1.0f);
        const synth_voice_t click = TONE(OSC_NOISE, 0.0f, 0.0f, 0.02f, 0.001f, 0.15f, 0.5f);
        pl_synth_render_voice(buffer, sample_count, start, &body, SAMPLE_RATE, true);
        pl_synth_render_voice(buffer, sample_count, start, &click, SAMPLE_RATE, true);
        break;
    }
    case 'S':
    {
        const synth_voice_t snap = TONE(OSC_NOISE, 0.0f, 0.0f, 0.18f, 0.001f, 0.30f, 0.6f);
        const synth_voice_t tone = TONE(OSC_TRIANGLE, 200.0f, 150.0f, 0.08f, 0.001f, 0.18f, 1.0f);
        pl_synth_render_voice(buffer, sample_count, start, &snap, SAMPLE_RATE, true);
        pl_synth_render_voice(buffer, sample_count, start, &tone, SAMPLE_RATE, true);
        break;
    }
    case 'h':
    {
        const synth_voice_t hat = TONE(OSC_NOISE, 0.0f, 0.0f, 0.04f, 0.001f, 0.06f, 0.95f);
        pl_synth_render_voice(buffer, sample_count, start, &hat, SAMPLE_RATE, true);
        break;
    }
    default:
        break;
    }
}

static Sound build_music(const music_recipe_t *const recipe)
{
    const float step_seconds = 60.0f / recipe->beats_per_minute / 2.0f;
    const int sample_count = (int)(step_seconds * (float)MUSIC_STEPS * (float)SAMPLE_RATE);
    float *const buffer =
        (float *)MemAlloc((unsigned int)sample_count * (unsigned int)sizeof(float));
    const float lead_root = recipe->root_hz * 2.0f;

    for (int step = 0; step < MUSIC_STEPS; ++step)
    {
        const int start = (int)((float)step * step_seconds * (float)SAMPLE_RATE);
        const int bass_degree = degree_of(recipe->bass[step]);
        if (bass_degree >= 0)
        {
            const float frequency =
                semitones(recipe->root_hz, degree_semitones(recipe, bass_degree));
            const synth_voice_t pluck =
            {
                OSC_SAW, frequency, 0.0f,  step_seconds * 1.8f,
                                          0.003f,  0.22f,     0.16f, 0.0f,
                                          0.0f,    0,
                                          {
                                              0
                                          }
                                          , ENVELOPE_DECAY,
                                          1.6f,    0.0f,      0.0f
                                          }
                                          ;
            const synth_voice_t sub =
            {
                OSC_SINE, frequency * 0.5f,
                                        0.0f,     step_seconds * 1.6f,
                                        0.003f,   0.2f,
                                        1.0f,     0.0f,
                                        0.0f,     0,
                                        {
                                            0
                                        }
                                        ,    ENVELOPE_DECAY,
                                        1.4f,     0.0f,
                                        0.0f
                                        }
                                        ;
            pl_synth_render_voice(buffer, sample_count, start, &pluck, SAMPLE_RATE, true);
            pl_synth_render_voice(buffer, sample_count, start, &sub, SAMPLE_RATE, true);
        }
        const int lead_degree = degree_of(recipe->lead[step]);
        if (lead_degree >= 0)
        {
            int length = 1;
            while (step + length < MUSIC_STEPS && recipe->lead[step + length] == '-')
            {
                ++length;
            }
            const float frequency = semitones(lead_root, degree_semitones(recipe, lead_degree));
            const float duration = step_seconds * (float)length;
            const synth_voice_t tone =
            {
                OSC_SAW, frequency,     0.0f, duration, 0.02f,
                                         0.06f,   0.22f,         0.0f, 0.0f,     0,
                                         {
                                             0
                                         }
                                         ,   ENVELOPE_HOLD, 0.0f, 5.0f,     0.006f
                                         }
                                         ;
            const synth_voice_t body =
            {
                OSC_TRIANGLE, frequency,     0.0f, duration, 0.02f,
                                         0.08f,        1.0f,          0.0f, 0.0f,     0,
                                         {
                                             0
                                         }
                                         ,        ENVELOPE_HOLD, 0.0f, 5.0f,     0.006f
                                         }
                                         ;
            pl_synth_render_voice(buffer, sample_count, start, &tone, SAMPLE_RATE, true);
            pl_synth_render_voice(buffer, sample_count, start, &body, SAMPLE_RATE, true);
        }
        render_drum(buffer, sample_count, start, recipe->drums[step]);
    }
    Wave wave = pl_synth_make_wave(buffer, sample_count, SAMPLE_RATE);
    MemFree(buffer);
    const Sound sound = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return sound;
}

/* ========================================================================== */
/* Stream                                                                     */
/* ========================================================================== */

static void update_stream_targets(game_t *const game)
{
    audio_state_t *const audio = &game->audio;
    const bool live = game->screen == GAME_SCREEN_PLAYING && !game->paused;
    const entity_t *const player = game_player_const(game);
    const entity_t *const car = (live && player != NULL && player->state == HUMAN_STATE_IN_VEHICLE)
                                    ? entity_from_handle_const(game, player->vehicle)
                                    : NULL;

    /* Engine. */
    if (car != NULL && vehicle_is_drivable(car))
    {
        const float speed = fabsf(car->forward_speed);
        const float gear_span = 9.0f;
        int gear = (int)(speed / gear_span);
        gear = gear > 4 ? 4 : gear;
        const float within = (speed - (float)gear * gear_span) / gear_span;
        audio->engine_target_frequency = 38.0f + fminf(within, 1.2f) * 46.0f + (float)gear * 6.0f +
                                         (car->ctl_throttle > 0.1f ? 8.0f : 0.0f);
        audio->engine_target_volume = car->ctl_throttle > 0.1f ? 0.5f : 0.3f;
    }
    else
    {
        audio->engine_target_volume = 0.0f;
    }

    /* Nearest siren and horn. */
    float siren_distance = 1.0e9f;
    float horn = 0.0f;
    const Vector3 ear = game->camera.position;
    if (live)
    {
        for (int index = 0; index < MAX_ENTITIES; ++index)
        {
            const entity_t *const vehicle = &game->entities[index];
            if (!entity_is_live(vehicle) || vehicle->kind != ENTITY_KIND_VEHICLE)
            {
                continue;
            }
            const float dx = vehicle->position.x - ear.x;
            const float dz = vehicle->position.z - ear.z;
            const float distance = sqrtf(dx * dx + dz * dz);
            if ((vehicle->flags & ENTITY_FLAG_SIREN) != 0u && distance < siren_distance)
            {
                siren_distance = distance;
            }
            if (vehicle->horn_timer > 0.0f && distance < 60.0f)
            {
                horn = fmaxf(horn, 1.0f - distance / 60.0f);
            }
        }
    }
    audio->siren_target_volume = siren_distance < SIREN_HEARING
                                     ? powf(1.0f - siren_distance / SIREN_HEARING, 1.5f) * 0.35f
                                     : 0.0f;
    audio->horn_target_volume = horn * 0.3f;
    audio->hum_volume = live ? 0.05f + 0.03f * (1.0f - game_night_factor(game)) : 0.0f;
}

static void fill_stream(audio_state_t *const audio, short *const out, const int frames)
{
    for (int frame = 0; frame < frames; ++frame)
    {
        float mix = 0.0f;

        audio->engine_frequency +=
            (audio->engine_target_frequency - audio->engine_frequency) * 0.0016f;
        audio->engine_volume += (audio->engine_target_volume - audio->engine_volume) * 0.0012f;
        if (audio->engine_volume > 0.0005f)
        {
            audio->engine_phase += audio->engine_frequency / (float)SAMPLE_RATE;
            audio->engine_phase -= floorf(audio->engine_phase);
            audio->engine_sub_phase += audio->engine_frequency * 0.5f / (float)SAMPLE_RATE;
            audio->engine_sub_phase -= floorf(audio->engine_sub_phase);
            const float saw = 2.0f * audio->engine_phase - 1.0f;
            const float pulse = audio->engine_phase < 0.2f ? 1.0f : -0.25f;
            const float sub = sinf(audio->engine_sub_phase * TWO_PI);
            const float raw =
                0.4f * saw + 0.35f * pulse + 0.35f * sub + pl_synth_noise_sample() * 0.04f;
            audio->engine_filter +=
                (0.12f + audio->engine_volume * 0.3f) * (raw - audio->engine_filter);
            mix += audio->engine_filter * audio->engine_volume;
        }

        audio->siren_volume += (audio->siren_target_volume - audio->siren_volume) * 0.0008f;
        if (audio->siren_volume > 0.0005f)
        {
            audio->siren_time += 1.0f / (float)SAMPLE_RATE;
            const float wail = 0.5f + 0.5f * sinf(audio->siren_time * TWO_PI * 0.35f);
            const float frequency = 620.0f + 520.0f * wail;
            audio->siren_phase += frequency / (float)SAMPLE_RATE;
            audio->siren_phase -= floorf(audio->siren_phase);
            mix += (sinf(audio->siren_phase * TWO_PI) * 0.8f +
                    (audio->siren_phase < 0.5f ? 0.2f : -0.2f)) *
                   audio->siren_volume;
        }

        audio->horn_volume += (audio->horn_target_volume - audio->horn_volume) * 0.004f;
        if (audio->horn_volume > 0.0005f)
        {
            audio->horn_phase += 1.0f / (float)SAMPLE_RATE;
            const float a = fmodf(audio->horn_phase * 392.0f, 1.0f) < 0.5f ? 1.0f : -1.0f;
            const float b = fmodf(audio->horn_phase * 494.0f, 1.0f) < 0.5f ? 1.0f : -1.0f;
            mix += (a + b) * 0.35f * audio->horn_volume;
        }

        /* Distant city: brown noise. */
        audio->hum_filter += 0.02f * (pl_synth_noise_sample() - audio->hum_filter);
        mix += audio->hum_filter * audio->hum_volume * 3.0f;

        out[frame] = (short)(tanhf(mix * audio->sfx_volume) * 30000.0f);
    }
}

/* ========================================================================== */
/* Public API                                                                 */
/* ========================================================================== */

void audio_init(game_t *const game)
{
    audio_state_t *const audio = &game->audio;
    memset(audio, 0, sizeof(*audio));
    audio->current_music = MUSIC_NONE;
    audio->sfx_volume = 0.85f;
    audio->ready = !game->headless && IsAudioDeviceReady();
    if (!audio->ready)
    {
        return;
    }
    pl_synth_set_noise_seed(0x2545f491u);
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
    SetAudioStreamBufferSizeDefault(STREAM_FRAMES);
    audio->stream = LoadAudioStream(SAMPLE_RATE, 16, 1);
    audio->stream_ready = IsAudioStreamValid(audio->stream);
    audio->engine_frequency = 40.0f;
    if (audio->stream_ready)
    {
        static short silence[STREAM_FRAMES];
        UpdateAudioStream(audio->stream, silence, STREAM_FRAMES);
        PlayAudioStream(audio->stream);
    }
}

void audio_shutdown(game_t *const game)
{
    audio_state_t *const audio = &game->audio;
    if (!audio->ready)
    {
        return;
    }
    if (audio->stream_ready)
    {
        StopAudioStream(audio->stream);
        UnloadAudioStream(audio->stream);
        audio->stream_ready = false;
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
    if (!audio->ready)
    {
        return;
    }

    /* Music: the title theme on menus, a tense loop during fights. */
    music_id_t wanted = MUSIC_NONE;
    float volume = 0.0f;
    if (game->screen == GAME_SCREEN_TITLE || game->ending_timer > 0.0f)
    {
        wanted = MUSIC_TITLE;
        volume = 0.5f;
    }
    else if (game->mission.phase == MISSION_PHASE_RUNNING || game->heat.level >= 2)
    {
        wanted = MUSIC_ACTION;
        volume = game->paused ? 0.12f : 0.26f;
    }
    audio_play_music(game, wanted);
    audio->music_volume += (volume - audio->music_volume) * 0.05f;
    if (audio->current_music != MUSIC_NONE)
    {
        const Sound track = audio->music[audio->current_music];
        SetSoundVolume(track, audio->music_volume);
        if (!IsSoundPlaying(track))
        {
            PlaySound(track);
        }
    }

    if (audio->stream_ready)
    {
        update_stream_targets(game);
        static short buffer[STREAM_FRAMES];
        while (IsAudioStreamProcessed(audio->stream))
        {
            fill_stream(audio, buffer, STREAM_FRAMES);
            UpdateAudioStream(audio->stream, buffer, STREAM_FRAMES);
        }
    }
}

static void play_voice(audio_state_t *const audio, const sfx_id_t sfx, const float pitch,
                       const float volume, const float pan)
{
    const int voice = audio->next_voice[sfx];
    audio->next_voice[sfx] = (voice + 1) % AUDIO_VOICES_PER_SOUND;
    const Sound sound = audio->voices[sfx][voice];
    SetSoundPitch(sound, pitch);
    SetSoundVolume(sound, audio->sfx_volume * volume);
    SetSoundPan(sound, pan);
    PlaySound(sound);
}

/* Hosting: sounds made by the world are replayed on clients. */
static void record_sound(game_t *const game, const net_event_kind_t kind, const sfx_id_t sfx,
                         const Vector3 position, const float volume, const float pitch_variation)
{
    if (!netgame_recording(game))
    {
        return;
    }
    net_event_t event;
    memset(&event, 0, sizeof(event));
    event.kind = (unsigned char)kind;
    event.shooter = -1;
    event.count = (int)sfx;
    event.a = position;
    event.value = volume;
    event.value2 = pitch_variation;
    netgame_record(game, &event);
}

void audio_play(game_t *const game, const sfx_id_t sfx, const float pitch_variation)
{
    record_sound(game, NET_EVENT_SOUND_2D, sfx, CLITERAL(Vector3)
    {
        0.0f, 0.0f, 0.0f
    }
    , 1.0f,
                 pitch_variation);
    audio_state_t *const audio = &game->audio;
    if (!audio->ready || sfx < 0 || sfx >= SFX_COUNT)
    {
        return;
    }
    play_voice(audio, sfx, 1.0f + pl_random_float_range(-pitch_variation, pitch_variation), 1.0f,
               0.5f);
}

void audio_play_at(game_t *const game, const sfx_id_t sfx, const Vector3 position,
                   const float volume, const float pitch_variation)
{
    record_sound(game, NET_EVENT_SOUND, sfx, position, volume, pitch_variation);
    audio_state_t *const audio = &game->audio;
    if (!audio->ready || sfx < 0 || sfx >= SFX_COUNT)
    {
        return;
    }
    const float hearing = sfx_recipes[sfx].hearing > 0.0f ? sfx_recipes[sfx].hearing : 60.0f;
    const Vector3 ear = game->camera.position;
    const float dx = position.x - ear.x;
    const float dy = position.y - ear.y;
    const float dz = position.z - ear.z;
    const float distance = sqrtf(dx * dx + dy * dy + dz * dz);
    if (distance > hearing)
    {
        return;
    }
    const float falloff = powf(1.0f - distance / hearing, 1.6f);
    /* Pan: 1 is fully left in raylib's mixer. */
    const Vector3 right = yaw_right(game->camera.yaw);
    const float side = distance > 0.5f ? (dx * right.x + dz * right.z) / distance : 0.0f;
    const float pan = 0.5f - 0.4f * side;
    play_voice(audio, sfx, 1.0f + pl_random_float_range(-pitch_variation, pitch_variation),
               volume * falloff, pan);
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
    audio->music_volume = 0.0f;
}
