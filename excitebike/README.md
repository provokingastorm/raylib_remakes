# Roostertail

An original side-view motocross racer in C99 on raylib.

Six riders, three lanes, three venues. Hit each ramp at the right speed,
match your wheels to the slope you land on, keep the engine out of the red,
and beat five rivals for the championship.

Everything is procedural: there are no image or sound files. The art is
drawn from primitives, the sound effects, engine noise and music are
synthesized at runtime, and the tracks are text in `src/tracks.c`.

## Playing

| Action               | Keyboard              | Gamepad                    |
|----------------------|-----------------------|----------------------------|
| Throttle             | Z, J, Space           | A, right trigger           |
| Turbo                | X, K, Left Shift      | X, right bumper            |
| Lean back / forward  | Left / Right, A / D   | Stick / d-pad              |
| Change lane          | Up / Down, W / S      | Stick / d-pad              |
| Pause                | Esc, P                | Start                      |
| Fullscreen / debug   | F11 / F1              |                            |

F2 on the championship or time trial menus unlocks every venue.

### How a race works

- **Turbo** is faster, but it heats the engine. If the heat gauge reaches
  the top, the engine cuts out for a few seconds. Air time, perfect
  landings and water all cool it.
- **Jumps.** The bike leaves the ground wherever the track falls away
  faster than it can follow. In the air, lean to match the slope you will
  land on. A **perfect** landing gives a burst of speed and cools the engine.
  A **rough** landing costs a lot of speed. A hopeless angle, or coming down
  on the steep face of a ramp ("cased it"), throws you off.
- **Doubles** have a landing ramp whose face is too steep to land on. Clear
  the gap at the right speed. Some need turbo, and some need you to ease off.
- **Wheelies.** Hold lean-back on the ground. The front wheel skims over
  ruts and rocks, but hold it too long and the bike loops out.
- **Lanes.** Mud caps your speed hard. Water slows you a little and cools
  the engine fast. Hay bales stop you dead. Swerving into a lane where
  another bike sits alongside is refused, and riding into the back of
  another bike puts you on the ground, not them.
- **Crashes** cost a couple of seconds. You remount nearby and blink for a
  moment, and nothing can hit you while you blink.

### Modes

- **Championship.** Three races at one venue against the five rivals.
  Points go 10, 7, 5, 3, 2, 1. Later races start in reverse championship
  order. A podium finish opens the next venue.
- **Time trial.** Three laps alone. Your best lap and best total are saved.

### The rivals

Each rival runs on a petelib behavior tree with its own style. Juno
Castellan (#8) is smooth and precise. Rocco Tran (#14) uses turbo first and
never backs off. Ida Mbeki (#3) manages her heat and goes looking for
puddles. Wes Calloway (#22) moves across to block whoever is behind him.
Pia Lindqvist (#51) is a careful rookie who is sloppy in the air.

## Building

Same setup as the other games in this repo (CMake, raylib 5.5, `petelib`):

```powershell
cmake -S . -B build -DFETCHCONTENT_SOURCE_DIR_RAYLIB=../dustbowl_outlaw/build/_deps/raylib-src
cmake --build build --config Release
.\build\Release\roostertail.exe
```

Leave out `FETCHCONTENT_SOURCE_DIR_RAYLIB` to download raylib instead.
Progress is saved to `roostertail_save.txt` in the working directory.

## Developer tools

```powershell
.\build\Release\roostertail.exe --verify            # every track
.\build\Release\roostertail.exe --verify-track 5    # one track
.\build\Release\roostertail.exe --capture shots     # scripted screenshots
```

`--verify` runs headless, with no window or audio. For each track it:

1. Lints the text. It checks for uneven rows, unknown glyphs, a busy start
   straight, rising faces too steep to climb, bales on slopes, and bales
   that block every lane.
2. Prints a **jump table**. It flies every lip at 300, 360, 430, 480 and
   540 px/s with perfect air control and shows how each landing rates and
   where it comes down. This is the quickest way to tune a gap.
3. Runs a **solo** time trial with the AI riding for the player. A crash or
   a failure to finish fails the track.
4. Runs a **full race** against the five rivals, and reports anyone left on
   the track.

The exit code is nonzero if any track fails.

`--capture` plays a scripted session at a fixed 1/60 s step with the
autopilot riding. It saves PNGs of the menus, races at all three venues,
the debug overlay, pause, results, standings, a crash and the trophy.

## Source map

One file per system; `src/main.c` has the full map.

| File            | System                                                     |
|-----------------|------------------------------------------------------------|
| `config.h`      | Every tunable: bike physics, heat, landings, AI, camera    |
| `entity.h/.c`   | The fat `entity_t`, fixed pool, generation handles         |
| `tracks.c`      | The nine tracks and three venue palettes, as text          |
| `track.c`       | Loading, lint, height / slope / surface queries, lips      |
| `bike.c`        | Bike physics: pure, shared by riders, AI look-ahead, verify |
| `rider.c`       | Controls, crashes and remounts, laps, bike-to-bike contact |
| `race.c`        | Grid, countdown, running order, finish, results            |
| `rival.c`       | Behavior tree AI, speed planning, lane steering            |
| `render.c`      | Oblique track in lane bands, bikes and riders, trackside   |
| `background.c`  | Mesas, pines and salt-flat night skies, weather            |
| `audio.c`       | Synthesized effects and music, streamed engine sound       |

To add a track, add its blocks to `tracks.c` (the format is described in
`tracks.h`) and run `--verify`.
