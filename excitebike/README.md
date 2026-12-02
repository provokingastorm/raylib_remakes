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
- **Track editor.** Build your own tracks in six save slots and ride them
  straight away (see below).

### The rivals

Each rival runs on a petelib behavior tree with its own style. Juno
Castellan (#8) is smooth and precise. Rocco Tran (#14) uses turbo first and
never backs off. Ida Mbeki (#3) manages her heat and goes looking for
puddles. Wes Calloway (#22) moves across to block whoever is behind him.
Pia Lindqvist (#51) is a careful rookie who is sloppy in the air.

## Track editor

Pick **TRACK EDITOR** on the title screen. Each of the six slots starts
blank or as a copy of a built-in track.

The screen is split in two. The top half is the real game renderer, showing
the track exactly as a race will load it. The bottom half is for editing:

- **Overview:** the whole lap. Click or drag to go anywhere.
- **Profile:** the ground, with one handle on each cell edge. Drag to draw
  the ground. Right-drag holds one height, for tabletops.
- **Lanes:** the far, middle and near lanes. Drag to paint with the brush.
  Right-drag clears back to dirt.
- **Toolbar:** brushes, ready-made pieces, the jump view and test rides.

The editor checks the track as you build:

- **Jump flights.** Every jump is flown at 300, 360, 430, 480 and 540 px/s
  with perfect air control, using the same code as the `--verify` jump
  table. Each flight is drawn in the preview: green lands perfect, blue
  clean, orange rough, red crashes. J switches between all five speeds,
  throttle only, turbo only and off.
- **Problems.** These are listed and marked on the track: walls too steep
  to climb, bales on slopes, bales across every lane, a busy start
  straight, and jumps that no speed lands cleanly. N goes to the next one.
- **Check lap (C).** The autopilot rides one lap in the background and
  marks where it crashed.

| Key                     | Action                                           |
|-------------------------|--------------------------------------------------|
| Left / Right, A / D     | Move the cursor (Ctrl: 8 cells, Shift: select)   |
| Up / Down, W / S        | Pick the lane                                    |
| R / F                   | Raise / lower the ground (cursor or selection)   |
| G                       | Level the cursor cell or the selection           |
| 1 - 5                   | Paint dirt, mud, ruts, water, bale (Shift: all lanes) |
| Q / E, P                | Choose a piece (kicker, table, double...), place it |
| I or Insert, Delete     | Add a flat cell, remove cells                    |
| Ctrl + C / X / V        | Copy, cut, paste cells                           |
| Ctrl + Z / Y            | Undo / redo                                      |
| V, L, F2                | Venue, laps, rename                              |
| F5                      | Ride from the cursor: already rolling, no countdown |
| F6 / F7 / F8            | Time trial, race the rivals, watch the autopilot |
| Ctrl + S, Ctrl + E      | Save, export as `tracks.c` code                  |
| H, Esc                  | All keys, back to the slots (saves)              |

After a test ride, the results and pause menus take you back to the editor.
A gamepad can move the cursor, raise and lower ground (A / X), paint (Y),
change brush (bumpers), ride (Start) and leave (B). Everything else needs
the keyboard and mouse.

Slots are saved as `roostertail_track_1.txt` to `roostertail_track_6.txt`
in the working directory. They use the same glyphs as `tracks.c`, so they
are easy to edit by hand. Ctrl+E writes `roostertail_track_N.export.c`, a
`track_block_t` array ready to paste into `tracks.c`.

## Building

Same setup as the other games in this repo (CMake, raylib 5.5, `petelib`):

```powershell
cmake -S . -B build -DFETCHCONTENT_SOURCE_DIR_RAYLIB=../dustbowl_outlaw/build/_deps/raylib-src
cmake --build build --config Release
.\build\bin\Release\roostertail.exe
```

Leave out `FETCHCONTENT_SOURCE_DIR_RAYLIB` to download raylib instead.
The default build hot reloads the game code (`ROOSTERTAIL_HOT_RELOAD`), so
the executable lands in `build\bin\Release`. Progress is saved to
`roostertail_save.txt` in the working directory.

## Developer tools

```powershell
.\build\bin\Release\roostertail.exe --verify            # every track
.\build\bin\Release\roostertail.exe --verify-track 5    # one track
.\build\bin\Release\roostertail.exe --verify-custom 1   # editor slot 1
.\build\bin\Release\roostertail.exe --capture shots     # scripted screenshots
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
the debug overlay, pause, results, standings, a crash and the trophy. It
then drives the track editor: jump flights, a problem, painting, a piece,
the check lap and a practice ride. Its slots stay in memory, so a capture
never writes track files.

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
| `custom.c`      | Custom tracks: model, text, slot files, export to C        |
| `editor.c`      | Track editor: commands, edits, undo, checks, input, slots  |
| `editor_view.c` | Track editor drawing                                       |

To add a track, build it in the editor and export it with Ctrl+E, or write
its blocks into `tracks.c` by hand (the format is described in `tracks.h`).
Then run `--verify`.
