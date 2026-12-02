cmake_minimum_required(VERSION 3.16)
project(raylib_ui_demos LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(RAYLIB_PREBUILT_ROOT "" CACHE PATH "Optional raylib 5.5 shared SDK root (Linux)")
if(RAYLIB_PREBUILT_ROOT)
    find_path(raylib_include raylib.h PATHS "${RAYLIB_PREBUILT_ROOT}/include" NO_DEFAULT_PATH)
    find_file(raylib_library libraylib.so PATHS "${RAYLIB_PREBUILT_ROOT}/lib" NO_DEFAULT_PATH)
    if(NOT raylib_include OR NOT raylib_library)
        message(FATAL_ERROR "RAYLIB_PREBUILT_ROOT must contain include/raylib.h and lib/libraylib.so")
    endif()
    add_library(raylib SHARED IMPORTED)
    set_target_properties(raylib PROPERTIES
        IMPORTED_LOCATION "${raylib_library}"
        INTERFACE_INCLUDE_DIRECTORIES "${raylib_include}")
else()
    include(FetchContent)
    set(BUILD_EXAMPLES OFF CACHE BOOL "Build raylib examples")
    FetchContent_Declare(raylib
        GIT_REPOSITORY https://github.com/raysan5/raylib.git
        GIT_TAG 5.5
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(raylib)
endif()

function(enable_demo_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

add_library(demo_ui STATIC shared/demo_ui.c)
target_include_directories(demo_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/shared")
target_link_libraries(demo_ui PUBLIC raylib)
if(UNIX)
    target_link_libraries(demo_ui PUBLIC m)
endif()
enable_demo_warnings(demo_ui)

add_executable(cyber_terminal_ui terminal/main.c)
target_link_libraries(cyber_terminal_ui PRIVATE demo_ui)
enable_demo_warnings(cyber_terminal_ui)

add_executable(cozy_terminal_ui cozy/main.c)
target_link_libraries(cozy_terminal_ui PRIVATE demo_ui)
enable_demo_warnings(cozy_terminal_ui)

include(CTest)
if(BUILD_TESTING)
    # UI drawing is captured by test doubles, so these checks need no display.
    add_executable(demo_ui_tests tests/test_demo_ui.c shared/demo_ui.c)
    target_include_directories(demo_ui_tests PRIVATE shared "$<TARGET_PROPERTY:raylib,INTERFACE_INCLUDE_DIRECTORIES>")
    if(UNIX)
        target_link_libraries(demo_ui_tests PRIVATE m)
    endif()
    enable_demo_warnings(demo_ui_tests)
    add_test(NAME demo_ui_helpers COMMAND demo_ui_tests)
endif()
