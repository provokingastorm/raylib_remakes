cmake_minimum_required(VERSION 3.8...4.4)
project(dustbowl_outlaw VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# --- Hot reload ------------------------------------------------------------
# ON:  the game code (dustbowl_outlaw.c, dustbowl_graphics.c) is built as the
#      dustbowl_game shared library.  The dustbowl_outlaw executable is a thin
#      host that reloads it whenever it is rebuilt, keeping the game state:
#          cmake --build build --target dustbowl_game
# OFF: everything is linked into one executable (use this for releases).
option(DUSTBOWL_HOT_RELOAD
    "Build the game code as a shared library the host reloads while running"
    ON)

# The executable, the game library and raylib's DLL all go in one folder so
# the host finds them at run time (multi-config generators add /<Config>).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# The host and the game library must share ONE copy of raylib (it holds the
# window, input and OpenGL state), so hot reload needs raylib as a shared
# library.  This must be set before raylib is configured.
set(BUILD_SHARED_LIBS ${DUSTBOWL_HOT_RELOAD} CACHE BOOL
    "Build raylib as a shared library (follows DUSTBOWL_HOT_RELOAD)" FORCE)

# --- Locate raylib -----------------------------------------------------
# 1) If raylib was installed via vcpkg (recommended), this just works when
#    you configure with -DCMAKE_TOOLCHAIN_FILE=<vcpkg root>/scripts/buildsystems/vcpkg.cmake
# 2) Otherwise, fall back to fetching and building raylib from source.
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

if (DUSTBOWL_HOT_RELOAD)
    get_target_property(DUSTBOWL_RAYLIB_TYPE raylib TYPE)
    if (DUSTBOWL_RAYLIB_TYPE STREQUAL "STATIC_LIBRARY")
        message(FATAL_ERROR
            "DUSTBOWL_HOT_RELOAD needs a shared raylib, but the raylib found "
            "is static.  Install a shared raylib, or configure with "
            "-DDUSTBOWL_HOT_RELOAD=OFF.")
    endif()
endif()

# --- petelib: shared utility library layered on top of raylib --------------
add_subdirectory(../petelib ${CMAKE_BINARY_DIR}/petelib)

# --- Warnings --------------------------------------------------------------
function(dustbowl_set_warnings target)
    if (MSVC)
        target_compile_options(${target} PRIVATE /W4 /wd4996)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# --- Game code -------------------------------------------------------------
set(DUSTBOWL_GAME_SOURCES
    src/dustbowl_outlaw.c
    src/dustbowl_graphics.c
)

if (DUSTBOWL_HOT_RELOAD)
    add_library(dustbowl_game SHARED ${DUSTBOWL_GAME_SOURCES})
    target_compile_definitions(dustbowl_game PRIVATE
        DUSTBOWL_HOT_RELOAD
        DUSTBOWL_BUILDING_GAME_LIBRARY)
    # Only dustbowl_get_api is exported; no "lib" prefix on any platform.
    set_target_properties(dustbowl_game PROPERTIES
        PREFIX ""
        C_VISIBILITY_PRESET hidden)
    # petelib is static but linked into a shared library.
    set_target_properties(petelib PROPERTIES POSITION_INDEPENDENT_CODE ON)
else()
    add_library(dustbowl_game STATIC ${DUSTBOWL_GAME_SOURCES})
endif()

# petelib links raylib publicly, so raylib comes along with it.
target_link_libraries(dustbowl_game PRIVATE petelib)
dustbowl_set_warnings(dustbowl_game)

# --- Host executable -------------------------------------------------------
add_executable(dustbowl_outlaw src/dustbowl_host.c)
dustbowl_set_warnings(dustbowl_outlaw)

if (DUSTBOWL_HOT_RELOAD)
    target_compile_definitions(dustbowl_outlaw PRIVATE
        DUSTBOWL_HOT_RELOAD
        "DUSTBOWL_GAME_LIBRARY_FILE=\"$<TARGET_FILE_NAME:dustbowl_game>\"")
    # petelib provides the loader; CMAKE_DL_LIBS is dlopen on Linux.
    target_link_libraries(dustbowl_outlaw PRIVATE petelib ${CMAKE_DL_LIBS})
    # Loaded at run time, not linked, but must exist before the host runs.
    add_dependencies(dustbowl_outlaw dustbowl_game)
else()
    target_link_libraries(dustbowl_outlaw PRIVATE dustbowl_game petelib)
endif()

set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    PROPERTY VS_STARTUP_PROJECT dustbowl_outlaw)
