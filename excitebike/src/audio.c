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
 *   Each track is eight bars of eighth notes written as text, one character
 *   per eighth:
 *     '0'..'9', 'a'..'e'   scale degree (7 per octave)
 *     '.'                  rest
 *     '-'                  hold the previous lead note
 *   Drum lines use 'K' kick, 'S' snare, 'h' hi-hat.  Notes that ring past
 *   the end of the buffer wrap to its start so the loop is seamless.
 *
 * The engines
 *   One AudioStream, refilled on the main thread.  Each engine voice is a
 *   saw plus a narrow pulse plus a sub octave, low passed harder when the
 *   throttle is closed, with noise mixed in when the engine is stalled or
 *   the ground is rough.  Pitch follows speed through four "gears".
 * ----------------------------------------------------------------------------
 */

#include "audio.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "petelib_random.h"
#include "petelib_synth.h"

#include "game.h"
#include "race.h"

#define SAMPLE_RATE 22050
#define MAX_SFX_SECONDS 1.4f
#define TWO_PI 6.28318530718f
#define MAX_VOICES 4
#define MAX_ARP_STEPS 6
#define MUSIC_STEPS 64
#define ENGINE_BUFFER_FRAMES 1024
#define MUSIC_VOLUME_MENU 0.50f
#define MUSIC_VOLUME_RACE 0.26f
#define ENGINE_HEARING 900.0f
#define GEAR_SPAN 135.0f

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
}
synth_sound_t;

/* Shorthand for the common case: no delay, arpeggio or vibrato. */
#define TONE(osc, f0, f1, dur, att, vol, lp)                                                       \
    { osc, f0, f1, dur, att, vol, lp, 0.0f, 0.0f, 0, { 0 }, ENVELOPE_DECAY, 0.0f, 0.0f, 0.0f }

/* ========================================================================== */
/* Sound effect recipes                                                       */
/* ========================================================================== */

static const synth_sound_t sfx_recipes[SFX_COUNT] =
{
    [SFX_TAKEOFF] =
    {
        2,
                      {
                          TONE(OSC_NOISE, 0.0f, 0.0f, 0.28f, 0.06f, 0.20f, 0.30f),
                          TONE(OSC_SINE, 260.0f, 420.0f, 0.18f, 0.02f, 0.06f, 1.0f),
                      }
                      }
                      ,
    [SFX_LAND] =
    {
        2,
                   {
                       TONE(OSC_SINE, 130.0f, 48.0f, 0.13f, 0.002f, 0.55f, 1.0f),
                       TONE(OSC_NOISE, 0.0f, 0.0f, 0.09f, 0.002f, 0.35f, 0.18f),
                   }
                   }
                   ,
    [SFX_PERFECT] =
    {
        3,
                      {
                          {
                              OSC_TRIANGLE,
                            880.0f,
                            0.0f,
                            0.42f,
                            0.002f,
                            0.20f,
                            0.8f,
                            0.0f,
                            0.05f,
                            4,
                            {
                                1.0f, 1.26f, 1.5f, 2.0f, 0.0f, 0.0f
                            }
                            ,
                            ENVELOPE_DECAY,
                            1.8f,
                            0.0f,
                            0.0f
                            }
                            ,
                          TONE(OSC_SINE, 1760.0f, 0.0f, 0.3f, 0.002f, 0.07f, 1.0f),
                          TONE(OSC_SINE, 130.0f, 48.0f, 0.12f, 0.002f, 0.40f, 1.0f),
                      }
                      }
                      ,
    [SFX_ROUGH] =
    {
        2,
                    {
                        TONE(OSC_NOISE, 0.0f, 0.0f, 0.22f, 0.002f, 0.50f, 0.25f),
                        TONE(OSC_SQUARE, 170.0f, 70.0f, 0.18f, 0.002f, 0.16f, 0.4f),
                    }
                    }
                    ,
    [SFX_CRASH] =
    {
        4,
                    {
                        TONE(OSC_NOISE, 0.0f, 0.0f, 0.55f, 0.002f, 0.60f, 0.32f),
                        TONE(OSC_SQUARE, 300.0f, 60.0f, 0.35f, 0.002f, 0.18f, 0.4f),
                        TONE(OSC_SINE, 1250.0f, 900.0f, 0.22f, 0.002f, 0.10f, 1.0f),
                        {
                            OSC_TRIANGLE,
                          640.0f,
                          520.0f,
                          0.3f,
                          0.002f,
                          0.12f,
                          1.0f,
                          0.12f,
                          0.0f,
                          0,
                          {
                              0
                          }
                          ,
                          ENVELOPE_DECAY,
                          2.5f,
                          0.0f,
                          0.0f
                          }
                          ,
                    }
                    }
                    ,
    [SFX_BUMP] =
    {
        2,
                   {
                       TONE(OSC_SINE, 210.0f, 120.0f, 0.08f, 0.002f, 0.40f, 1.0f),
                       TONE(OSC_NOISE, 0.0f, 0.0f, 0.05f, 0.002f, 0.25f, 0.3f),
                   }
                   }
                   ,
    [SFX_LANE] =
    {
        1,
                   {
                       TONE(OSC_TRIANGLE, 720.0f, 0.0f, 0.035f, 0.002f, 0.12f, 0.8f),
                   }
                   }
                   ,
    [SFX_OVERHEAT] =
    {
        2,
                       {
                           {
                               OSC_SQUARE,
                             900.0f,
                             0.0f,
                             0.48f,
                             0.002f,
                             0.12f,
                             0.6f,
                             0.0f,
                             0.12f,
                             4,
                             {
                                 1.0f, 0.75f, 1.0f, 0.75f, 0.0f, 0.0f
                             }
                             ,
                             ENVELOPE_HOLD,
                             0.0f,
                             0.0f,
                             0.0f
                             }
                             ,
                           TONE(OSC_NOISE, 0.0f, 0.0f, 0.8f, 0.05f, 0.16f, 0.8f),
                       }
                       }
                       ,
    [SFX_RECOVER] =
    {
        1,
                      {
                          TONE(OSC_SAW, 55.0f, 150.0f, 0.32f, 0.01f, 0.24f, 0.3f),
                      }
                      }
                      ,
    [SFX_SPLASH] =
    {
        2,
                     {
                         TONE(OSC_NOISE, 0.0f, 0.0f, 0.32f, 0.004f, 0.38f, 0.6f),
                         TONE(OSC_SINE, 620.0f, 280.0f, 0.12f, 0.002f, 0.10f, 1.0f),
                     }
                     }
                     ,
    [SFX_MUD] =
    {
        2,
                  {
                      TONE(OSC_NOISE, 0.0f, 0.0f, 0.26f, 0.004f, 0.45f, 0.12f),
                      TONE(OSC_SINE, 95.0f, 60.0f, 0.16f, 0.002f, 0.35f, 1.0f),
                  }
                  }
                  ,
    [SFX_BALE] =
    {
        2,
                   {
                       TONE(OSC_NOISE, 0.0f, 0.0f, 0.32f, 0.002f, 0.40f, 0.16f),
                       TONE(OSC_SINE, 150.0f, 80.0f, 0.2f, 0.002f, 0.40f, 1.0f),
                   }
                   }
                   ,
    [SFX_COUNT_BEEP] =
    {
        1,
                         {
                             TONE(OSC_SQUARE, 660.0f, 0.0f, 0.2f, 0.002f, 0.14f, 0.6f),
                         }
                         }
                         ,
    [SFX_GO] =
    {
        2,
                 {
                     TONE(OSC_SQUARE, 1320.0f, 0.0f, 0.5f, 0.002f, 0.15f, 0.6f),
                     TONE(OSC_TRIANGLE, 660.0f, 0.0f, 0.5f, 0.002f, 0.15f, 1.0f),
                 }
                 }
                 ,
    [SFX_LAP] =
    {
        1,
                  {
                      {
                          OSC_TRIANGLE,
                        880.0f,
                        0.0f,
                        0.24f,
                        0.002f,
                        0.22f,
                        0.8f,
                        0.0f,
                        0.08f,
                        2,
                        {
                            1.0f, 1.335f, 0.0f, 0.0f, 0.0f, 0.0f
                        }
                        ,
                        ENVELOPE_DECAY,
                        1.5f,
                        0.0f,
                        0.0f
                        }
                        ,
                  }
                  }
                  ,
    [SFX_FINAL_LAP] =
    {
        2,
                        {
                            {
                                OSC_SQUARE,
                              660.0f,
                              0.0f,
                              0.55f,
                              0.002f,
                              0.13f,
                              0.6f,
                              0.0f,
                              0.09f,
                              4,
                              {
                                  1.0f, 1.26f, 1.5f, 2.0f, 0.0f, 0.0f
                              }
                              ,
                              ENVELOPE_DECAY,
                              1.2f,
                              0.0f,
                              0.0f
                              }
                              ,
                            TONE(OSC_SINE, 165.0f, 0.0f, 0.55f, 0.01f, 0.15f, 1.0f),
                        }
                        }
                        ,
    [SFX_FINISH] =
    {
        3,
                     {
                         {
                             OSC_SQUARE,
                           523.0f,
                           0.0f,
                           1.0f,
                           0.002f,
                           0.13f,
                           0.6f,
                           0.0f,
                           0.1f,
                           6,
                           {
                               1.0f, 1.26f, 1.5f, 2.0f, 1.5f, 2.0f
                           }
                           ,
                           ENVELOPE_DECAY,
                           1.2f,
                           0.0f,
                           0.0f
                           }
                           ,
                         {
                             OSC_TRIANGLE,
                           261.5f,
                           0.0f,
                           1.0f,
                           0.01f,
                           0.16f,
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
                         TONE(OSC_NOISE, 0.0f, 0.0f, 0.5f, 0.05f, 0.06f, 0.9f),
                     }
                     }
                     ,
    [SFX_OVERTAKE] =
    {
        1,
                       {
                           TONE(OSC_SQUARE, 990.0f, 1320.0f, 0.1f, 0.002f, 0.08f, 0.6f),
                       }
                       }
                       ,
    [SFX_HEAT_WARNING] =
    {
        1,
                           {
                               {
                                   OSC_SQUARE,
                                 1000.0f,
                                 0.0f,
                                 0.22f,
                                 0.002f,
                                 0.09f,
                                 0.6f,
                                 0.0f,
                                 0.11f,
                                 2,
                                 {
                                     1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f
                                 }
                                 ,
                                 ENVELOPE_DECAY,
                                 0.5f,
                                 0.0f,
                                 0.0f
                                 }
                                 ,
                           }
                           }
                           ,
    [SFX_MENU_MOVE] =
    {
        1,
                        {
                            TONE(OSC_TRIANGLE, 660.0f, 0.0f, 0.05f, 0.002f, 0.20f, 0.8f),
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
                           }
                           ,
    [SFX_MENU_BACK] =
    {
        1,
                        {
                            TONE(OSC_TRIANGLE, 440.0f, 330.0f, 0.10f, 0.002f, 0.20f, 0.8f),
                        }
                        }
                        ,
    [SFX_FANFARE] =
    {
        3,
                      {
                          {
                              OSC_SQUARE,
                            392.0f,
                            0.0f,
                            1.3f,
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
                            1.3f,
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
    float root_hz;    /* bass root; the lead is an octave up */
    int scale[7];     /* semitones of the seven degrees      */
    const char *bass; /* 64 characters each                  */
    const char *lead;
    const char *drums;
}
music_recipe_t;

static const music_recipe_t music_recipes[MUSIC_COUNT] =
{
    [MUSIC_TITLE] =
    {
        128.0f, 110.0f,
        {
            0, 2, 3, 5, 7, 8, 10
        }
        ,
        "0.0.0.07" "5.5.5.5." "3.3.3.3." "4.4.4.46" "0.0.0.07" "5.5.5.5." "3.3.3.4." "4.4.4.4.",
        "7---9-a-" "c---a-9-" "a---9-7-" "9---7-6-" "7---9-a-" "c---d-c-" "a-9-7-9-" "7-------",
        "K.h.S.h." "K.h.S.h." "K.h.S.h." "K.h.S.h." "K.h.S.h." "K.h.S.h." "K.h.S.h." "K.h.S.SS",
    }
    ,
    [MUSIC_MESA] =
    {
        140.0f, 82.41f,
        {
            0, 2, 3, 5, 7, 9, 10
        }
        ,
        "0.00.0.3" "0.00.0.4" "3.33.3.2" "4.4.5.6." "0.00.0.3" "0.00.0.4" "5.55.4.3" "2.3.4.6.",
        "7.9.a---" "9.7.6---" "a.c.d---" "c-a-9-7-" "7.9.a---" "c.a.9---" "7.6.4---" "6-7-----",
        "K.hKS.hh" "K.hKS.hh" "K.hKS.hh" "K.hKS.SS" "K.hKS.hh" "K.hKS.hh" "K.hKS.hh" "K.SKS.SS",
    }
    ,
    [MUSIC_PINES] =
    {
        118.0f, 73.42f,
        {
            0, 2, 3, 5, 7, 8, 10
        }
        ,
        "0...0.2." "3...3.2." "5...5.3." "4...4.2." "0...0.2." "3...3.5." "7...5.4." "3.2.0...",
        "........" "7---9---" "a---9-7-" "9-------" "........" "7---9---" "c---a---" "9---7---",
        "K...S..h" "K.K.S..h" "K...S..h" "K.K.S..h" "K...S..h" "K.K.S..h" "K...S..h" "K.K.S.SS",
    }
    ,
    [MUSIC_SALT] =
    {
        132.0f, 65.41f,
        {
            0, 2, 3, 5, 7, 8, 10
        }
        ,
        "0.0.7.0." "0.0.7.0." "5.5.c.5." "6.6.d.6." "0.0.7.0." "0.0.7.0." "3.3.a.3." "4.4.b.4.",
        "e-d-c-a-" "c-------" "a-c-d-e-" "d-------" "e-d-c-a-" "c---a---" "9-a-c-a-" "7-------",
        "K.h.S.hK" "K.h.S.h." "K.h.S.hK" "K.h.S.hh" "K.h.S.hK" "K.h.S.h." "K.h.S.hK" "K.S.S.SS",
    }
    ,
}
;

static float semitones(const float base_hz, const int offset)
{
    return base_hz * powf(2.0f, (float)offset / 12.0f);
}

/* '0'..'9', 'a'..'e' -> degree index, else -1. */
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
        const synth_voice_t body = TONE(OSC_SINE, 150.0f, 42.0f, 0.22f, 0.001f, 0.60f, 1.0f);
        const synth_voice_t click = TONE(OSC_NOISE, 0.0f, 0.0f, 0.02f, 0.001f, 0.15f, 0.5f);
        pl_synth_render_voice(buffer, sample_count, start, &body, SAMPLE_RATE, true);
        pl_synth_render_voice(buffer, sample_count, start, &click, SAMPLE_RATE, true);
        break;
    }
    case 'S':
    {
        const synth_voice_t snap = TONE(OSC_NOISE, 0.0f, 0.0f, 0.16f, 0.001f, 0.30f, 0.65f);
        const synth_voice_t tone = TONE(OSC_TRIANGLE, 220.0f, 160.0f, 0.08f, 0.001f, 0.20f, 1.0f);
        pl_synth_render_voice(buffer, sample_count, start, &snap, SAMPLE_RATE, true);
        pl_synth_render_voice(buffer, sample_count, start, &tone, SAMPLE_RATE, true);
        break;
    }
    case 'h':
    {
        const synth_voice_t hat = TONE(OSC_NOISE, 0.0f, 0.0f, 0.04f, 0.001f, 0.07f, 0.95f);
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
                                          0.003f,  0.22f,     0.18f, 0.0f,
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
                                        0.003f,   0.18f,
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
                OSC_SQUARE, frequency,     0.0f, duration, 0.01f,
                                         0.07f,      0.35f,         0.0f, 0.0f,     0,
                                         {
                                             0
                                         }
                                         ,      ENVELOPE_HOLD, 0.0f, 5.5f,     0.006f
                                         }
                                         ;
            const synth_voice_t body =
            {
                OSC_TRIANGLE, frequency,     0.0f, duration, 0.01f,
                                         0.08f,        1.0f,          0.0f, 0.0f,     0,
                                         {
                                             0
                                         }
                                         ,        ENVELOPE_HOLD, 0.0f, 5.5f,     0.006f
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
/* Engines                                                                    */
/* ========================================================================== */

/* Engine pitch and loudness for one rider. */
static void engine_target(const game_t *const game, const entity_t *const rider, const float gain,
                          engine_voice_t *const voice)
{
    if (rider == NULL || rider->crash_timer > 0.0f)
    {
        voice->target_volume = 0.0f;
        voice->roughness = 0.0f;
        return;
    }
    const bool frozen =
        game->race.phase == RACE_PHASE_INTRO || game->race.phase == RACE_PHASE_COUNTDOWN;
    const bool open = rider->ctl_throttle || rider->ctl_turbo;
    float frequency;
    if (rider->stall_timer > 0.0f)
    {
        frequency = 26.0f + 6.0f * sinf(rider->anim_time * 11.0f);
        voice->roughness = 0.9f;
        voice->target_volume = 0.35f * gain;
        voice->target_frequency = frequency;
        return;
    }
    if (frozen)
    {
        frequency = open ? 92.0f + 10.0f * sinf(rider->anim_time * 9.0f) : 38.0f;
    }
    else
    {
        const float speed = rider->speed;
        int gear = (int)(speed / GEAR_SPAN);
        gear = gear > 4 ? 4 : gear;
        const float within = (speed - (float)gear * GEAR_SPAN) / GEAR_SPAN;
        frequency = 40.0f + fminf(within, 1.3f) * 52.0f + (float)gear * 7.0f;
        if (open)
        {
            frequency += 8.0f;
        }
        if (rider->ctl_turbo && rider->on_ground)
        {
            frequency += 14.0f;
        }
        if (!rider->on_ground && open)
        {
            frequency += 26.0f; /* free revving in the air */
        }
    }
    voice->target_frequency = frequency;
    voice->target_volume = (open ? 0.55f : 0.32f) * gain;
    voice->roughness = rider->bobble_timer > 0.0f ? 0.5f : 0.05f;
}

static void update_engine_targets(game_t *const game)
{
    audio_state_t *const audio = &game->audio;
    const bool racing = (game->screen == GAME_SCREEN_RACING && !game->paused) ||
                        game->screen == GAME_SCREEN_RESULTS;
    const float master_target = racing ? 1.0f : 0.0f;
    audio->engine_master += (master_target - audio->engine_master) * 0.15f;

    const entity_t *const player = racing ? race_player_const(game) : NULL;
    engine_target(game, player, 1.0f, &audio->engines[0]);

    /* The two nearest rivals, quieter with distance. */
    const entity_t *nearest[2] =
    {
        NULL, NULL
    }
    ;
    float distances[2] =
    {
        1.0e9f, 1.0e9f
    }
    ;
    if (player != NULL)
    {
        for (int slot = 0; slot < game->race.rider_count; ++slot)
        {
            const entity_t *const rider = race_rider_const(game, slot);
            if (rider == NULL || rider == player)
            {
                continue;
            }
            const float distance = fabsf(rider->x - player->x);
            if (distance < distances[0])
            {
                distances[1] = distances[0];
                nearest[1] = nearest[0];
                distances[0] = distance;
                nearest[0] = rider;
            }
            else if (distance < distances[1])
            {
                distances[1] = distance;
                nearest[1] = rider;
            }
        }
    }
    for (int index = 0; index < 2; ++index)
    {
        const float gain = nearest[index] != NULL
                               ? fmaxf(0.0f, 1.0f - distances[index] / ENGINE_HEARING) * 0.45f
                               : 0.0f;
        engine_target(game, nearest[index], gain, &audio->engines[1 + index]);
    }
}

static void fill_engine_buffer(audio_state_t *const audio, short *const out, const int frames)
{
    for (int frame = 0; frame < frames; ++frame)
    {
        float mix = 0.0f;
        for (int index = 0; index < AUDIO_ENGINE_VOICES; ++index)
        {
            engine_voice_t *const voice = &audio->engines[index];
            voice->frequency += (voice->target_frequency - voice->frequency) * 0.0016f;
            voice->volume += (voice->target_volume - voice->volume) * 0.0012f;
            if (voice->volume < 0.0005f)
            {
                continue;
            }
            const float pitch = voice->frequency * (1.0f + 0.03f * (float)index);
            voice->phase += pitch / (float)SAMPLE_RATE;
            voice->phase -= floorf(voice->phase);
            voice->sub_phase += pitch * 0.5f / (float)SAMPLE_RATE;
            voice->sub_phase -= floorf(voice->sub_phase);
            const float saw = 2.0f * voice->phase - 1.0f;
            const float pulse = voice->phase < 0.2f ? 1.0f : -0.25f;
            const float sub = sinf(voice->sub_phase * TWO_PI);
            const float raw = 0.42f * saw + 0.36f * pulse + 0.3f * sub +
                              voice->roughness * pl_synth_noise_sample() * 0.45f;
            const float brightness = 0.16f + voice->volume * 0.35f;
            voice->filter += brightness * (raw - voice->filter);
            mix += voice->filter * voice->volume;
        }
        mix *= 0.55f * audio->engine_master * audio->sfx_volume;
        out[frame] = (short)(tanhf(mix) * 30000.0f);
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
    audio->music_volume = MUSIC_VOLUME_MENU;
    audio->sfx_volume = 0.8f;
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

    SetAudioStreamBufferSizeDefault(ENGINE_BUFFER_FRAMES);
    audio->engine_stream = LoadAudioStream(SAMPLE_RATE, 16, 1);
    audio->engine_ready = IsAudioStreamValid(audio->engine_stream);
    for (int index = 0; index < AUDIO_ENGINE_VOICES; ++index)
    {
        audio->engines[index].frequency = 40.0f;
        audio->engines[index].target_frequency = 40.0f;
    }
    if (audio->engine_ready)
    {
        static short silence[ENGINE_BUFFER_FRAMES];
        UpdateAudioStream(audio->engine_stream, silence, ENGINE_BUFFER_FRAMES);
        PlayAudioStream(audio->engine_stream);
    }
}

void audio_shutdown(game_t *const game)
{
    audio_state_t *const audio = &game->audio;
    if (!audio->ready)
    {
        return;
    }
    if (audio->engine_ready)
    {
        StopAudioStream(audio->engine_stream);
        UnloadAudioStream(audio->engine_stream);
        audio->engine_ready = false;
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

    /* Music: quieter under the engines while racing. */
    const bool racing = game->screen == GAME_SCREEN_RACING || game->screen == GAME_SCREEN_RESULTS;
    audio->music_volume = racing ? MUSIC_VOLUME_RACE : MUSIC_VOLUME_MENU;
    if (audio->current_music != MUSIC_NONE)
    {
        const Sound track = audio->music[audio->current_music];
        SetSoundVolume(track, audio->music_volume);
        if (!IsSoundPlaying(track))
        {
            PlaySound(track);
        }
    }

    /* Heat warning for the player, once per climb past the line. */
    static bool was_hot = false;
    const entity_t *const player = racing ? race_player_const(game) : NULL;
    const bool hot = player != NULL && player->heat > HEAT_WARNING && player->stall_timer <= 0.0f;
    if (hot && !was_hot)
    {
        audio_play_volume(game, SFX_HEAT_WARNING, 0.0f, 0.8f);
    }
    was_hot = hot;

    if (audio->engine_ready)
    {
        update_engine_targets(game);
        static short buffer[ENGINE_BUFFER_FRAMES];
        while (IsAudioStreamProcessed(audio->engine_stream))
        {
            fill_engine_buffer(audio, buffer, ENGINE_BUFFER_FRAMES);
            UpdateAudioStream(audio->engine_stream, buffer, ENGINE_BUFFER_FRAMES);
        }
    }
}

void audio_play_pitched(game_t *const game, const sfx_id_t sfx, const float pitch,
                        const float volume)
{
    audio_state_t *const audio = &game->audio;
    if (!audio->ready || sfx < 0 || sfx >= SFX_COUNT)
    {
        return;
    }
    const int voice = audio->next_voice[sfx];
    audio->next_voice[sfx] = (voice + 1) % AUDIO_VOICES_PER_SOUND;
    const Sound sound = audio->voices[sfx][voice];
    SetSoundPitch(sound, pitch);
    SetSoundVolume(sound, audio->sfx_volume * volume);
    PlaySound(sound);
}

void audio_play_volume(game_t *const game, const sfx_id_t sfx, const float pitch_variation,
                       const float volume)
{
    if (!game->audio.ready)
    {
        return;
    }
    const float pitch = 1.0f + pl_random_float_range(-pitch_variation, pitch_variation);
    audio_play_pitched(game, sfx, pitch, volume);
}

void audio_play(game_t *const game, const sfx_id_t sfx, const float pitch_variation)
{
    audio_play_volume(game, sfx, pitch_variation, 1.0f);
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

music_id_t audio_music_for_venue(const int venue)
{
    switch (venue)
    {
    case 1:
        return MUSIC_PINES;
    case 2:
        return MUSIC_SALT;
    case 0:
    default:
        return MUSIC_MESA;
    }
}
