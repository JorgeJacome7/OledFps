@echo off
setlocal
set "ROOT=%~dp0.."
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist "%ROOT%\build" mkdir "%ROOT%\build"
cl /nologo /O2 /MT /EHsc /DUNICODE /D_UNICODE "%~dp0present_load.cpp" /Fo"%ROOT%\build\obj\\" /Fe:"%ROOT%\build\present_load.exe" /link /SUBSYSTEM:WINDOWS shell32.lib
