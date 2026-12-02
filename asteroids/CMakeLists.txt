cmake_minimum_required(VERSION 3.8...4.4)
project(asteroids VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(ASTEROIDS_HOT_RELOAD "Build the game as a reloadable shared module" ON)
set(BUILD_SHARED_LIBS ${ASTEROIDS_HOT_RELOAD} CACHE BOOL "Shared raylib for hot reload" FORCE)
if (ASTEROIDS_HOT_RELOAD)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()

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

add_subdirectory(../petelib ${CMAKE_BINARY_DIR}/petelib)

if (ASTEROIDS_HOT_RELOAD)
    add_library(asteroids_game SHARED src/main.c)
    target_compile_definitions(asteroids_game PRIVATE PL_GAME_MODULE_BUILDING)
    target_link_libraries(asteroids_game PRIVATE petelib)
    petelib_add_game_host(asteroids asteroids_game)
    set(ASTEROIDS_CODE_TARGET asteroids_game)
else()
    add_executable(asteroids src/main.c)
    target_link_libraries(asteroids PRIVATE raylib)
    set(ASTEROIDS_CODE_TARGET asteroids)
endif()

if (WIN32 AND NOT ASTEROIDS_HOT_RELOAD)
    target_link_libraries(asteroids PRIVATE winmm gdi32 user32 shell32)
endif()

# Use the Windows subsystem without a co1nsole window in Release builds
# (comment this out if you want a console for printf/debug output)
if (MSVC AND NOT ASTEROIDS_HOT_RELOAD)
    target_link_options(asteroids PRIVATE $<$<CONFIG:Release>:/SUBSYSTEM:WINDOWS>)
endif()
