@echo off
rem Builds build\preview.exe: the trainer's menu drawn off screen into build\preview\*.bmp (no game needed).
setlocal
call "%~dp0vsenv.bat" || exit /b 1
cd /d "%~dp0.."
if not exist build mkdir build
if not exist build\pobj mkdir build\pobj
set IMGUI=third_party\imgui
set SRC=tools\preview.cpp src\game.cpp src\build.cpp src\menu.cpp src\ui.cpp src\settings.cpp src\paths.cpp src\keys.cpp src\log.cpp ^
  src\input.cpp src\lang.cpp src\lang_data.cpp src\pack.cpp src\features\*.cpp ^
  %IMGUI%\imgui.cpp %IMGUI%\imgui_draw.cpp %IMGUI%\imgui_tables.cpp %IMGUI%\imgui_widgets.cpp ^
  %IMGUI%\backends\imgui_impl_win32.cpp %IMGUI%\backends\imgui_impl_dx11.cpp
cl /nologo /O2 /MT /EHsc /std:c++20 /W3 /DDT_PREVIEW /DNDEBUG /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DWIN32_LEAN_AND_MEAN /DUNICODE /D_UNICODE ^
  /I src /I %IMGUI% /I %IMGUI%\backends /Fobuild\pobj\ ^
  %SRC% /Fe:build\preview.exe ^
  /link d3d11.lib user32.lib d3dcompiler.lib
if errorlevel 1 (echo PREVIEW BUILD FAILED & exit /b 1)
echo built build\preview.exe
