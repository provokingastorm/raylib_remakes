cmake_minimum_required(VERSION 3.8...4.4)

project(cyber_minesweeper VERSION 1.0.0 LANGUAGES C
)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(MINESWEEPER_HOT_RELOAD "Build the game as a reloadable shared module" ON)
set(BUILD_SHARED_LIBS ${MINESWEEPER_HOT_RELOAD} CACHE BOOL "Shared raylib for hot reload" FORCE)
if (MINESWEEPER_HOT_RELOAD)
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

if (MINESWEEPER_HOT_RELOAD)
    add_library(minesweeper_game SHARED src/minesweeper.c)
    target_compile_definitions(minesweeper_game PRIVATE PL_GAME_MODULE_BUILDING)
    target_link_libraries(minesweeper_game PRIVATE petelib)
    petelib_add_game_host(cyber_minesweeper minesweeper_game)
    set(MINESWEEPER_CODE_TARGET minesweeper_game)
else()
    add_executable(cyber_minesweeper src/minesweeper.c)
    target_link_libraries(cyber_minesweeper PRIVATE raylib)
    set(MINESWEEPER_CODE_TARGET cyber_minesweeper)
endif()

if(MSVC)
    target_compile_options(
        ${MINESWEEPER_CODE_TARGET}
        PRIVATE
        /W4
    )
else()
    target_compile_options(
        ${MINESWEEPER_CODE_TARGET}
        PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()
