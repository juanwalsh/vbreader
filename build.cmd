@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul

set "WDKROOT=C:\Program Files (x86)\Windows Kits\10"
set "WDKVER=10.0.26100.0"
if not exist "%WDKROOT%\Include\%WDKVER%\km\ntddk.h" set "WDKVER=10.0.18362.0"

set "INCLUDE=%WDKROOT%\Include\%WDKVER%\km;%WDKROOT%\Include\%WDKVER%\shared;%INCLUDE%"
set "LIB=%WDKROOT%\Lib\%WDKVER%\km\x64;%LIB%"

cd /d "%~dp0"
if exist vbreader.obj del vbreader.obj
if exist vbreader.sys del vbreader.sys

echo [1/2] compiling vbreader.c (WDK %WDKVER%)
cl /c /kernel /D _AMD64_ /W3 /Zp8 /Gy /Fo:vbreader.obj vbreader.c
if errorlevel 1 goto :err

echo [2/2] linking vbreader.sys
link /OUT:vbreader.sys /DRIVER /SUBSYSTEM:NATIVE /ENTRY:DriverEntry /NODEFAULTLIB vbreader.obj ntoskrnl.lib hal.lib bufferoverflowk.lib
if errorlevel 1 goto :err

echo BUILD OK
dir vbreader.sys
goto :eof

:err
echo BUILD FAILED
endlocal
exit /b 1