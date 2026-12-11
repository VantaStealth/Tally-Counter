@echo off
setlocal
cd /d "%~dp0"

if not exist build mkdir build

echo [1/2] Compiling resources...
windres src\resource.rc -O coff -o build\resource.res
if errorlevel 1 exit /b 1

echo [2/2] Compiling TallyCounter.exe...
g++ -std=c++17 -O2 -Wall -Wextra -mwindows -municode ^
    src\main.cpp ^
    src\main_window.cpp ^
    src\floating_ball.cpp ^
    src\state.cpp ^
    src\git_sync.cpp ^
    src\sound.cpp ^
    build\resource.res ^
    -o build\TallyCounter.exe ^
    -lgdiplus -ldwmapi -lcomctl32 -lcomdlg32 -lshell32 -lshlwapi -lwinmm -lole32 -luuid -luser32 -lgdi32 ^
    -static -static-libgcc -static-libstdc++

if errorlevel 1 exit /b 1

echo Build succeeded: windows\build\TallyCounter.exe
