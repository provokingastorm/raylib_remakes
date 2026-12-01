# Back Alley Brawl

An original four player, belt scrolling beat 'em up in C99 on raylib.
Four street fighters take on the Grime Gang across three stages: Harbor
Docks, Night Market and Skyline Rooftops. Each stage ends with a boss.

Nothing is loaded from disk. The characters are procedural skeletons, the
stages are hashed parallax layers, and the sound effects and music are
synthesized at startup.

## Build and run

```powershell
cmake -S . -B build
cmake --build build --config Debug
.\build\Debug\sidescroller.exe
```

raylib 5.5 is found with `find_package` (for example through vcpkg) or
fetched automatically. To reuse a raylib checkout another game already
downloaded, add `-DFETCHCONTENT_SOURCE_DIR_RAYLIB=<path>` to the configure
command.

## Controls

| Action  | Keys A       | Keys B (2P)        | Gamepad   |
|---------|--------------|--------------------|-----------|
| Move    | WASD         | Arrows             | Stick / D-pad |
| Attack  | J or Z       | Numpad 1 or `,`    | X         |
| Jump    | K or Space   | Numpad 2 or `.`    | A         |
| Special | L or C       | Numpad 3 or `/`    | Y         |
| Dodge   | Left Shift / V | Numpad 0 / Right Shift | B / RB |
| Start   | Enter        | Numpad Enter       | Start     |

- Double tap left or right to run. Attacking while running does a dash attack.
- Pressing attack repeatedly runs a four hit string: jab, cross, kick, launcher.
- In the air, attack does a jump kick. Hold down and attack for a dive kick.
- A special costs one meter bar, or a little health when the meter is empty.
  Landing a hit lets you cancel straight into your special.
- Any device can join on the select screen. Pressing Start mid-stage drops
  a new player in, or continues a player who is out of lives.
- F11 toggles borderless fullscreen and F1 shows the debug overlay
  (hitboxes and AI behaviors). Esc pauses.
- If the title screen sits idle, an attract demo starts in which bots play.

## Architecture

### The fat entity

Every object in the world is one `entity_t` (`src/entity.h`): players,
enemies, bottles, shockwaves, pickups, crates and particles alike. Each
entity carries every field any kind of object could need. The `kind` and
`flags` fields say which of those fields matter, and systems loop over the
single fixed array `game->entities[MAX_ENTITIES]`.

- Turning a behavior on is a matter of setting a flag. For example,
  `ENTITY_FLAG_GRAVITY` makes debris, pickups and fighters fall through
  the same physics code.
- References across frames use `entity_handle_t` (index plus generation), so
  a stale reference to a reused slot resolves to `NULL`.
- The one exception is the ~5 KB behavior tree actor. Enemies borrow one
  from `game->brains` and store its index in `brain_index`.

### Intent

Players and enemies share the fighter state machine in `fighter.c`. That
state machine only reads the `intent_*` fields. `player.c` writes them from
input and `ai.c` writes them from behavior trees, so both sides move,
attack, take hitstun and get knocked down through exactly the same code.

### Systems (one file each)

| File | System |
|------|--------|
| `main.c` | Window, audio device, main loop |
| `game.c` | `game_t`, screen flow, fixed 60 Hz step, system order |
| `entity.c` | Fat entity pool and handles |
| `input.c` | Keyboard and gamepads to virtual pads (press latching for the fixed step) |
| `player.c` | Pads to intent, lives, score, extra lives, demo bots |
| `ai.c` | petelib Halo 2 style behavior tree, per enemy styles, attack tokens |
| `fighter.c` | Shared state machine: walk, run, jump, attack, hurt, knockdown, getup, dodge |
| `combat.c` | Attack frame data table, hitboxes and hurtboxes, damage, hitstop, juggles, armor |
| `physics.c` | 2.5D integration (x stage, y depth, z height), floor, walls, crowd spacing |
| `projectile.c` | Aimed bottle lobs and boss shockwaves |
| `items.c` | Pickups and breakable props |
| `particles.c` | Sparks, rings, dust, debris, glass, floating text |
| `level.c` | Stage data and the wave director (camera locks, timelines, co-op scaling) |
| `camera.c` | Forward-only scrolling, lock limits, screen shake |
| `roster.c` | Fighter and enemy data |
| `rig.c` | Procedural skeleton characters with 2-bone IK and outlined drawing |
| `background.c` | Procedural parallax backdrops per stage |
| `render.c` | Depth sorted world drawing and integer scaled presentation |
| `hud.c` | Health, meter, combo, boss bar, banners |
| `screens.c` | Title, select, pause, stage clear, continue, victory |
| `audio.c` | Oscillator and noise synth for sound effects and looping music |
| `devtools.c` | `--capture` screenshot script |

Order of one simulation step: player, ai, fighter, physics, combat,
projectile, items, particles, level, camera, then flush destroyed entities.

### Enemy AI

There is one shared tree (see `ai.h`), with these behaviors in priority order:
incapacitated, enter_screen, summon, slam, charge, throw, melee, approach,
keep_distance, surround, idle.

Each enemy type gets a style generated from its roster row. The style
switches off any branch the type has no move for, so a punk never charges
and a tosser keeps its distance. Attack tokens limit how many enemies close
in on the players at once (2, plus 1 per extra player); the rest circle and
wait. Bosses ignore tokens.

## Capture tool

```powershell
.\build\Debug\sidescroller.exe --capture <folder>
```

This runs a deterministic scripted session: the title, the select screen,
bots fighting through all three stages and two bosses, the debug overlay and
the victory screen. It saves PNGs of the canvas into `<folder>` and prints
a one-line state summary per shot.
