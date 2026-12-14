@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64 >nul 2>&1
if errorlevel 1 ( echo VCVARS x64 FAILED & exit /b 1 )
set "PATH=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
set "CMAKE=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
"%CMAKE%" -B build_x64 -G Ninja ^
  -DCMAKE_TOOLCHAIN_FILE=C:/v/vcpkg/scripts/buildsystems/vcpkg.cmake ^
  -DVCPKG_TARGET_TRIPLET=x64-windows-static ^
  -DUSE_VULKAN_API=ON ^
  -DBUILD_32BIT_LIBS=ON ^
  -DARCH_64BIT=ON ^
  -DCMAKE_BUILD_TYPE=Release ^
  "-DGTA_SA_FOLDER=D:/GAME/GTA"
if errorlevel 1 exit /b 1
"%CMAKE%" --build build_x64 --config Release
exit /b %errorlevel%