@echo off
setlocal
title GTA RenderHook - BUILD EXE (x64)
cd /d "%~dp0"

call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul 2>&1
if errorlevel 1 ( echo VCVARS x64 FAILED & exit /b 1 )

set "PATH=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
set "CMAKE=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"

set "BUILD_OUT=D:\GAME\GTA"
set "GAME_DIR=D:\GAME\GTA San Andreas"

if not exist "build_x64\CMakeCache.txt" (
  echo Configure x64...
  "%CMAKE%" -B build_x64 -G Ninja ^
    -DCMAKE_TOOLCHAIN_FILE=C:/v/vcpkg/scripts/buildsystems/vcpkg.cmake ^
    -DVCPKG_TARGET_TRIPLET=x64-windows-static ^
    -DUSE_VULKAN_API=ON ^
    -DBUILD_32BIT_LIBS=ON ^
    -DARCH_64BIT=ON ^
    -DCMAKE_BUILD_TYPE=Release ^
    -DGTA_SA_FOLDER=%BUILD_OUT%
  if errorlevel 1 exit /b 1
)

echo Build x64...
"%CMAKE%" --build build_x64 --config Release
if errorlevel 1 exit /b 1

echo.
echo Copy exe to game...
if not exist "%BUILD_OUT%\gta_sa_render_driver.exe" (
  echo ERROR: exe not built: %BUILD_OUT%\gta_sa_render_driver.exe
  exit /b 1
)
copy /Y "%BUILD_OUT%\gta_sa_render_driver.exe" "%GAME_DIR%\gta_sa_render_driver.exe"
if errorlevel 1 (
  echo ERROR: copy failed
  exit /b 1
)

echo.
echo DONE: %GAME_DIR%\gta_sa_render_driver.exe
exit /b 0