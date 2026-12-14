@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
if exist test.obj del test.obj
if exist test.exe del test.exe
echo compiling test.c
cl /W3 /Zp8 /Fe:test.exe test.c
if errorlevel 1 goto :err
echo BUILD TEST OK
dir test.exe
goto :eof
:err
echo BUILD TEST FAILED
endlocal
exit /b 1