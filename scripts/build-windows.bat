@echo off
setlocal
cd /d "%~dp0.."
set "CMAKE=cmake"
where cmake >nul 2>&1
if not errorlevel 1 goto build
rem CMake is not on PATH: use the copy bundled with Visual Studio.
set "CMAKE="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -find Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`) do set "CMAKE=%%i"
if not defined CMAKE (
  echo Install Visual Studio 2026 with the "Desktop development with C++" workload first.
  exit /b 1
)
:build
"%CMAKE%" --preset msvc
if errorlevel 1 exit /b 1
"%CMAKE%" --build --preset release --parallel
if errorlevel 1 exit /b 1
echo.
echo Build successful: build\Release\MountainFlight.exe
start "MountainFlight" "build\Release\MountainFlight.exe"
