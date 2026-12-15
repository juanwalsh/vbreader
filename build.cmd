@echo off
setlocal

:: --- locate vcvars64.bat (BuildTools local / Enterprise-Professional-Community on CI) ---
set "VCVARS="
if not defined VCVARS if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if defined VCVARS goto :vcvars_ok
echo [error] vcvars64.bat not found
exit /b 1
:vcvars_ok
call "%VCVARS%" >nul

:: --- locate WDK: newest version folder that has km\ntddk.h ---
set "WDKROOT=C:\Program Files (x86)\Windows Kits\10"
set "WDKVER="
for /f "delims=" %%V in ('dir /b /ad /o-n "%WDKROOT%\Include" 2^>nul') do (
    if exist "%WDKROOT%\Include\%%V\km\ntddk.h" if not defined WDKVER set "WDKVER=%%V"
)
if defined WDKVER goto :wdk_ok
echo [error] WDK not found under "%WDKROOT%"
exit /b 1
:wdk_ok

set "INCLUDE=%WDKROOT%\Include\%WDKVER%\km;%WDKROOT%\Include\%WDKVER%\shared;%INCLUDE%"
set "LIB=%WDKROOT%\Lib\%WDKVER%\km\x64;%LIB%"

cd /d "%~dp0"
if exist vbreader.obj del vbreader.obj
if exist vbreader.res del vbreader.res
if exist vbreader.sys del vbreader.sys

echo [1/3] compiling vbreader.c (WDK %WDKVER%)
cl /c /kernel /D _AMD64_ /W3 /Zp8 /Gy /Fo:vbreader.obj vbreader.c
if errorlevel 1 goto :err

echo [2/3] compiling version resource
rc /nologo /fo vbreader.res vbreader.rc
if errorlevel 1 goto :err

echo [3/3] linking vbreader.sys
link /OUT:vbreader.sys /DRIVER /SUBSYSTEM:NATIVE /ENTRY:DriverEntry /NODEFAULTLIB vbreader.obj vbreader.res ntoskrnl.lib hal.lib bufferoverflowk.lib
if errorlevel 1 goto :err

echo BUILD OK
dir vbreader.sys
goto :eof

:err
echo BUILD FAILED
endlocal
exit /b 1