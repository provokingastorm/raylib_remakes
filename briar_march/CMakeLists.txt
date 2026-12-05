cmake_minimum_required(VERSION 3.16...4.4)
project(briar_march LANGUAGES C)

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
    GIT_TAG 6d422fb3ed86e0621959648dd65466c726a7b4d2)
FetchContent_MakeAvailable(petelib)

add_executable(briar_march
    src/main.c
    src/scenario.c
    src/battle.c
    src/ai.c
    src/view.c)
target_include_directories(briar_march PRIVATE ${petelib_SOURCE_DIR}/src)
target_link_libraries(briar_march PRIVATE petelib)

set_target_properties(briar_march PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin/$<CONFIG>")
foreach(data_file rules.txt alder_ford.txt heathwatch.txt)
    foreach(build_config IN LISTS CMAKE_CONFIGURATION_TYPES)
        configure_file(data/${data_file} bin/${build_config}/data/${data_file} COPYONLY)
    endforeach()
    if(NOT CMAKE_CONFIGURATION_TYPES)
        configure_file(data/${data_file} bin/${CMAKE_BUILD_TYPE}/data/${data_file} COPYONLY)
    endif()
endforeach()

if(MSVC)
    target_compile_options(briar_march PRIVATE /W4)
else()
    target_compile_options(briar_march PRIVATE -Wall -Wextra -Wpedantic)
endif()
