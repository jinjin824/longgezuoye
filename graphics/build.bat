@echo off
chcp 65001 >nul
g++ -std=c++17 -O2 -Wall -Wextra main.cpp -lgdi32 -o fps_graphic.exe
if errorlevel 1 (
    echo Build failed. Please check that g++ / MinGW-w64 is installed.
) else (
    echo Build succeeded. Run fps_graphic.exe to play.
)
