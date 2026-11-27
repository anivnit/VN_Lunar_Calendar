@echo off
setlocal EnableExtensions
Title VN_LunarCalendar.exe Compiler
cd /d "%~dp0"

set "RUN_TEST=0"
if /i "%~1"=="test" set "RUN_TEST=1"

if "%RUN_TEST%"=="0" taskkill /im "VN_LunarCalendar.exe" /f >nul 2>nul
if not exist build mkdir build

rem ---- 1. Try MSYS2 / MinGW-w64 (g++ + windres) ----
set "G="
if defined GXX if exist "%GXX%" set "G=%GXX%"
if not defined G if exist "C:\msys64\ucrt64\bin\g++.exe" set "G=C:\msys64\ucrt64\bin\g++.exe"
if not defined G if exist "C:\msys64\mingw64\bin\g++.exe" set "G=C:\msys64\mingw64\bin\g++.exe"
if not defined G if exist "C:\msys64\clang64\bin\g++.exe" set "G=C:\msys64\clang64\bin\g++.exe"
if not defined G for /f "delims=" %%A in ('where g++ 2^>nul') do if not defined G set "G=%%A"

if defined G goto :build_mingw

rem ---- 2. Fallback to Visual Studio (MSVC cl + rc) ----
set "VCVARS="
where cl >nul 2>nul
if not errorlevel 1 goto :build_msvc_ready

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
  for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    if exist "%%I\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%%I\VC\Auxiliary\Build\vcvars64.bat"
  )
)

if defined VCVARS (
  echo Using Visual Studio MSVC ^(%VCVARS%^)
  call "%VCVARS%" >nul
  goto :build_msvc_ready
)

echo ERROR: No C++ compiler found.
echo Install either:
echo   - MSYS2 MinGW-w64: pacman -S mingw-w64-ucrt-x86_64-gcc
echo   - Visual Studio 2022 ^(Desktop development with C++^)
exit /b 1

:build_mingw
for %%I in ("%G%") do set "PATH=%%~dpI;%PATH%"
echo Using %G%

if "%RUN_TEST%"=="1" (
  "%G%" -std=c++17 -O2 -Wall -Wextra -Isrc -finput-charset=UTF-8 -o build\test_mvc.exe tests\test_mvc.cpp > build_error.log 2>&1
  if errorlevel 1 (
    echo TEST BUILD FAILED:
    type build_error.log
    exit /b 1
  )
  del build_error.log >nul 2>&1
  build\test_mvc.exe
  exit /b %errorlevel%
)

for %%I in ("%G%") do set "WR=%%~dpIwindres.exe"
if not exist "%WR%" (
  echo ERROR: windres.exe not found next to g++ ^(needed for icon and version info^).
  exit /b 1
)
"%WR%" -c 65001 -I resources -O coff -i resources\resource.rc -o build\resource.o > build_error.log 2>&1
if errorlevel 1 (
  echo RESOURCE BUILD FAILED. See build_error.log:
  type build_error.log
  exit /b 1
)

"%G%" -std=c++17 -Os -s -Wall -Wextra -fno-exceptions -fno-rtti -fno-asynchronous-unwind-tables -fno-unwind-tables ^
  -ffunction-sections -fdata-sections -Wl,--gc-sections -Wl,--nxcompat -Wl,--dynamicbase -Wl,--high-entropy-va -mwindows -municode ^
  -static-libgcc -static-libstdc++ -finput-charset=UTF-8 -Isrc ^
  -o VN_LunarCalendar.exe src\main.cpp build\resource.o -luser32 -lgdi32 -lshell32 -ladvapi32 > build_error.log 2>&1
if errorlevel 1 (
  echo BUILD FAILED. See build_error.log:
  type build_error.log
  exit /b 1
)
del build_error.log >nul 2>&1
for %%F in (VN_LunarCalendar.exe) do echo BUILD OK: %%F ^(%%~zF bytes^)
exit /b 0

:build_msvc_ready
if "%RUN_TEST%"=="1" (
  cl /nologo /std:c++17 /utf-8 /O2 /W4 /Isrc /Fobuild\ /Febuild\test_mvc.exe tests\test_mvc.cpp > build_error.log 2>&1
  if errorlevel 1 (
    echo TEST BUILD FAILED:
    type build_error.log
    exit /b 1
  )
  del build_error.log >nul 2>&1
  build\test_mvc.exe
  exit /b %errorlevel%
)

rc /nologo /c 65001 /i resources /fo build\resource.res resources\resource.rc > build_error.log 2>&1
if errorlevel 1 (
  echo RESOURCE BUILD FAILED. See build_error.log:
  type build_error.log
  exit /b 1
)

cl /nologo /std:c++17 /utf-8 /O1 /MT /GR- /EHs-c- /W4 /Isrc /Fobuild\ /FeVN_LunarCalendar.exe ^
  src\main.cpp build\resource.res user32.lib gdi32.lib shell32.lib advapi32.lib ^
  /link /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /MANIFEST:NO > build_error.log 2>&1
if errorlevel 1 (
  echo BUILD FAILED. See build_error.log:
  type build_error.log
  exit /b 1
)
del build_error.log >nul 2>&1
for %%F in (VN_LunarCalendar.exe) do echo BUILD OK: %%F ^(%%~zF bytes^)
exit /b 0
