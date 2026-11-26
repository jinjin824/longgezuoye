cmake_minimum_required(VERSION 3.10)
project(fps_graphic LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(fps_graphic WIN32 main.cpp)
target_link_libraries(fps_graphic PRIVATE gdi32)

if(MSVC)
    target_compile_options(fps_graphic PRIVATE /W4)
else()
    target_compile_options(fps_graphic PRIVATE -Wall -Wextra)
endif()
