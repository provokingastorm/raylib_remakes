# Moonstep

An original single screen precision platformer in C99 on raylib.

A night courier runs, wall jumps and swings across twelve castle courtyards.
In each one you light every paper lantern, which opens the round moon gate,
then slip out through it, preferably before the clock passes par. Dying
restarts the courtyard instantly.

Everything is procedural: there are no image or sound files. The art is
drawn from primitives, the sound effects and the pentatonic music are
synthesized at startup, and the levels are text in `src/stages.c`.

## Playing

| Action                     | Keyboard               | Gamepad          |
|----------------------------|------------------------|------------------|
| Move                       | Arrows / WASD          | Stick / d-pad    |
| Jump (hold for height)     | Space, Z, K            | A                |
| Rope (hold near a ring)    | X, J, Left Shift       | X, RB, RT        |
| Climb the rope             | Up / Down while hooked |                  |
| Let go with a kick         | Jump while hooked      |                  |
| Drop through a beam        | Down + Jump            |                  |
| Restart the courtyard      | R                      | Y / Back         |
| Pause                      | Esc, P                 | Start            |
| Fullscreen / debug overlay | F11 / F1               |                  |

On the stage select, F2 unlocks every courtyard.

### Things in a courtyard

- **Paper lanterns.** Touch every one to open the gate.
- **Jade charms.** Optional. Your best count per stage is saved.
- **Moon seal.** Earned by finishing under par.
- **Wooden beams.** Jump up through them; Down + Jump drops through.
- **Spikes.** Fatal on their pointed side.
- **Crumbling roof tiles.** Fall 0.45 s after you stand on them and return
  a few seconds later.
- **Taiko drums.** Bounce you about seven tiles high.
- **Rope rings.** The ring you would grab glows. Hold the rope button to
  swing, and let go at the right moment to fly.
- **Arrow traps.** Glow red just before they fire, on a fixed rhythm.
- **Blades.** Slide along straight tracks between walls.
- **Night watchmen.** Patrol with a lantern pole whose light is a sight
  cone that walls block. Stand in the light and they throw shuriken. Land
  on a hat to knock one out for the rest of the attempt.

## Building

Same setup as the other games in this repo (CMake, raylib 5.5, `petelib`):

```powershell
cmake -S . -B build -DFETCHCONTENT_SOURCE_DIR_RAYLIB=../dustbowl_outlaw/build/_deps/raylib-src
cmake --build build --config Release
.\build\Release\moonstep.exe
```

Leave out `FETCHCONTENT_SOURCE_DIR_RAYLIB` to download raylib instead.
Progress is saved to `moonstep_save.txt` in the working directory.

## Developer tools

```powershell
.\build\Release\moonstep.exe --verify            # every stage
.\build\Release\moonstep.exe --verify-stage 7    # one stage
.\build\Release\moonstep.exe --capture shots     # scripted screenshots
```

`--verify` runs headless, with no window or audio. For each stage the
solver (`src/solver.c`) searches for controller input that lights every
lantern and reaches the gate. It is a weighted A* over short held input
"macros" that drives the exact `movement_step` the player uses. It then
replays that route in the full simulation and reports whether a watchman,
arrow or blade got in the way. That is expected, because the search ignores
moving hazards. A second search proves every jade charm is reachable. The
exit code is nonzero if any stage or charm cannot be reached.

`--capture` plays a scripted session with the solver's routes driving an
invincible courier, and saves PNGs of the title, select, stages, pause,
clear card and ending.

## Source map

One file per system; `src/main.c` has the full map.

| File            | System                                                    |
|-----------------|-----------------------------------------------------------|
| `config.h`      | Every tunable (movement, hazards, guards)                 |
| `entity.h/.c`   | The fat `entity_t`, fixed pool, generation handles        |
| `movement.c`    | Courier physics: pure, shared by the player and solver    |
| `level.c`       | Stage loading, tile queries, lanterns, charms, gate       |
| `stages.c`      | The twelve courtyards as text                             |
| `player.c`      | Input to movement, reactions, death, verlet scarf         |
| `guard.c`       | Watchmen on petelib behavior trees                        |
| `hazards.c`     | Blades, arrow traps, projectiles                          |
| `render.c`      | Tiles, objects, the courier figure, glow, scaling         |
| `background.c`  | Procedural skies, one palette per district                |
| `audio.c`       | Synthesized effects and music                             |
| `solver.c`      | Route finder and input bot                                |

Adding a stage means editing the rows in `stages.c` (the legend is in
`stages.h`) and running `--verify`.
