cmake_minimum_required(VERSION 3.15)

if(NOT DEFINED CMAKE_C_COMPILER)
    set(CMAKE_C_COMPILER "zig;cc")
    set(CMAKE_CXX_COMPILER "zig;c++")
endif()

project(momentumC C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)


set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(deps/raylib EXCLUDE_FROM_ALL)

set(BOX2D_SAMPLES OFF CACHE BOOL "" FORCE)
set(BOX2D_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(BOX2D_UNIT_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(deps/box2d EXCLUDE_FROM_ALL)

# 1. Выделенный сервер
add_executable(server
    src/server_main.c
    src/net.c
    src/sim.c
)
target_include_directories(server PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(server PRIVATE box2d m)

# 2. Клиент (теперь со своей физической симуляцией Box2D)
add_executable(client
    src/client_main.c
    src/net.c
    src/sim.c
    src/editor.c
    src/render.c
)
target_include_directories(client PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(client PRIVATE raylib box2d m)

