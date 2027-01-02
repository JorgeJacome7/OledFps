@echo off
rem Compila OledFps.exe (un solo ejecutable, CRT estatico, sin DLL externas).
rem Requisitos: Visual Studio Build Tools 2022 con "Desarrollo para escritorio con C++" y Windows 10/11 SDK.
setlocal
set "ROOT=%~dp0"
set "PM=%ROOT%third_party\PresentMon"
set "OUT=%ROOT%build"
if defined OUTDIR set "OUT=%OUTDIR%"
set "CU=%PM%\IntelPresentMon\CommonUtilities"
set "CU=%PM%\IntelPresentMon\CommonUtilities"
if not exist "%OUT%\obj" mkdir "%OUT%\obj"

set "VCVARS="
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul`) do set "VCVARS=%%i\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
call "%VCVARS%" >nul || (echo No se encontro vcvars64.bat & exit /b 1)

rc /nologo /fo "%OUT%\obj\app.res" "%ROOT%res\oledfps.rc" || exit /b 1
set CFLAGS=/nologo /std:c++latest /O2 /MT /EHsc /GL /DNDEBUG /utf-8 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN=0 /DNOMINMAX /W3 /I"%PM%" /I"%PM%\PresentData" /Fo"%OUT%\obj\\"
cl %CFLAGS% /MP /Fe:"%OUT%\OledFps.exe" ^
  "%OUT%\obj\app.res" ^
  "%ROOT%src\main.cpp" "%ROOT%src\config.cpp" "%ROOT%src\fps.cpp" "%ROOT%src\overlay.cpp" "%ROOT%src\pad.cpp" "%ROOT%src\saver.cpp" "%ROOT%src\gpu.cpp" "%ROOT%src\audio.cpp" "%ROOT%src\settings.cpp" "%ROOT%src\popup.cpp" "%ROOT%src\drops.cpp" ^
  "%PM%\PresentData\Debug.cpp" "%PM%\PresentData\GpuTrace.cpp" "%PM%\PresentData\InterPresentActivity.cpp" ^
  "%PM%\PresentData\NvidiaTraceConsumer.cpp" "%PM%\PresentData\PresentMonTraceConsumer.cpp" ^
  "%CU%\Hash.cpp" "%CU%\Memory.cpp" "%CU%\Qpc.cpp" "%CU%\PrecisionWaiter.cpp" "%CU%\Exception.cpp" "%CU%\str\String.cpp" "%CU%\win\Handle.cpp" ^
  "%CU%\log\GlobalPolicy.cpp" "%CU%\log\Log.cpp" "%CU%\log\ErrorCode.cpp" "%CU%\log\StackTrace.cpp" "%CU%\log\IdentificationTable.cpp" "%CU%\log\LineTable.cpp" ^
  "%CU%\win\HrError.cpp" "%CU%\win\Utilities.cpp" "%ROOT%src\log_stub.cpp" ^
  "%PM%\PresentData\TraceConsumer.cpp" "%PM%\PresentData\PresentMonTraceSession.cpp" "%PM%\PresentData\TraceLogging.cpp" ^
  /link /SUBSYSTEM:WINDOWS /LTCG /OPT:REF /OPT:ICF user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib tdh.lib hid.lib powrprof.lib uuid.lib dbghelp.lib dxgi.lib ole32.lib
if errorlevel 1 exit /b 1
echo.
echo Listo: %OUT%\OledFps.exe
