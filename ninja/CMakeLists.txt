cmake_minimum_required(VERSION 3.8...4.4)
project(moonstep VERSION 1.0.0 LANGUAGES C)

# Moonstep: an original single screen precision platformer (C99 + raylib).

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# --- Locate raylib -----------------------------------------------------
# 1) If raylib was installed via vcpkg (recommended), this just works when
#    you configure with -DCMAKE_TOOLCHAIN_FILE=<vcpkg root>/scripts/buildsystems/vcpkg.cmake
# 2) Otherwise, fall back to fetching and building raylib from source.
#    Tip: -DFETCHCONTENT_SOURCE_DIR_RAYLIB=<path to a raylib 5.5 checkout>
#    reuses a copy another game already downloaded.
find_package(raylib QUIET)

if (NOT raylib_FOUND)
	include(FetchContent)
	set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
	set(BUILD_GAMES OFF CACHE BOOL "" FORCE)

	FetchContent_Declare(
		raylib
		GIT_REPOSITORY https://github.com/raysan5/raylib.git
		GIT_TAG 5.5
		GIT_SHALLOW TRUE
	)
	FetchContent_MakeAvailable(raylib)
endif()

# --- petelib: shared utility library layered on top of raylib --------------
add_subdirectory(../petelib ${CMAKE_BINARY_DIR}/petelib)

# One source file per system; see src/main.c for the map.
add_executable(moonstep
    src/main.c
    src/game.c
    src/entity.c
    src/input.c
    src/stages.c
    src/level.c
    src/movement.c
    src/player.c
    src/guard.c
    src/hazards.c
    src/particles.c
    src/background.c
    src/render.c
    src/hud.c
    src/screens.c
    src/save.c
    src/audio.c
    src/solver.c
    src/devtools.c
)

# petelib links raylib publicly, so raylib comes along with it.
target_link_libraries(moonstep PRIVATE petelib)

if (MSVC)
    target_compile_options(moonstep PRIVATE /W4 /wd4996)
else()
    target_compile_options(moonstep PRIVATE -Wall -Wextra -Wpedantic)
    target_link_libraries(moonstep PRIVATE m)
endif()
