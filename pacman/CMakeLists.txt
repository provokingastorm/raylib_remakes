# ==============================================================================
# CYBER-MAN 2077 - CMake build script
# ------------------------------------------------------------------------------
# Supports CMake 3.8 through 4.4. The "3.8...4.4" range syntax tells CMake 3.12+
# which policy version to use, while older versions (3.8 - 3.11) simply read it
# as "3.8".
#
# Usage:
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
#   cmake --build build --config Release
#
# Where raylib comes from (first match wins):
#   1. An installed raylib that find_package(raylib) can locate
#      (vcpkg, Conan, system package, or -Draylib_DIR=...).
#   2. Downloaded and built from source with FetchContent (needs CMake >= 3.11
#      and network access; see CYBER_MAN_RAYLIB_GIT_TAG below).
# ==============================================================================

cmake_minimum_required(VERSION 3.8...4.4)

project(cyber_man
    VERSION 1.0.0
    DESCRIPTION "Neon cyberpunk Pac-Man clone written in C99 with raylib"
    LANGUAGES C)

# ------------------------------------------------------------------------------
# Options
# ------------------------------------------------------------------------------

# Release is the sensible default for a game when the user does not pick one
# (only applies to single-config generators such as Makefiles and Ninja).
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
        "Debug" "Release" "RelWithDebInfo" "MinSizeRel")
endif()

set(CYBER_MAN_RAYLIB_GIT_TAG "5.5" CACHE STRING
    "raylib git tag to download when no installed raylib is found")

option(CYBER_MAN_HIDE_CONSOLE
    "Windows only: do not open a console window next to the game" OFF)

# ------------------------------------------------------------------------------
# Language standard: strict C99, no compiler extensions
# ------------------------------------------------------------------------------

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(CYBER_MAN_HOT_RELOAD "Build the game as a reloadable shared module" ON)
set(BUILD_SHARED_LIBS ${CYBER_MAN_HOT_RELOAD} CACHE BOOL "Shared raylib for hot reload" FORCE)
if (CYBER_MAN_HOT_RELOAD)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()

# ------------------------------------------------------------------------------
# Locate or fetch raylib
# ------------------------------------------------------------------------------

find_package(raylib QUIET)

if(NOT raylib_FOUND)
    if(CMAKE_VERSION VERSION_LESS 3.11)
        message(FATAL_ERROR
            "raylib was not found and this CMake (${CMAKE_VERSION}) is too old "
            "to download it automatically (FetchContent needs 3.11+).\n"
            "Install raylib and point CMake at it, for example:\n"
            "  cmake -S . -B build -Draylib_DIR=<path to raylib's cmake files>")
    endif()

    message(STATUS "raylib not found on this system - fetching ${CYBER_MAN_RAYLIB_GIT_TAG}")

    include(FetchContent)

    # Keep the raylib sub-build minimal.
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES    OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(raylib
        GIT_REPOSITORY https://github.com/raysan5/raylib.git
        GIT_TAG        ${CYBER_MAN_RAYLIB_GIT_TAG}
        GIT_SHALLOW    ON)

    if(CMAKE_VERSION VERSION_LESS 3.14)
        # FetchContent_MakeAvailable() does not exist before CMake 3.14.
        FetchContent_GetProperties(raylib)
        if(NOT raylib_POPULATED)
            FetchContent_Populate(raylib)
            add_subdirectory(${raylib_SOURCE_DIR} ${raylib_BINARY_DIR})
        endif()
    else()
        FetchContent_MakeAvailable(raylib)
    endif()
endif()

# ------------------------------------------------------------------------------
# Game executable
# ------------------------------------------------------------------------------

add_subdirectory(../petelib ${CMAKE_BINARY_DIR}/petelib)

if (CYBER_MAN_HOT_RELOAD)
    add_library(cyber_man_game SHARED src/cyber_man.c)
    target_compile_definitions(cyber_man_game PRIVATE PL_GAME_MODULE_BUILDING)
    target_link_libraries(cyber_man_game PRIVATE petelib)
    petelib_add_game_host(cyber_man cyber_man_game)
    set(CYBER_MAN_CODE_TARGET cyber_man_game)
else()
    add_executable(cyber_man src/cyber_man.c)
    target_link_libraries(cyber_man PRIVATE raylib)
    set(CYBER_MAN_CODE_TARGET cyber_man)
endif()

# libm is a separate library on Linux/BSD (math functions such as sinf).
if(UNIX AND NOT APPLE)
    target_link_libraries(${CYBER_MAN_CODE_TARGET} PRIVATE m)
    if (CYBER_MAN_HOT_RELOAD)
        target_link_libraries(cyber_man PRIVATE m)
    endif()
endif()

# ------------------------------------------------------------------------------
# Compiler warnings
# ------------------------------------------------------------------------------

if(MSVC)
    target_compile_options(${CYBER_MAN_CODE_TARGET} PRIVATE /W4)
    if (CYBER_MAN_HOT_RELOAD)
        target_compile_options(cyber_man PRIVATE /W4)
    endif()
else()
    target_compile_options(${CYBER_MAN_CODE_TARGET} PRIVATE -Wall -Wextra -Wpedantic)
    if (CYBER_MAN_HOT_RELOAD)
        target_compile_options(cyber_man PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

# ------------------------------------------------------------------------------
# Optional: hide the console window on Windows
# The game uses a plain main(), so the entry point must be redirected.
# ------------------------------------------------------------------------------

if(WIN32 AND CYBER_MAN_HIDE_CONSOLE)
    if(MSVC)
        set_target_properties(cyber_man PROPERTIES
            LINK_FLAGS "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup")
    else()
        set_target_properties(cyber_man PROPERTIES
            LINK_FLAGS "-mwindows")
    endif()
endif()

# ------------------------------------------------------------------------------
# Install rule: `cmake --install build --prefix <dir>`
# ------------------------------------------------------------------------------

install(TARGETS cyber_man RUNTIME DESTINATION bin)
if (CYBER_MAN_HOT_RELOAD)
    install(TARGETS cyber_man_game
        RUNTIME DESTINATION bin
        LIBRARY DESTINATION bin)
endif()
