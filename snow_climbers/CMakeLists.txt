cmake_minimum_required(VERSION 3.8...4.4)
project(snow_climbers VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(SNOW_CLIMBERS_HOT_RELOAD "Build the game as a reloadable shared module" ON)
set(BUILD_SHARED_LIBS ${SNOW_CLIMBERS_HOT_RELOAD} CACHE BOOL "Shared raylib for hot reload" FORCE)
if (SNOW_CLIMBERS_HOT_RELOAD)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()

find_package(raylib QUIET)
if (NOT raylib_FOUND)
    include(FetchContent)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(raylib
        GIT_REPOSITORY https://github.com/raysan5/raylib.git
        GIT_TAG 5.5
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(raylib)
endif()

add_subdirectory(../petelib ${CMAKE_BINARY_DIR}/petelib)

if (SNOW_CLIMBERS_HOT_RELOAD)
    add_library(snow_climbers_game SHARED src/main.c)
    target_compile_definitions(snow_climbers_game PRIVATE PL_GAME_MODULE_BUILDING)
    target_link_libraries(snow_climbers_game PRIVATE petelib)
    petelib_add_game_host(snow_climbers snow_climbers_game)
    add_custom_command(TARGET snow_climbers POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:snow_climbers>/assets")
    set(SNOW_CLIMBERS_CODE_TARGET snow_climbers_game)
else()
    add_executable(snow_climbers src/main.c)
    target_link_libraries(snow_climbers PRIVATE raylib)
    add_custom_command(TARGET snow_climbers POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:snow_climbers>/assets")
    set(SNOW_CLIMBERS_CODE_TARGET snow_climbers)
endif()

if (MSVC)
    target_compile_options(${SNOW_CLIMBERS_CODE_TARGET} PRIVATE /W4 /wd4996)
else()
    target_compile_options(${SNOW_CLIMBERS_CODE_TARGET} PRIVATE -Wall -Wextra -Wpedantic)
endif()
