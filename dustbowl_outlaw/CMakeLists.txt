cmake_minimum_required(VERSION 3.8...4.4)
project(dustbowl_outlaw VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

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

# --- petelib: shared utility library layered on top of raylib --------------
add_subdirectory(../petelib ${CMAKE_BINARY_DIR}/petelib)

add_executable(dustbowl_outlaw
    src/dustbowl_outlaw.c
    src/dustbowl_graphics.c
)

# petelib links raylib publicly, so raylib comes along with it.
target_link_libraries(dustbowl_outlaw PRIVATE petelib)

if (MSVC)
    target_compile_options(dustbowl_outlaw PRIVATE /W4 /wd4996)
else()
    target_compile_options(dustbowl_outlaw PRIVATE -Wall -Wextra -Wpedantic)
endif()
