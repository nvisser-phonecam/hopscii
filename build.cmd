@echo off
rem Builds hopscii.exe and installs it in %USERPROFILE%\.local\bin.
rem Pass another folder as the first argument to install it elsewhere.
setlocal
set "DEST=%~1"
if not defined DEST set "DEST=%USERPROFILE%\.local\bin"
if not exist "%DEST%" mkdir "%DEST%"
gcc -O3 -march=x86-64-v3 -ffast-math -static -s -Wall -Wextra -o "%DEST%\hopscii.exe" "%~dp0hopscii.c" -lwinmm
