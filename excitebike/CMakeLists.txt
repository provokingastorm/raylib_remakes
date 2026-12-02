cmake_minimum_required(VERSION 3.8...4.4)
project(roostertail VERSION 1.0.0 LANGUAGES C)

# Roostertail: an original side-view motocross racer (C99 + raylib).

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(ROOSTERTAIL_HOT_RELOAD "Build the game as a reloadable shared module" ON)
set(BUILD_SHARED_LIBS ${ROOSTERTAIL_HOT_RELOAD} CACHE BOOL "Shared raylib for hot reload" FORCE)
if (ROOSTERTAIL_HOT_RELOAD)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()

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
set(ROOSTERTAIL_GAME_SOURCES
    src/game.c
    src/entity.c
    src/input.c
    src/tracks.c
    src/track.c
    src/bike.c
    src/rider.c
    src/race.c
    src/roster.c
    src/rival.c
    src/particles.c
    src/background.c
    src/render.c
    src/hud.c
    src/screens.c
    src/save.c
    src/audio.c
    src/custom.c
    src/editor.c
    src/editor_view.c
    src/devtools.c
)

if (ROOSTERTAIL_HOT_RELOAD)
    add_library(roostertail_game SHARED ${ROOSTERTAIL_GAME_SOURCES} src/hot_reload_api.c)
    target_link_libraries(roostertail_game PRIVATE petelib)
    petelib_add_game_host(roostertail roostertail_game)
    set(ROOSTERTAIL_CODE_TARGET roostertail_game)
else()
    add_executable(roostertail src/main.c ${ROOSTERTAIL_GAME_SOURCES})
    target_link_libraries(roostertail PRIVATE petelib)
    set(ROOSTERTAIL_CODE_TARGET roostertail)
endif()

if (MSVC)
    target_compile_options(${ROOSTERTAIL_CODE_TARGET} PRIVATE /W4 /wd4996)
else()
    target_compile_options(${ROOSTERTAIL_CODE_TARGET} PRIVATE -Wall -Wextra -Wpedantic)
    target_link_libraries(${ROOSTERTAIL_CODE_TARGET} PRIVATE m)
endif()
