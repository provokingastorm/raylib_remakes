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
 *     '0'..'9', 'a'..'e'   scale degree (5 per octave), so '5' is the root
 *                          an octave up
 *     '.'                  rest
 *     '-'                  hold the previous flute note
 *   Percussion lines use 'T' big taiko, 't' small taiko, 'k' wood block,
 *   's' shaker.  Notes ring past the end of the buffer wrap to its start so
 *   the loop is seamless.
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
#define MAX_ARP_STEPS 5
#define MUSIC_STEPS 64 /* eight bars of eighth notes            */
#define STEPS_PER_BAR 8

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
    [SFX_JUMP] =
    {
        1,
                   {
                       TONE(OSC_SQUARE, 280.0f, 560.0f, 0.09f, 0.004f, 0.13f, 0.45f),
                   }
                   }
                   ,
    [SFX_WALL_JUMP] =
    {
        2,
                        {
                            TONE(OSC_SQUARE, 330.0f, 700.0f, 0.08f, 0.004f, 0.12f, 0.45f),
                            TONE(OSC_NOISE, 0.0f, 0.0f, 0.05f, 0.002f, 0.18f, 0.35f),
                        }
                        }
                        ,
    [SFX_LAND] =
    {
        2,
                   {
                       TONE(OSC_NOISE, 0.0f, 0.0f, 0.06f, 0.002f, 0.40f, 0.15f),
                       TONE(OSC_SINE, 110.0f, 50.0f, 0.07f, 0.002f, 0.40f, 1.0f),
                   }
                   }
                   ,
    [SFX_HOOK] =
    {
        3,
                   {
                       TONE(OSC_SINE, 1800.0f, 1500.0f, 0.14f, 0.001f, 0.16f, 1.0f),
                       TONE(OSC_SQUARE, 900.0f, 0.0f, 0.05f, 0.001f, 0.06f, 0.5f),
                       TONE(OSC_NOISE, 0.0f, 0.0f, 0.04f, 0.001f, 0.20f, 0.7f),
                   }
                   }
                   ,
    [SFX_RELEASE] =
    {
        1,
                      {
                          TONE(OSC_NOISE, 0.0f, 0.0f, 0.07f, 0.01f, 0.16f, 0.5f),
                      }
                      }
                      ,
    [SFX_WHIFF] =
    {
        1,
                    {
                        TONE(OSC_NOISE, 0.0f, 0.0f, 0.13f, 0.03f, 0.24f, 0.3f),
                    }
                    }
                    ,
    [SFX_DRUM] =
    {
        3,
                   {
                       TONE(OSC_SINE, 150.0f, 58.0f, 0.32f, 0.002f, 0.85f, 1.0f),
                       TONE(OSC_NOISE, 0.0f, 0.0f, 0.10f, 0.002f, 0.35f, 0.18f),
                       TONE(OSC_SINE, 300.0f, 640.0f, 0.15f, 0.002f, 0.10f, 1.0f),
                   }
                   }
                   ,
    [SFX_LANTERN] =
    {
        3,
                      {
                          {
                              OSC_SINE,
                            880.0f,
                            0.0f,
                            0.7f,
                            0.002f,
                            0.24f,
                            1.0f,
                            0.0f,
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
                          {
                              OSC_SINE,
                            1320.0f,
                            0.0f,
                            0.5f,
                            0.002f,
                            0.11f,
                            1.0f,
                            0.0f,
                            0.0f,
                            0,
                            {
                                0
                            }
                            ,
                            ENVELOPE_DECAY,
                            3.0f,
                            0.0f,
                            0.0f
                            }
                            ,
                          {
                              OSC_TRIANGLE,
                            1760.0f,
                            0.0f,
                            0.3f,
                            0.002f,
                            0.06f,
                            0.8f,
                            0.0f,
                            0.0f,
                            0,
                            {
                                0
                            }
                            ,
                            ENVELOPE_DECAY,
                            3.0f,
                            0.0f,
                            0.0f
                            }
                            ,
                      }
                      }
                      ,
    [SFX_GATE_OPEN] =
    {
        2,
                        {
                            {
                                OSC_TRIANGLE,
                              523.0f,
                              0.0f,
                              0.75f,
                              0.003f,
                              0.26f,
                              0.8f,
                              0.0f,
                              0.09f,
                              5,
                              {
                                  1.0f, 1.122f, 1.335f, 1.498f, 2.0f
                              }
                              ,
                              ENVELOPE_DECAY,
                              1.5f,
                              0.0f,
                              0.0f
                              }
                              ,
                            TONE(OSC_NOISE, 0.0f, 0.0f, 0.6f, 0.2f, 0.05f, 0.9f),
                        }
                        }
                        ,
    [SFX_EXIT] =
    {
        2,
                   {
                       TONE(OSC_SINE, 660.0f, 1320.0f, 0.35f, 0.01f, 0.2f, 1.0f),
                       {
                           OSC_TRIANGLE,
                         990.0f,
                         0.0f,
                         0.3f,
                         0.01f,
                         0.12f,
                         1.0f,
                         0.1f,
                         0.0f,
                         0,
                         {
                             0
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
    [SFX_CHARM] =
    {
        1,
                    {
                        {
                            OSC_SQUARE,
                          1320.0f,
                          0.0f,
                          0.18f,
                          0.002f,
                          0.11f,
                          0.6f,
                          0.0f,
                          0.05f,
                          2,
                          {
                              1.0f, 1.5f, 0.0f, 0.0f, 0.0f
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
    [SFX_DEATH] =
    {
        3,
                    {
                        TONE(OSC_NOISE, 0.0f, 0.0f, 0.35f, 0.002f, 0.50f, 0.3f),
                        TONE(OSC_SQUARE, 400.0f, 90.0f, 0.30f, 0.002f, 0.18f, 0.4f),
                        TONE(OSC_SINE, 200.0f, 60.0f, 0.25f, 0.002f, 0.40f, 1.0f),
                    }
                    }
                    ,
    [SFX_CREAK] =
    {
        1,
                    {
                        TONE(OSC_SAW, 140.0f, 118.0f, 0.25f, 0.05f, 0.20f, 0.15f),
                    }
                    }
                    ,
    [SFX_CRUMBLE] =
    {
        2,
                      {
                          TONE(OSC_NOISE, 0.0f, 0.0f, 0.35f, 0.002f, 0.50f, 0.25f),
                          TONE(OSC_SINE, 90.0f, 40.0f, 0.20f, 0.002f, 0.30f, 1.0f),
                      }
                      }
                      ,
    [SFX_ARROW] =
    {
        2,
                    {
                        TONE(OSC_NOISE, 0.0f, 0.0f, 0.12f, 0.01f, 0.25f, 0.7f),
                        TONE(OSC_SINE, 1200.0f, 800.0f, 0.08f, 0.002f, 0.05f, 1.0f),
                    }
                    }
                    ,
    [SFX_THUNK] =
    {
        2,
                    {
                        TONE(OSC_SINE, 300.0f, 120.0f, 0.06f, 0.001f, 0.30f, 1.0f),
                        TONE(OSC_NOISE, 0.0f, 0.0f, 0.03f, 0.001f, 0.20f, 0.4f),
                    }
                    }
                    ,
    [SFX_THROW] =
    {
        2,
                    {
                        TONE(OSC_NOISE, 0.0f, 0.0f, 0.10f, 0.01f, 0.20f, 0.6f),
                        TONE(OSC_SINE, 900.0f, 1400.0f, 0.08f, 0.002f, 0.05f, 1.0f),
                    }
                    }
                    ,
    [SFX_STOMP] =
    {
        3,
                    {
                        TONE(OSC_SINE, 260.0f, 90.0f, 0.15f, 0.002f, 0.50f, 1.0f),
                        TONE(OSC_SQUARE, 520.0f, 260.0f, 0.08f, 0.002f, 0.10f, 0.5f),
                        TONE(OSC_NOISE, 0.0f, 0.0f, 0.05f, 0.002f, 0.25f, 0.4f),
                    }
                    }
                    ,
    [SFX_ALERT] =
    {
        1,
                    {
                        {
                            OSC_SQUARE,
                          880.0f,
                          0.0f,
                          0.2f,
                          0.002f,
                          0.14f,
                          0.6f,
                          0.0f,
                          0.07f,
                          2,
                          {
                              1.0f, 1.26f, 0.0f, 0.0f, 0.0f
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
                                   OSC_TRIANGLE,
                                 660.0f,
                                 0.0f,
                                 0.16f,
                                 0.002f,
                                 0.22f,
                                 0.8f,
                                 0.0f,
                                 0.05f,
                                 2,
                                 {
                                     1.0f, 1.5f, 0.0f, 0.0f, 0.0f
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
    [SFX_CLEAR] =
    {
        2,
                    {
                        {
                            OSC_TRIANGLE,
                          587.0f,
                          0.0f,
                          0.9f,
                          0.002f,
                          0.25f,
                          0.7f,
                          0.0f,
                          0.1f,
                          5,
                          {
                              1.0f, 1.122f, 1.335f, 1.498f, 2.0f
                          }
                          ,
                          ENVELOPE_DECAY,
                          1.6f,
                          0.0f,
                          0.0f
                          }
                          ,
                        {
                            OSC_SINE,
                          293.5f,
                          0.0f,
                          0.9f,
                          0.05f,
                          0.12f,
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
    float root_hz;      /* drone root; melodies an octave up */
    int scale[5];       /* semitones of the five degrees     */
    int drone_roots[8]; /* semitones from root, per bar      */
    const char *koto;   /* 64 characters each                */
    const char *flute;
    const char *drums;
}
music_recipe_t;

static const music_recipe_t music_recipes[MUSIC_COUNT] =
{
    [MUSIC_TITLE] =
    {
        84.0f, 146.83f,
        {
            0, 2, 5, 7, 9
        }
        ,
        {
            0, 0, 0, 5, 0, 5, 7, 0
        }
        ,
        "0.2.4.2.5.4.23230.2.4.7.6.5.4...2.4.5.7.9.7.5.6.4.2.3.4.0.......",
        "................................7---9---a-------9---7---5-------",
        "T.......t.......T.......t.......T.......t.......T.......t.......",
    }
    ,
    [MUSIC_OUTER_WALL] =
    {
        108.0f, 110.0f,
        {
            0, 2, 5, 7, 9
        }
        ,
        {
            0, 0, 2, 0, 5, 5, 7, 0
        }
        ,
        "0.240.240.240.421.351.530.240.2.5.795.794.684.863.573.752.420...",
        "................7---6---5-------9---a---9---7---8---7-5-7-------",
        "T..t..k.T..t..k.T..t..k.T..t..k.T..t..k.T..t..k.T..t..k.T.tt.k.k",
    }
    ,
    [MUSIC_FESTIVAL] =
    {
        124.0f, 164.81f,
        {
            0, 2, 3, 7, 8
        }
        ,
        {
            0, 0, 0, 3, 8, 7, 3, 0
        }
        ,
        "0.3.4.3.2.3.0...0.3.4.5.7.5.4.3.5.7.8.7.5.4.3.2.3.4.5.4.3.2.0...",
        "................................a---8---7---5---8---7---5-------",
        "T.s.T.sks.T.s.skT.s.T.sks.T.s.skT.s.T.sks.T.s.skT.s.T.sks.T.ttkk",
    }
    ,
    [MUSIC_KEEP] =
    {
        92.0f, 146.83f,
        {
            0, 1, 5, 7, 8
        }
        ,
        {
            0, 0, 0, 1, 0, 8, 7, 0
        }
        ,
        "0...1...0...5...0...1...3.2.1...5...6...5...8...7.6.5.3.1...0...",
        "................5-------6---5-------....a---8---7-------6---5---",
        "T.....t.T.......T.....t.T..k....T.....t.T.......T.....t.T..k.k..",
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
    return recipe->scale[degree % 5] + 12 * (degree / 5);
}

static void render_percussion(float *const buffer, const int sample_count, const int start,
                              const char glyph)
{
    switch (glyph)
    {
    case 'T':
    {
        const synth_voice_t body = TONE(OSC_SINE, 120.0f, 48.0f, 0.42f, 0.002f, 0.55f, 1.0f);
        const synth_voice_t skin = TONE(OSC_NOISE, 0.0f, 0.0f, 0.12f, 0.002f, 0.22f, 0.12f);
        pl_synth_render_voice(buffer, sample_count, start, &body, SAMPLE_RATE, true);
        pl_synth_render_voice(buffer, sample_count, start, &skin, SAMPLE_RATE, true);
        break;
    }
    case 't':
    {
        const synth_voice_t body = TONE(OSC_SINE, 170.0f, 80.0f, 0.22f, 0.002f, 0.30f, 1.0f);
        pl_synth_render_voice(buffer, sample_count, start, &body, SAMPLE_RATE, true);
        break;
    }
    case 'k':
    {
        const synth_voice_t click = TONE(OSC_SINE, 1150.0f, 900.0f, 0.05f, 0.001f, 0.12f, 1.0f);
        const synth_voice_t tap = TONE(OSC_NOISE, 0.0f, 0.0f, 0.02f, 0.001f, 0.08f, 0.6f);
        pl_synth_render_voice(buffer, sample_count, start, &click, SAMPLE_RATE, true);
        pl_synth_render_voice(buffer, sample_count, start, &tap, SAMPLE_RATE, true);
        break;
    }
    case 's':
    {
        const synth_voice_t shaker = TONE(OSC_NOISE, 0.0f, 0.0f, 0.05f, 0.01f, 0.05f, 0.95f);
        pl_synth_render_voice(buffer, sample_count, start, &shaker, SAMPLE_RATE, true);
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
    const float melody_root = recipe->root_hz * 2.0f;

    /* Drone: root and fifth under every bar. */
    for (int bar = 0; bar < MUSIC_STEPS / STEPS_PER_BAR; ++bar)
    {
        const int start = (int)((float)(bar * STEPS_PER_BAR) * step_seconds * (float)SAMPLE_RATE);
        const float root = semitones(recipe->root_hz, recipe->drone_roots[bar]);
        synth_voice_t drone =
        {
            OSC_SINE, root,  0.0f,  step_seconds * (float)STEPS_PER_BAR,
                                0.4f,     0.07f, 1.0f,  0.0f,
                                0.0f,     0,
                                {
                                    0
                                }
                                , ENVELOPE_HOLD,
                                0.0f,     0.0f,  0.0f
                                }
                                ;
        pl_synth_render_voice(buffer, sample_count, start, &drone, SAMPLE_RATE, true);
        drone.frequency_start = semitones(root, 7);
        drone.volume = 0.04f;
        pl_synth_render_voice(buffer, sample_count, start, &drone, SAMPLE_RATE, true);
    }

    for (int step = 0; step < MUSIC_STEPS; ++step)
    {
        const int start = (int)((float)step * step_seconds * (float)SAMPLE_RATE);

        const int koto_degree = degree_of(recipe->koto[step]);
        if (koto_degree >= 0)
        {
            const float frequency = semitones(melody_root, degree_semitones(recipe, koto_degree));
            const synth_voice_t pluck =
            {
                OSC_TRIANGLE, frequency,      0.0f, 1.1f, 0.002f,
                                          0.17f,        0.55f,          0.0f, 0.0f, 0,
                                          {
                                              0
                                          }
                                          ,        ENVELOPE_DECAY, 3.5f, 0.0f, 0.0f
                                          }
                                          ;
            const synth_voice_t bite =
            {
                OSC_SQUARE, frequency,      0.0f, 0.12f, 0.001f,
                                         0.04f,      0.3f,           0.0f, 0.0f,  0,
                                         {
                                             0
                                         }
                                         ,      ENVELOPE_DECAY, 3.0f, 0.0f,  0.0f
                                         }
                                         ;
            pl_synth_render_voice(buffer, sample_count, start, &pluck, SAMPLE_RATE, true);
            pl_synth_render_voice(buffer, sample_count, start, &bite, SAMPLE_RATE, true);
        }

        const int flute_degree = degree_of(recipe->flute[step]);
        if (flute_degree >= 0)
        {
            int length = 1;
            while (step + length < MUSIC_STEPS && recipe->flute[step + length] == '-')
            {
                ++length;
            }
            const float frequency = semitones(melody_root, degree_semitones(recipe, flute_degree));
            const float duration = step_seconds * (float)length;
            const synth_voice_t tone =
            {
                OSC_SINE, frequency,     0.0f, duration, 0.09f,
                                         0.10f,    1.0f,          0.0f, 0.0f,     0,
                                         {
                                             0
                                         }
                                         ,    ENVELOPE_HOLD, 0.0f, 5.0f,     0.008f
                                         }
                                         ;
            const synth_voice_t breath =
            {
                OSC_NOISE, 0.0f,          0.0f, duration, 0.05f,
                                           0.018f,    0.25f,         0.0f, 0.0f,     0,
                                           {
                                               0
                                           }
                                           ,     ENVELOPE_HOLD, 0.0f, 0.0f,     0.0f
                                           }
                                           ;
            pl_synth_render_voice(buffer, sample_count, start, &tone, SAMPLE_RATE, true);
            pl_synth_render_voice(buffer, sample_count, start, &breath, SAMPLE_RATE, true);
        }

        render_percussion(buffer, sample_count, start, recipe->drums[step]);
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
    audio->music_volume = 0.5f;
    audio->sfx_volume = 0.8f;
    audio->ready = !game->headless && IsAudioDeviceReady();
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

music_id_t audio_music_for_district(const int district)
{
    switch (district)
    {
    case 1:
        return MUSIC_FESTIVAL;
    case 2:
        return MUSIC_KEEP;
    case 0:
    default:
        return MUSIC_OUTER_WALL;
    }
}
