cmake_minimum_required(VERSION 3.8...4.4)
project(petelib VERSION 0.1.0 LANGUAGES C)

# petelib: small C99 utility library that sits between raylib and the games.
#
# Use it from a game's CMakeLists.txt (after raylib is available):
#     add_subdirectory(../petelib ${CMAKE_BINARY_DIR}/petelib)
#     target_link_libraries(my_game PRIVATE petelib)
#
# It can also be configured on its own, in which case it locates raylib the
# same way the games do.

# --- Locate raylib (skipped when a parent project already provides it) -----
if (NOT TARGET raylib)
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
endif()

add_library(petelib STATIC
    src/petelib_behavior.c
    src/petelib_devtools.c
    src/petelib_hot_reload.c
    src/petelib_input.c
    src/petelib_math.c
    src/petelib_navigation.c
    src/petelib_net.c
    src/petelib_packet.c
    src/petelib_plugin.c
    src/petelib_random.c
    src/petelib_synth.c
    src/petelib_text.c
)

target_include_directories(petelib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# raylib is PUBLIC: petelib's header exposes raylib types (Vector2, Color).
target_link_libraries(petelib PUBLIC raylib)

# The hot reload module uses dlopen on Linux (empty elsewhere).
target_link_libraries(petelib PUBLIC ${CMAKE_DL_LIBS})

# The synthesizer uses the standard math library on Unix-like platforms.
if (NOT MSVC)
    target_link_libraries(petelib PUBLIC m)
endif()

# The net module uses Winsock on Windows (BSD sockets need nothing extra).
if (WIN32)
    target_link_libraries(petelib PUBLIC ws2_32)
endif()

set_target_properties(petelib PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
)

if (MSVC)
    target_compile_options(petelib PRIVATE /W4 /wd4996)
else()
    target_compile_options(petelib PRIVATE -Wall -Wextra -Wpedantic)
endif()

# --- Tests (off by default so games that include petelib skip them) --------
option(PETELIB_BUILD_TESTS "Build petelib's test programs" OFF)

if (PETELIB_BUILD_TESTS)
    enable_testing()

    add_executable(petelib_test_behavior tests/test_behavior.c)
    target_link_libraries(petelib_test_behavior PRIVATE petelib)
    set_target_properties(petelib_test_behavior PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
    )
    if (MSVC)
        target_compile_options(petelib_test_behavior PRIVATE /W4)
    else()
        target_compile_options(petelib_test_behavior PRIVATE
            -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME petelib_behavior COMMAND petelib_test_behavior)

    add_executable(petelib_test_plugin tests/test_plugin.c)
    target_link_libraries(petelib_test_plugin PRIVATE petelib)
    set_target_properties(petelib_test_plugin PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
    )
    if (MSVC)
        target_compile_options(petelib_test_plugin PRIVATE /W4)
    else()
        target_compile_options(petelib_test_plugin PRIVATE
            -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME petelib_plugin COMMAND petelib_test_plugin)

    add_executable(petelib_test_net tests/test_net.c)
    target_link_libraries(petelib_test_net PRIVATE petelib)
    set_target_properties(petelib_test_net PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
    )
    if (MSVC)
        target_compile_options(petelib_test_net PRIVATE /W4)
    else()
        target_compile_options(petelib_test_net PRIVATE
            -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME petelib_net COMMAND petelib_test_net)

    add_executable(petelib_test_input tests/test_input.c)
    target_link_libraries(petelib_test_input PRIVATE petelib)
    set_target_properties(petelib_test_input PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
    )
    if (MSVC)
        target_compile_options(petelib_test_input PRIVATE /W4)
    else()
        target_compile_options(petelib_test_input PRIVATE
            -Wall -Wextra -Wpedantic)
    endif()

    add_test(NAME petelib_input COMMAND petelib_test_input)
endif()
