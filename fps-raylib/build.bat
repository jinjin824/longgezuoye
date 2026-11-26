@echo off
chcp 65001 >nul
setlocal EnableDelayedExpansion

REM ============================================================
REM  Build script for fps-game.c  (raylib + MinGW-w64)
REM  Usage:
REM   1) Install MinGW-w64 (gcc) and add its \bin to PATH
REM   2) Download raylib Windows binary (mingw-w64 build), e.g.:
REM        raylib-5.0_win64_mingw-w64.zip
REM      extract it to  C:\raylib  (must contain include\raylib.h and lib\libraylib.a)
REM   3) Run this .bat in the same folder as fps-game.c
REM   Optional: set RAYLIB_DIR to your raylib folder before running.
REM ============================================================

if not exist "fps-game.c" (
    echo [ERROR] fps-game.c not found in current folder.
    goto :fail
)

where gcc >nul 2>nul
if errorlevel 1 (
    echo [ERROR] gcc not found. Install MinGW-w64 and add its bin folder to PATH.
    goto :fail
)

set "RAYLIB_DIR=%RAYLIB_DIR%"
if "%RAYLIB_DIR%"=="" (
    if exist "C:\raylib\include\raylib.h" set "RAYLIB_DIR=C:\raylib"
)
if "%RAYLIB_DIR%"=="" (
    if exist "%~dp0raylib\include\raylib.h" set "RAYLIB_DIR=%~dp0raylib"
)

if "%RAYLIB_DIR%"=="" (
    echo [ERROR] raylib not found.
    echo   Download raylib ^(Windows mingw-w64 binary^) and extract to C:\raylib,
    echo   or set RAYLIB_DIR to the folder containing include\ and lib\.
    goto :fail
)

echo [*] RAYLIB_DIR = %RAYLIB_DIR%

REM Prefer static libraylib.a; fall back to dynamic raylib.dll if not present.
if exist "%RAYLIB_DIR%\lib\libraylib.a" (
    echo [*] Linking static libraylib.a
    gcc fps-game.c -o fps-game.exe ^
        -I"%RAYLIB_DIR%\include" ^
        -L"%RAYLIB_DIR%\lib" ^
        -static -lraylib -lopengl32 -lgdi32 -lwinmm -lm
) else (
    echo [*] Linking dynamic raylib.dll ^(make sure the DLL is on PATH^)
    gcc fps-game.c -o fps-game.exe ^
        -I"%RAYLIB_DIR%\include" ^
        -L"%RAYLIB_DIR%\lib" ^
        -lraylib -lopengl32 -lgdi32 -lwinmm -lm
)

if errorlevel 1 (
    echo [ERROR] Compilation failed. See messages above.
    goto :fail
)

if exist "%RAYLIB_DIR%\lib\raylib.dll" (
    copy /Y "%RAYLIB_DIR%\lib\raylib.dll" . >nul
    echo [*] Copied raylib.dll next to the executable.
)

echo.
echo [OK] Built fps-game.exe
echo      Run:  fps-game.exe
echo      Optional: fps-game.exe your_gun.glb  (load a custom weapon model)
exit /b 0

:fail
echo.
echo Build aborted.
exit /b 1
