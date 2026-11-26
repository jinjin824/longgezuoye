cmake_minimum_required(VERSION 3.10)
project(console_fps LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(console_fps
    src/main.cpp
    src/game.cpp
    src/input.cpp
)

if(MSVC)
    target_compile_options(console_fps PRIVATE /W4)
else()
    target_compile_options(console_fps PRIVATE -Wall -Wextra)
endif()
