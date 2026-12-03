cmake_minimum_required(VERSION 3.10...4.4)
project(port_calder VERSION 1.0.0 LANGUAGES C)

# Port Calder: an original open world third person shooter (C99 + raylib).

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(PORT_CALDER_HOT_RELOAD "Build the game as a reloadable shared module" ON)
set(BUILD_SHARED_LIBS ${PORT_CALDER_HOT_RELOAD} CACHE BOOL "Shared raylib for hot reload" FORCE)

if (PORT_CALDER_HOT_RELOAD)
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

# --- Port Calder core types shared by the game and editor ------------------
add_subdirectory(src/port_calder_core)

# --- Port Calder core types shared by the game and editor ------------------
#add_subdirectory(src/port_calder)

# One source file per system; see src/main.c for the map.
set(PORT_CALDER_GAME_SOURCES
    src/game.c
    src/entity.c
    src/input.c
    src/city.c
    src/citygen.c
    src/level_data.c
    src/nav.c
    src/roads.c
    src/human.c
    src/player.c
    src/ai.c
    src/weapon.c
    src/combat.c
    src/vehicle.c
    src/traffic.c
    src/crowd.c
    src/heat.c
    src/interior.c
    src/breakables.c
    src/turf.c
    src/mission.c
    src/missions.c
    src/world.c
    src/particles.c
    src/camera.c
    src/shaders.c
    src/meshbuild.c
    src/citymesh.c
    src/models.c
    src/render.c
    src/hud.c
    src/screens.c
    src/save.c
    src/audio.c
    src/devtools.c
    src/netgame.c
)

if (PORT_CALDER_HOT_RELOAD)
    add_library(port_calder_game SHARED ${PORT_CALDER_GAME_SOURCES} src/hot_reload_api.c)
    target_link_libraries(port_calder_game PRIVATE petelib port_calder_core)
    petelib_add_game_host(port_calder port_calder_game)
    target_link_libraries(port_calder PRIVATE port_calder_core)
    set(PORT_CALDER_CODE_TARGET port_calder_game)
else()
    add_executable(port_calder src/main.c ${PORT_CALDER_GAME_SOURCES})
    target_link_libraries(port_calder PRIVATE petelib port_calder_core)
    set(PORT_CALDER_CODE_TARGET port_calder)
endif()

add_executable(port_calder_editor src/level_editor.c src/level_data.c)
target_link_libraries(port_calder_editor PRIVATE raylib port_calder_core)
set_target_properties(port_calder_editor PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if (MSVC)
    target_compile_options(${PORT_CALDER_CODE_TARGET} PRIVATE /W4 /wd4996)
    target_compile_options(port_calder_editor PRIVATE /W4 /wd4996)
else()
    target_compile_options(${PORT_CALDER_CODE_TARGET} PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
    target_compile_options(port_calder_editor PRIVATE -Wall -Wextra -Wpedantic)
    target_link_libraries(${PORT_CALDER_CODE_TARGET} PRIVATE m)
endif()
