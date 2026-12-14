@echo off
setlocal enabledelayedexpansion

rem ---------------------------------------------------------------------------
rem  crazy - build script
rem  Usage:  build.bat [Release|Debug] [build-dir] [extra cmake args]
rem  Example: build.bat Release build
rem ---------------------------------------------------------------------------

set "CFG=%~1"
if "%CFG%"=="" set "CFG=Release"
set "BUILD_DIR=%~2"
if "%BUILD_DIR%"=="" set "BUILD_DIR=build"
set "EXTRA=%~3"

set "VCVARS="
for %%E in (Community Professional Enterprise BuildTools) do (
  if not defined VCVARS (
    if exist "%ProgramFiles%\Microsoft Visual Studio\18\%%E\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\18\%%E\VC\Auxiliary\Build\vcvars64.bat"
  )
  if not defined VCVARS (
    if exist "%ProgramFiles%\Microsoft Visual Studio\17\%%E\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\17\%%E\VC\Auxiliary\Build\vcvars64.bat"
  )
  if not defined VCVARS (
    if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\18\%%E\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\18\%%E\VC\Auxiliary\Build\vcvars64.bat"
  )
  if not defined VCVARS (
    if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\17\%%E\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles(x86)%\Microsoft Visual Studio\17\%%E\VC\Auxiliary\Build\vcvars64.bat"
  )
)

if not defined VCVARS (
  echo [crazy] Could not find vcvars64.bat. Install Visual Studio 2022/2026 with the
  echo         "Desktop development with C++" workload, then run this script again.
  exit /b 1
)

echo [crazy] Using %VCVARS%
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1

cmake -S "%~dp0." -B "%BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=%CFG% %EXTRA%
if errorlevel 1 exit /b 1

cmake --build "%BUILD_DIR%" --config %CFG%
if errorlevel 1 exit /b 1

echo.
echo [crazy] Build finished: %BUILD_DIR%\crazy.exe
endlocal
