# Asteroids (raylib, C99, MSVC)

A single-file Asteroids clone: rotating/thrusting ship, wraparound movement,
bullets, splitting asteroids, lives, score, and a level counter.

## Controls
- **Left/Right** or **A/D** — rotate
- **Up** or **W** — thrust
- **Space** — fire
- **Enter** — restart after game over
- **Esc** — quit

## Building with MSVC

### Option A: vcpkg + CMake (recommended)

1. Install [vcpkg](https://github.com/microsoft/vcpkg) if you don't have it:
   ```bat
   git clone https://github.com/microsoft/vcpkg.git
   cd vcpkg
   bootstrap-vcpkg.bat
   ```
2. Install raylib:
   ```bat
   vcpkg install raylib:x64-windows
   ```
3. From the `asteroids` folder, configure and build (use a
   "Developer Command Prompt for VS" or a normal terminal with CMake +
   MSVC on PATH):
   ```bat
   cmake -B build -A x64 -DCMAKE_TOOLCHAIN_FILE=<path-to-vcpkg>/scripts/buildsystems/vcpkg.cmake
   cmake --build build --config Release
   ```
4. Run it:
   ```bat
   build\Release\asteroids.exe
   ```

### Option B: CMake without vcpkg

If raylib isn't found via `find_package`, `CMakeLists.txt` automatically
fetches and builds raylib from source via `FetchContent` (requires git and
internet access):
```bat
cmake -B build -A x64
cmake --build build --config Release
```

### Option C: Plain `cl.exe` (no CMake)

If you already have raylib built/installed somewhere (e.g. a prebuilt
`raylib-5.5_win64_msvc16` package from raylib's GitHub releases), you can
compile directly from a Developer Command Prompt:
```bat
cl /std:c11 /O2 main.c /I "<raylib>\include" ^
   /link /LIBPATH:"<raylib>\lib" raylib.lib winmm.lib gdi32.lib user32.lib shell32.lib ^
   /out:asteroids.exe
```
(MSVC has no dedicated `/std:c99` flag; `/std:c11` compiles this file
identically since it only uses C99 features, and raylib's own headers
target the same subset.)

## Files
- `main.c` — the game (single translation unit, C99)
- `CMakeLists.txt` — build script (vcpkg-aware, with a from-source fallback)
