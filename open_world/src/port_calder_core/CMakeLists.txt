cmake_minimum_required(VERSION 3.10...4.4)
project(port_calder_core)

#------ target ------
add_library(port_calder_core INTERFACE)

target_include_directories(port_calder_core INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(port_calder_core INTERFACE raylib)
