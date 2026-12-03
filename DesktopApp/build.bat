@echo off
setlocal
cd /d "%~dp0"

where g++ >nul 2>&1
if %errorlevel%==0 goto :gcc

where cl >nul 2>&1
if %errorlevel%==0 goto :msvc

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
  for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
)
if defined VSINSTALL (
  call "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" >nul
  goto :msvc
)

echo No C++ compiler found. Install MinGW-w64 or Visual Studio Build Tools.
exit /b 1

:gcc
windres app.rc -o app.o
if errorlevel 1 exit /b 1
g++ -std=c++17 -O2 -Wall -Wextra -DUNICODE -D_UNICODE -municode -mwindows -o DrawingRobotHost.exe main.cpp ble.cpp svg.cpp app.o -lcomctl32 -lgdiplus -lcomdlg32 -lole32 -lruntimeobject -luuid -lgdi32 -luser32
exit /b %errorlevel%

:msvc
rc /nologo /fo app.res app.rc
if errorlevel 1 exit /b 1
cl /nologo /EHsc /W4 /O2 /DUNICODE /D_UNICODE /Fe:DrawingRobotHost.exe main.cpp ble.cpp svg.cpp app.res /link /SUBSYSTEM:WINDOWS comctl32.lib gdiplus.lib comdlg32.lib ole32.lib runtimeobject.lib uuid.lib user32.lib gdi32.lib
exit /b %errorlevel%
