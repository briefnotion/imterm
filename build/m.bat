@echo off
rem Build (or rebuild) imterm on Windows, with Visual C++ (Visual Studio 2019 or later, "Desktop development
rem with C++", which brings CMake and Ninja too).  The Windows counterpart of ./m.  Run it from a normal prompt:
rem   m.bat          build imterm (configures first if needed)
rem   m.bat clean    remove what was built (this script stays)
rem The program ends up here as imterm.exe.  It needs Windows 10 1809 or later.  GLFW is fetched by cmake (git needed) unless
rem one is installed.  For pictures and the ImGui layer it uses Windows Terminal's OpenConsole.exe (see source/terminal_win.inc).
setlocal enabledelayedexpansion
cd /d "%~dp0"

if /i "%~1"=="clean" (
    for /d %%d in (*) do rmdir /s /q "%%d"
    for %%f in (*) do if /i not "%%f"=="m" if /i not "%%f"=="m.bat" if /i not "%%f"=="install" del /q "%%f"
    echo cleaned
    exit /b 0
)

if not exist ..\third_party\imgui\imgui.h (
    git -C .. submodule update --init --depth 1
    if not exist ..\third_party\imgui\imgui.h (
        echo m: ..\third_party\imgui is missing ^(clone with: git clone --recursive https://github.com/briefnotion/imterm.git^)
        exit /b 1
    )
)

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
where cl >nul 2>nul
if errorlevel 1 (
    if not exist "%VSWHERE%" (
        echo m: Visual C++ not found. Install Visual Studio with "Desktop development with C++",
        echo    or run this from an "x64 Native Tools Command Prompt".
        exit /b 1
    )
    for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
)
if defined VSDIR call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
where cl >nul 2>nul
if errorlevel 1 (
    echo m: could not set up the Visual C++ compiler
    exit /b 1
)
where cmake >nul 2>nul
if errorlevel 1 (
    echo m: cmake not found ^(it comes with Visual Studio's "C++ CMake tools for Windows"^)
    exit /b 1
)

rem Visual C++, whatever CC and CXX say (they may name another compiler)
set "CC=cl"
set "CXX=cl"
if not exist CMakeCache.txt (
    where ninja >nul 2>nul
    if errorlevel 1 (cmake -S ..\source -B . -DCMAKE_BUILD_TYPE=Release) else (cmake -S ..\source -B . -G Ninja -DCMAKE_BUILD_TYPE=Release)
    if errorlevel 1 (
        if exist CMakeCache.txt del CMakeCache.txt
        exit /b 1
    )
)

rem Windows will not replace a program that is running: take the old one away first, so a running imterm is noticed here (and a
rem failed build can never leave an old imterm.exe to be taken for the new one).
if exist imterm.exe del /q imterm.exe 2>nul
if exist imterm.exe (
    echo m: imterm.exe is still running ^(or locked^): close it, then run m.bat again
    exit /b 1
)

cmake --build . --config Release --target imterm || exit /b 1
if not exist imterm.exe (
    echo m: the build did not make imterm.exe
    exit /b 1
)

rem Windows Terminal's OpenConsole.exe, beside imterm.exe: the pseudo console that lets the ImGui layer and pictures through (the one Windows
rem has built in drops them).  Microsoft's own package, fetched once and checked; imterm still works as a text terminal without it.
set "OC_VERSION=1.25.261109001"
set "OC_SHA256=3d77f535df848e44225c2a8912ac844fecb23f3057732b639f3034b587496f09"
if not exist OpenConsole.exe (
    echo m: fetching OpenConsole.exe ^(Microsoft.Windows.Console.ConPTY %OC_VERSION%^)
    if exist openconsole_pkg rmdir /s /q openconsole_pkg
    mkdir openconsole_pkg
    curl.exe -sSL -f -m 120 -o openconsole_pkg\pkg.zip "https://api.nuget.org/v3-flatcontainer/microsoft.windows.console.conpty/%OC_VERSION%/microsoft.windows.console.conpty.%OC_VERSION%.nupkg"
    set "OC_GOT="
    for /f "skip=1 tokens=*" %%h in ('certutil -hashfile openconsole_pkg\pkg.zip SHA256 2^>nul') do if not defined OC_GOT set "OC_GOT=%%h"
    if /i "!OC_GOT: =!"=="%OC_SHA256%" (
        tar.exe -xf openconsole_pkg\pkg.zip -C openconsole_pkg build/native/runtimes/x64/OpenConsole.exe
        if exist openconsole_pkg\build\native\runtimes\x64\OpenConsole.exe (
            copy /y openconsole_pkg\build\native\runtimes\x64\OpenConsole.exe OpenConsole.exe >nul
            copy /y ..\third_party\openconsole\LICENSE OpenConsole-LICENSE.txt >nul
        )
    ) else (
        echo m: the OpenConsole package did not download or its checksum is wrong ^(got "!OC_GOT!"^)
    )
    rmdir /s /q openconsole_pkg 2>nul
    if not exist OpenConsole.exe echo m: no OpenConsole.exe: imterm will work as a text terminal, without the ImGui layer or pictures
)

echo.
echo built: %CD%\imterm.exe
if exist OpenConsole.exe (echo with:  %CD%\OpenConsole.exe) else (echo without OpenConsole.exe: see third_party\openconsole\README.md)
