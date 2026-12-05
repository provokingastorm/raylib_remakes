# Briar March

Briar March is an original top-down tactics game for one player. Lead Alder
against the Ember AI on Alder Ford or Heathwatch. Destroy the opposing keep to
win.

## Build and run

Use CMake 3.16 or later and a C99 toolchain. From the repository root:

~~~sh
cmake -S briar_march -B briar_march/build -DCMAKE_BUILD_TYPE=Release
cmake --build briar_march/build --config Release
~~~

Run the executable in `briar_march/build/bin/Release`. Launch it from any
working directory. The build copies the required `data` folder beside the
executable.

CMake finds an installed raylib 5.5 or fetches it, then fetches the pinned
[petelib revision](https://github.com/provokingastorm/petelib/tree/6d422fb3ed86e0621959648dd65466c726a7b4d2)
from GitHub. For an offline build, set `FETCHCONTENT_SOURCE_DIR_RAYLIB` and
`FETCHCONTENT_SOURCE_DIR_PETELIB` to absolute paths to existing checkouts.

## Play

| Input | Action |
| --- | --- |
| Click or arrow keys + Enter | Select a ready unit and then choose a highlighted destination. Select its current tile to act without moving. |
| Click an outlined enemy or focus it and press Enter | Attack. The inspector previews damage and retaliation. |
| Hold or Enter on the chosen destination | Finish the move and hold position. |
| Claim or C | Capture the village at the destination with a Warden or Outrider. |
| Click Alder Keep or press B | Open recruitment. Pick a unit and deploy it onto a highlighted square. |
| Space | End the turn and let Ember act. |
| Right click or Esc | Go back. |
| H / F2 / M | Open the field guide, choose a map, or toggle sound. |

A unit gets one order per turn. Terrain uses movement points, and allies can be
passed through when there is a free destination. Attacks use orthogonal grid
distance and may cross intervening terrain. Surviving defenders counter if the
attacker is in range. Woods and ridges reduce incoming damage. Wounded units
deal less damage. Ballistae can fire only when stationary.

Keeps and claimed villages pay gold at the start of a turn. A unit on a friendly
village heals at that time. Each side can recruit once per turn, and recruits
become ready on their side's next turn.

## Data and code

Edit `data/rules.txt` for terrain costs and cover, unit statistics, damage
matchups, and the economy. Each map file has a name, dimensions, terrain rows,
and starting-unit records. The files document their record formats. Map
characters `1` and `2` mark the two keeps, `a` and `b` are owned villages,
and `v` marks a neutral village. The executable accepts an alternate data
directory as its first argument.

`battle.c` applies the same validated orders for both factions. The AI scores
reachable attacks, claims, and routes, then uses a petelib behavior tree to
execute field orders, recruit, and pass control. Petelib also generates the
sound effects. One allocated session owns the maps, battle, AI, and UI state.
Fixed-capacity arrays and reusable unit slots keep turn processing
allocation-free. Shutdown releases the session and the raylib resources.
