@echo off
rem Builds build\dt_internal.dll with MSVC (Visual Studio 2022 or newer, any edition).
setlocal
call "%~dp0tools\vsenv.bat" || exit /b 1
cd /d "%~dp0"
if not exist build mkdir build
if not exist build\obj mkdir build\obj
rem the menu's translations, lang\*.json, into src\lang_data.cpp
python tools\gen_lang.py || (echo LANG FAILED & exit /b 1)
rem /Brepro: no build time in the DLL, so the same source and compiler give the same file every time
rc /nologo /i src /fo build\version.res src\version.rc || (echo BUILD FAILED & exit /b 1)
set IMGUI=third_party\imgui
set SRC=src\dllmain.cpp src\game.cpp src\build.cpp src\menu.cpp src\ui.cpp src\settings.cpp src\paths.cpp src\keys.cpp src\log.cpp ^
  src\input.cpp src\lang.cpp src\lang_data.cpp src\pack.cpp src\features\*.cpp ^
  %IMGUI%\imgui.cpp %IMGUI%\imgui_draw.cpp %IMGUI%\imgui_tables.cpp %IMGUI%\imgui_widgets.cpp ^
  %IMGUI%\backends\imgui_impl_win32.cpp %IMGUI%\backends\imgui_impl_dx12.cpp
cl /nologo /Brepro /O2 /MT /EHsc /std:c++20 /W3 /DNDEBUG /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DWIN32_LEAN_AND_MEAN /DUNICODE /D_UNICODE ^
  /I src /I %IMGUI% /I %IMGUI%\backends /Fobuild\obj\ ^
  %SRC% build\version.res /LD /Fe:build\dt_internal.dll ^
  /link /Brepro d3d12.lib dxgi.lib user32.lib d3dcompiler.lib
if errorlevel 1 (echo BUILD FAILED & exit /b 1)
echo built build\dt_internal.dll
