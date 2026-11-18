cmake_minimum_required(VERSION 3.8...4.4)

project(cyber_minesweeper VERSION 1.0.0 LANGUAGES C
)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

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


add_executable(cyber_minesweeper
    src/minesweeper.c
)

target_link_libraries(
    cyber_minesweeper
    PRIVATE
    raylib
)

if(MSVC)
    target_compile_options(
        cyber_minesweeper
        PRIVATE
        /W4
    )
else()
    target_compile_options(
        cyber_minesweeper
        PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
endif()