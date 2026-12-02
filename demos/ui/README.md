# Raylib UI demos with a shared C99 module

Both the green terminal and cozy retro UI demos now use the same helpers.
Each demo keeps its own layout, palette, title-bar controls, and animations.
All graphics are drawn with raylib. There are no external image assets, and
the terminal is a visual simulation, not a shell or network tool.

## Build both demos

Requirements: CMake 3.16+, a C compiler, and raylib's desktop build prerequisites.
By default, CMake fetches raylib **5.5**, the version used by both original demos.

From an x64 Visual Studio 2019 developer prompt:

```bat
cmake -S . -B build -G "Visual Studio 16 2019" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
build\Release\cyber_terminal_ui.exe
build\Release\cozy_terminal_ui.exe
```

On Linux with raylib's desktop build prerequisites already installed:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/cyber_terminal_ui
./build/cozy_terminal_ui
```

To use the official prebuilt Linux raylib 5.5 shared SDK instead, add
`-DRAYLIB_PREBUILT_ROOT=/path/to/raylib-5.5_linux_amd64` to the configure command
with a fresh build directory. That folder must contain `include/raylib.h` and
`lib/libraylib.so`. A desktop display is needed to run the demos, not to run the
helper tests. If your CTest predates `--test-dir`, run it from inside `build`.

## Reuse the module

Copy only `shared/demo_ui.c` and `shared/demo_ui.h` to your own raylib project.
Compile the source as C99 along with your app, include the header, and link
raylib (and the math library on Linux). No initialization is needed beyond
raylib's usual window setup.

- `ui_make_viewport()` fits a fixed design canvas inside the window without
  stretching it. Pass its camera to `BeginMode2D()`. The returned screen bounds
  can be used for clipping; pass `true` for a whole-pixel origin when using scissors.
- `ui_draw_panel()` draws a configurable background, outline, and optional
  shadow. Keep title text and controls in the app to customize the chrome.
- `ui_draw_progress_fill()` handles solid or segmented horizontal fills.
  Fractions below zero draw nothing; values above one fill the available width.
  Draw the track separately to keep its style independent.

```c
ui_viewport viewport = ui_make_viewport(
    DESIGN_WIDTH, DESIGN_HEIGHT, GetScreenWidth(), GetScreenHeight(), false);

BeginMode2D(viewport.camera);
ui_draw_panel(panel_bounds, &panel_style);
ui_draw_progress_fill(meter_bounds, meter_inset, progress, 0, 0, meter_color);
EndMode2D();
```

## Verification

Both demo executables compiled and linked in C99 mode with GCC on Linux using
the official raylib 5.5 shared SDK. The headless tests passed for aspect-ratio
scaling, panel drawing order and shadows, and solid and segmented fills.
Interactive rendering and the Visual Studio build were not verified.
