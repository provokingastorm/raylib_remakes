cmake_minimum_required(VERSION 3.16...4.4)
project(behavior_shapes LANGUAGES C)

# Behavior Shapes: a petelib behavior tree demo drawn with basic shapes.
#
# petelib is downloaded from GitHub.  To build against a local checkout
# instead, configure with -DFETCHCONTENT_SOURCE_DIR_PETELIB=<path>.

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

include(FetchContent)

find_package(raylib 5.5 QUIET)
if(NOT TARGET raylib)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(raylib
        GIT_REPOSITORY https://github.com/raysan5/raylib.git
        GIT_TAG 5.5
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(raylib)
endif()

FetchContent_Declare(petelib
    GIT_REPOSITORY https://github.com/provokingastorm/petelib.git
    GIT_TAG main
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(petelib)

add_executable(behavior_shapes
    src/main.c
    src/ai_plugin.c
    src/world.c
    src/render.c)
# petelib's headers moved from include/ to src/ and its CMakeLists currently
# exports no include directory, so name both layouts here.
target_include_directories(behavior_shapes PRIVATE
    src
    ${petelib_SOURCE_DIR}/src
    ${petelib_SOURCE_DIR}/include)
target_link_libraries(behavior_shapes PRIVATE petelib raylib)
if(NOT MSVC)
    target_link_libraries(behavior_shapes PRIVATE m)
endif()

if(MSVC)
    target_compile_options(behavior_shapes PRIVATE /W4)
else()
    target_compile_options(behavior_shapes PRIVATE -Wall -Wextra -Wpedantic)
endif()
