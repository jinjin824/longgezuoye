@echo off
chcp 65001 >nul
g++ -std=c++17 -O2 -Wall -Wextra src\main.cpp src\game.cpp src\input.cpp -o console_fps.exe
if errorlevel 1 (
    echo Build failed. Please check that g++ is installed and in PATH.
) else (
    echo Build succeeded. Run: console_fps.exe
)
