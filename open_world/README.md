# Port Calder

An original open world third person shooter in C99 on raylib.

Port Calder is an island city of four districts. Three crews carved it up
while you were away: the Tidewater Kings hold the docks, the Cinder Crew
runs Foundry Row, and Silas Vane's Velvet Syndicate owns downtown. Ines, who
runs the Lantern Diner in Elm Heights, wants her city back.

Everything is procedural. There are no image, model or sound files. The city
is generated from a 10 x 10 text map, the buildings' window textures are
painted pixel by pixel at startup, people and cars are built from boxes,
and every sound effect, the music, the engine and the sirens are synthesized.

## Playing

| Action                    | Keyboard / mouse        | Gamepad               |
|---------------------------|-------------------------|-----------------------|
| Move / steer              | W A S D                 | Left stick            |
| Look                      | Mouse                   | Right stick           |
| Aim / fire                | Right / left mouse      | LT / RT               |
| Drive: gas / brake        | W / S                   | RT / LT               |
| Sprint                    | Left Shift              | Left stick click      |
| Jump / handbrake          | Space                   | A                     |
| Crouch                    | C                       | B                     |
| Reload                    | R                       | X                     |
| Weapons                   | 1-5, mouse wheel, Q     | LB / RB               |
| Enter car, talk, shop     | E                       | Y                     |
| Horn                      | H                       | Right stick click     |
| Map                       | M or Tab                | Back                  |
| Pause                     | Esc                     | Start                 |
| Fullscreen / AI overlay   | F11 / F1                |                       |

### The city

- **Elm Heights** (west) is home: houses, walk-ups, the Lantern Diner, the
  hospital and a Calder Hardware store.
- **The Spire** (center) is downtown: towers, plazas and Vane Tower.
- **Foundry Row** (east) is factories and smokestacks, and Teo's garage.
- **Saltmarsh Docks** (south) is container yards, warehouses and piers.

Traffic keeps right, pedestrians walk the sidewalks and cross at the
corners, and the day turns to a neon night every 18 minutes. Walk up to any
car and press E to get in. If someone is driving, you pull them out.

### Story and side content

- **Missions.** Yellow markers on the map are contacts: **I** is Ines at the
  diner and **T** is Teo at his garage. There are seven missions. You steal
  cars and a gang truck, clear a park, take down the Tidewater boss, torch
  vans against the clock, hold the diner, and finally go up against Vane
  Plaza. Dying, losing the mission vehicle, or running out of time fails a
  mission, and the contact will offer it again.
- **Hideouts.** Each gang district has three fenced yards. Clear one for
  $1,500. Clear all three in a district for a $2,500 bonus, and that
  gang's foot patrols stop showing up there.
- **Calder Hardware** (green **$** markers) sells guns, ammo, grenades, body
  armor and first aid. Better guns unlock as the story goes on.

### Combat

- Shots come from the gun toward whatever is under the crosshair, so cover
  between you and the target matters. Aiming tightens the spread. Firing,
  running and hip fire widen it. Headshots do 2.2 times the damage.
- Enemies use cover. They crouch behind crates and barriers, pop up to fire
  bursts, move when you flank them, fall back when hurt, and rush you if
  they are enforcers. They hear gunfire and call their friends.
- Cars can be shot, crashed and set on fire. A burning car explodes after a
  few seconds, so get out.
- Health slowly recovers to half after a quiet spell. Dying costs a
  hospital bill (10% of your cash, up to $1,500).

### Police heat

Crimes raise **heat** (the badges at the top right), but only if someone
sees them. An officer has to witness most crimes, though a civilian will
phone in an assault or a murder. Hurting police always counts.

- Level 1: nearby officers join in and more arrive on foot.
- Level 2: cruisers chase you and unload near you.
- Level 3: more cruisers, rifles and body armor.

To lose them, break line of sight. The bar under the badges fills while no
officer can see you, and fills faster once you are far from where they last
saw you.

## Building

Same setup as the other games in this repo (CMake, raylib 5.5, `petelib`):

```powershell
cmake -S . -B build -DFETCHCONTENT_SOURCE_DIR_RAYLIB=../dustbowl_outlaw/build/_deps/raylib-src
cmake --build build --config Release
.\build\Release\port_calder.exe
```

Leave out `FETCHCONTENT_SOURCE_DIR_RAYLIB` to download raylib instead.
Progress is saved to `port_calder_save.txt` in the working directory.

## Developer tools

```powershell
.\build\Release\port_calder.exe --verify                 # every check
.\build\Release\port_calder.exe --verify --seed 42       # same, other dice
.\build\Release\port_calder.exe --verify-mission 3       # one mission
.\build\Release\port_calder.exe --verify --trace         # bot status every 10 s
.\build\Release\port_calder.exe --capture shots          # scripted screenshots
```

`--verify` runs headless, with no window or audio. It checks:

1. **The city.** Pool sizes. Every named spot and guard post is walkable
   and connected to the safehouse. Parking spots are clear. Each gang
   district has three hideouts. There is a walking path from the street to
   every spot.
2. **Traffic.** 120 s of traffic and crowds around a moving player. No car
   may leave the island or go NaN, and traffic must be dense enough.
3. **Missions.** An autopilot in god mode plays each story mission from its
   contact to MISSION PASSED. It walks, steals cars, drives with the
   traffic AI, chases vans and shoots.
4. **Hideouts.** The autopilot clears one hideout per district.

The exit code is nonzero if anything fails. `--capture` plays a scripted
session at a fixed 1/60 s step and saves PNGs and a state log. It covers
the title, streets by day and night, aiming, a firefight, driving, a police
response, an explosion, the map, the shop, dialogue and death. Neither tool
reads or writes your save.

## Source map

One file per system; `src/main.c` has the full map.

| File               | System                                                     |
|--------------------|------------------------------------------------------------|
| `config.h`         | Every tunable: city layout, people, camera, cars, AI, heat |
| `entity.h/.c`      | The fat `entity_t`, fixed pool, generation handles         |
| `citygen.c`        | The text map and the block generators                      |
| `city.c`           | Collision grid, raycasts, ground height, district queries  |
| `nav.c`            | 1 m walkability grid, components, A* with string pulling   |
| `roads.c`          | Road graph, lanes, turn points, routes                     |
| `human.c`          | Person movement, collisions, falls, hit shape              |
| `player.c`         | Player controls, carjacking, contacts, the autopilot       |
| `ai.c`             | petelib behavior trees: cover, strafe, charge, flee        |
| `weapon.c`         | Guns, spread, reloads, grenades                            |
| `combat.c`         | Hit tests, damage, explosions, hostility, witnesses        |
| `vehicle.c`        | Arcade car physics, OBB collisions, fire                   |
| `traffic.c`        | Traffic population, lane following, pursuits               |
| `crowd.c`          | Pedestrians, gang and police foot patrols                  |
| `heat.c`           | Police heat, dispatch and evasion                          |
| `turf.c`           | Gang hideouts                                              |
| `mission.c`        | Mission runner                                             |
| `missions.c`       | The seven missions, as data                                |
| `render.c`         | Lighting from the clock, sky, chunked city, decals, FX     |
| `citymesh.c`       | Facade textures and static city meshes                     |
| `models.c`         | People and cars from unit meshes                           |
| `shaders.c`        | GLSL: lit world with fog and night windows, sky            |
| `hud.c`            | HUD, rotating minimap with GPS, map drawing                |
| `screens.c`        | Title, pause, map, shop, death, ending                     |
| `audio.c`          | Synthesized effects and music, engine and siren stream     |
| `devtools.c`       | `--verify` and `--capture`                                 |

To add a mission, append it to `missions.c` (the step kinds are described
in `mission.h`), bump `MISSION_COUNT`, and run `--verify`.
