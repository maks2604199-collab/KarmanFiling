cmake_minimum_required(VERSION 3.20)
project(MonsterEscape VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_GAME "Build the raylib 3D client" ON)
option(ENABLE_SERVER "Build the dedicated multiplayer server" ON)

find_package(Threads REQUIRED)

if(ENABLE_SERVER)
    add_executable(me_server server/server.cpp)
    target_link_libraries(me_server PRIVATE Threads::Threads)
    if(WIN32)
        target_link_libraries(me_server PRIVATE ws2_32)
    endif()
    if(MSVC)
        target_compile_options(me_server PRIVATE /W4)
    else()
        target_compile_options(me_server PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

if(ENABLE_GAME)
    include(FetchContent)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(raylib
        GIT_REPOSITORY https://github.com/raysan5/raylib.git
        GIT_TAG 5.5
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(raylib)

    add_executable(MonsterEscape
        src/main.cpp
        src/net_client.cpp
    )
    target_include_directories(MonsterEscape PRIVATE src)
    target_link_libraries(MonsterEscape PRIVATE raylib Threads::Threads)
    if(WIN32)
        target_link_libraries(MonsterEscape PRIVATE ws2_32)
    endif()
    if(MSVC)
        target_compile_options(MonsterEscape PRIVATE /W4)
    else()
        target_compile_options(MonsterEscape PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

enable_testing()
if(ENABLE_SERVER)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME server_smoke
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/smoke_test.py $<TARGET_FILE:me_server>)
    endif()
endif()
