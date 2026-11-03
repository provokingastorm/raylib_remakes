# Turn-Based RPG Battle Prototype

A small C99 and raylib battle prototype featuring a three-character party against three enemies. It uses keyboard controls, distinct party skills, enemy behaviors, action timing bonuses, guarding, and victory or defeat states.

## Build

Install raylib 4.x or newer with its CMake package, then run:

```sh
cmake -S . -B build
cmake --build build
```

Run the resulting `turn_based_rpg` executable from the build directory.

## Controls

- **Up / Down:** choose a command
- **Left / Right:** choose a target
- **Enter:** confirm a command or target
- **Space:** confirm the timed action
- **Enter:** restart after victory or defeat

Mara's skill heals an ally, Pip's skill damages every living enemy, and Tink's skill deals heavy single-target damage. Press Space while the moving marker is in the green zone to improve attacks or reduce incoming damage. Guard reduces the next hit against that character.
