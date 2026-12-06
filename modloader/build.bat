@echo off
rem Builds build\version.dll (the Dirt Town Mod Loader) with MSVC.
setlocal
call "%~dp0..\tools\vsenv.bat" || exit /b 1
cd /d "%~dp0"
if not exist build mkdir build
cl /nologo /O2 /MT /EHsc /std:c++20 /W3 /DNDEBUG /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DWIN32_LEAN_AND_MEAN /DUNICODE /D_UNICODE ^
  /Fobuild\ src\loader.cpp /LD /Fe:build\version.dll /link /DEF:src\version.def user32.lib
if errorlevel 1 (echo BUILD FAILED & exit /b 1)
echo built build\version.dll
