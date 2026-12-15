@echo off
setlocal
set "VS_BAT="
if exist "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VS_BAT=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VS_BAT if exist "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" set "VS_BAT=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not defined VS_BAT if exist "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" set "VS_BAT=C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
if not defined VS_BAT (
    echo Failed to locate Visual Studio 2022 vcvars64.bat
    exit /b 1
)
call "%VS_BAT%" >nul 2>&1
if errorlevel 1 (
    echo Failed to initialize VS2022 x64 environment
    exit /b 1
)

cd /d "%~dp0"
set IMGUI=third_party\imgui-1.92.9-docking
set CFG=/I%IMGUI% /DIMGUI_USER_CONFIG="\"../../sdk/imconfig_game.h\""

if not exist build\imgui mkdir build\imgui
if not exist mod mkdir mod

echo Compiling Dear ImGui 1.92.9-docking...
cl /nologo /O2 /MT /EHa /std:c++20 /DNDEBUG /W1 %CFG% /c /Fobuild\imgui\ ^
    %IMGUI%\imgui.cpp %IMGUI%\imgui_draw.cpp %IMGUI%\imgui_tables.cpp %IMGUI%\imgui_widgets.cpp
if errorlevel 1 exit /b 1

echo Compiling hauler_fill.dll...
cl /nologo /O2 /MT /EHa /std:c++20 /DNDEBUG /W4 /WX /Isdk %CFG% ^
    src\hauler_fill.cpp build\imgui\*.obj ^
    /Fobuild\ /LD /Fe:mod\hauler_fill.dll /link user32.lib
if errorlevel 1 exit /b 1

echo Built mod\hauler_fill.dll successfully!
