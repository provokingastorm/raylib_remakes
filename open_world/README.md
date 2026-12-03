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
| In a car: lean out / fire | Right / left mouse      | LB / RB               |
| Sprint                    | Left Shift              | Left stick click      |
| Jump / handbrake          | Space                   | A                     |
| Crouch / take cover       | C                       | B                     |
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

Dusk is gradual. Office windows and street lamps switch on one at a time
while the sun is still low, the sunset glows on the sun's side of the sky,
and the sunlight fades out before the moonlight fades in. Dawn runs the
same way in reverse.

A few doors have a lit sign over them. Press E at one to go inside:
- **the safehouse**, upstairs in the Elm Heights walk-up by the diner
- **the Halden Building's 14th floor**, an office floor in The Spire
- **Spire Apartment 3B**, a walk-up targeted in the bomb heist
- **a workshop** on Foundry Row
- **the Brine Barrel**, a dockside bar in Saltmarsh Docks

Rooms are solid, and their low furniture works as cover. Doors stay shut
while the police are after you, except for the active bomb mission's target
building. Inside, the minimap and map show where the door is, and E at the
door on your way out puts you back on the sidewalk.

### Story and side content

- **Missions.** Yellow markers on the map are contacts: **I** is Ines at the
  diner and **T** is Teo at his garage. There are eight missions. You steal
  cars and a gang truck, clear a park, take down the Tidewater boss, torch
  vans against the clock, hold the diner, disarm a bomb in a Spire apartment,
  and finally go up against Vane Plaza. Dying, losing the mission vehicle,
  or running out of time fails a mission, and the contact will offer it again.
- **Hideouts.** Each gang district has three fenced yards. Clear one for
  $1,500. Clear all three in a district for a $2,500 bonus, and that
  gang's foot patrols stop showing up there.
- **Calder Hardware** (green **$** markers) sells guns, ammo, grenades, body
  armor and first aid. Better guns unlock as the story goes on.

### Combat

- Shots come from the gun toward whatever is under the crosshair, so cover
  between you and the target matters. Aiming tightens the spread. Firing,
  running and hip fire widen it. Headshots do 2.2 times the damage.
- **Cover.** Press crouch next to a crate, barrier, barrel, planter or
  hedge to duck behind it. Left and right slide along it and a little past
  each end so you can peek round. Aim or fire to pop up over the top, and
  let go to duck again. Crouch again, jump, sprint or walk away to leave.
- **Shooting from cars.** In any seat, hold aim to lean out of your window
  and fire at whatever is under the crosshair. You keep driving with
  W / S, or with the triggers on a gamepad, where the bumpers shoot. Only
  the pistol and SMG fit out of a window: leaning out with another gun
  switches to the SMG (or the pistol), and the weapon keys pick between
  them. Speed spoils your aim, and the driver aims a little worse with one
  hand on the wheel. You can't hit your own car.
- Enemies use cover. They crouch behind crates and barriers, pop up to fire
  bursts, move when you flank them, fall back when hurt, and rush you if
  they are enforcers. They hear gunfire and call their friends.
- Cars can be shot, crashed and set on fire. A burning car explodes after a
  few seconds, so get out.
- Street lamps and trees give way. Hit a lamp post faster than walking
  pace and it topples over, sparking, while the car carries on a little
  slower; a fallen lamp's light is out. Trees are sturdier: a gentle bump
  stops the car, but hit one at a run (7 m/s or more) and it snaps,
  shedding leaves, and costs the car more speed. Explosions flatten both.
  They are put back a few minutes later, once nobody is around to see it.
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

### Co-op (up to 8 players)

One player hosts and runs the city. Everyone else joins over the network
and plays in the same city with them. The story, the money and the police
heat belong to the whole crew.

- **Host.** Pick **Host Co-op** on the title screen. It continues your
  saved story (or starts a new one) and opens UDP port 27960. The pause
  menu shows the address your friends should use. To play across the
  internet, forward UDP 27960 on your router to the host's PC, or use a
  LAN tunnel such as a VPN.
- **Join.** Pick **Join Co-op**, type the host's address (add `:port` if
  it is not 27960) and your name, then press Enter. You appear next to the
  host. The address and name are remembered in `port_calder_coop.txt`.
- **From the command line:** `--host [port]`, `--join address[:port]` and
  `--name Name`.

How the crew works:

- Anyone can talk to Ines or Teo to start a mission. Anyone can move the
  dialogue on, and anyone can finish a step: get in the car, reach the
  spot, deliver the van. A mission fails only when the **whole crew** is
  down at once (or the timer or the vehicle runs out). Survive-the-diner
  steps need at least one of you to stay inside.
- Money is one shared wallet. Rewards go into it, the shop and hospital
  bills come out of it. Each player keeps their own guns, ammo and armor.
- Heat is shared. Police chase whichever of you they last saw, and they
  forget only once nobody is wanted. Gangs fight whoever is nearest or
  whoever shot them.
- No friendly fire. Your crew's names float over their heads, they show
  on the minimap and map in their shirt colors, and the top right of the
  HUD lists everyone's health.
- The city keeps running while anyone is paused, in the map, or in the
  shop. Only the host's game saves.

Under the hood, the host simulates everything. Clients send their
controls about 60 times a second and get back a snapshot of the world
near them 20 times a second (roughly 50 to 180 KB/s per client, depending
on how busy it is). Both machines need the same build of the game.

## Building

Same setup as the other games in this repo (CMake, raylib 5.5, `petelib`):

```powershell
cmake -S . -B build -DFETCHCONTENT_SOURCE_DIR_RAYLIB=../dustbowl_outlaw/build/_deps/raylib-src
cmake --build build --config Release
.\build\bin\Release\port_calder.exe
```

Leave out `FETCHCONTENT_SOURCE_DIR_RAYLIB` to download raylib instead. On
Linux, install the X11 and ALSA development packages that raylib needs
(`libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev
libasound2-dev`), then build with the same two cmake commands.
Progress is saved to `port_calder_save.txt` in the working directory.

### City level editor

Build the separate block layout editor alongside the game, then run
`port_calder_editor` from the same output folder as `port_calder`. The editor
paints the 10 × 10 city plan, edits the procedural seed, supports undo/redo,
and saves a validated `port_calder_level.txt` beside the executables. Launch
Port Calder again to regenerate the city from the saved layout.

```powershell
.\build\bin\Release\port_calder_editor.exe
```

Left click or drag to paint, right click a block to sample it, and use the
palette to choose a block type. Arrow keys move the cell cursor; Enter paints
the selected block. `Q` / `E` cycle the palette. `Ctrl+Z` / `Ctrl+Y` undo and
redo, `Ctrl+S` saves, `Ctrl+O` reloads the saved layout, and `Ctrl+R` restores
the built-in city. The `[` / `]` keys adjust the seed by one and `-` / `=` by
one thousand. The editor prevents saving layouts that remove story landmarks,
misplace the two hardware shops, or change the three hideouts assigned to each
gang district.

## Developer tools

```powershell
.\build\Release\port_calder.exe --verify                 # every check
.\build\Release\port_calder.exe --verify --seed 42       # same, other dice
.\build\Release\port_calder.exe --verify-mission 3       # one mission
.\build\Release\port_calder.exe --verify --trace         # bot status every 10 s
.\build\Release\port_calder.exe --capture shots          # scripted screenshots
```

Co-op soak test: start a bot host, then bot clients. Each one plays for
`--seconds`, then prints what it saw and exits nonzero on a failure.
The host's bot plays the story. Client bots follow it, steal cars to keep
up, and shoot anything hostile.

```powershell
.\build\Release\port_calder.exe --net-test --host 27960 --players 4 --seconds 120
.\build\Release\port_calder.exe --net-test --join 127.0.0.1 --players 4 --seconds 120 --name Kit
# add --shots <folder> to any of them for a window and a screenshot every 9 s
```

`--verify` runs headless, with no window or audio. It checks:

1. **The city.** Pool sizes. Every named spot and guard post is walkable
   and connected to the safehouse. Parking spots are clear. Each gang
   district has three hideouts. There is a walking path from the street to
   every spot.
2. **Traffic.** 120 s of traffic and crowds around a moving player. No car
   may leave the island or go NaN, and traffic must be dense enough.
   **Interiors**, in the same part: every door is reachable on foot and
   shut while wanted. Going in and out works through the real controls.
   Walls hold the player and stop shots, and traffic comes back after a
   spell indoors.
   **Drive-by**, in the same part: from a parked car, fire alone does
   nothing, leaning out with a rifle swaps to the SMG, the shots hit a
   target on the street, and the shooter's own car takes no damage.
   **Lamp posts and trees**, in the same part: a car driven into a post or
   a tree at speed knocks it down and goes through, a slow push leaves a
   post standing, a hit between the two break speeds fells a lamp but not
   a tree, an explosion flattens a tree, and they all stand again after
   the respawn time.
3. **Missions.** An autopilot in god mode plays each story mission from its
   contact to MISSION PASSED. It walks, steals cars, drives with the
   traffic AI, chases vans and shoots.
4. **Hideouts.** The autopilot clears one hideout per district.

The exit code is nonzero if anything fails. `--capture` plays a scripted
session at a fixed 1/60 s step and saves PNGs and a state log. It covers
the title, streets by day and night, aiming, a firefight, cover, each
building door and the room behind it, one street from late afternoon to
night (`dusk_*`), shooting from a car, a lamp post knocked over at night
and a tree at dusk,
driving, a police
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
| `interior.c`       | Building doors, the rooms behind them, the teleport        |
| `breakables.c`     | Lamp posts and trees that give way: fall, lights out, respawn |
| `turf.c`           | Gang hideouts                                              |
| `mission.c`        | Mission runner                                             |
| `missions.c`       | The eight missions, as data                                |
| `render.c`         | Lighting from the clock, sky, chunked city, decals, FX     |
| `citymesh.c`       | Facade textures and static city meshes                     |
| `models.c`         | People and cars from unit meshes                           |
| `shaders.c`        | GLSL: lit world with fog and night windows, sky            |
| `hud.c`            | HUD, rotating minimap with GPS, map drawing                |
| `screens.c`        | Title, pause, map, shop, death, ending                     |
| `audio.c`          | Synthesized effects and music, engine and siren stream     |
| `devtools.c`       | `--verify`, `--capture` and the co-op soak test            |
| `netgame.c`        | Co-op: controls in, snapshots out, the client's mirror     |

Co-op's UDP sockets, packet writer and reader, datagram batching and
reliable messages come from petelib (`petelib_net.h`, `petelib_packet.h`),
so other games can use them too. `netgame.c` is only Port Calder's protocol.

To add a mission, append it to `missions.c` (the step kinds are described
in `mission.h`), bump `MISSION_COUNT`, and run `--verify`.
