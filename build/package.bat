@echo off
rem Make the Windows package: a folder (and a zip of it) with imterm.exe, OpenConsole.exe, the licences and the shortcut maker, that runs
rem on a PC with nothing else installed.  Builds first (m.bat).  Run it from a normal prompt:   package.bat
rem The result is here, as imterm-windows\ and imterm-windows.zip.
setlocal enabledelayedexpansion
cd /d "%~dp0"

call "%~dp0m.bat"
if errorlevel 1 exit /b 1
if not exist imterm.exe (
    echo package: imterm.exe was not built
    exit /b 1
)
if not exist OpenConsole.exe (
    echo package: OpenConsole.exe is missing ^(m.bat could not fetch it^): a package without it would have no pictures or ImGui apps
    exit /b 1
)

if exist imterm-windows rmdir /s /q imterm-windows
if exist imterm-windows.zip del /q imterm-windows.zip
mkdir imterm-windows
copy /y imterm.exe imterm-windows\ >nul || exit /b 1
copy /y OpenConsole.exe imterm-windows\ >nul || exit /b 1
copy /y OpenConsole-LICENSE.txt imterm-windows\ >nul
copy /y ..\LICENSE imterm-windows\LICENSE.txt >nul
copy /y ..\third_party\imgui\LICENSE.txt imterm-windows\LICENSE-imgui.txt >nul
if exist _deps\glfw-src\LICENSE.md copy /y _deps\glfw-src\LICENSE.md imterm-windows\LICENSE-glfw.txt >nul
copy /y ..\tools\make_shortcut.ps1 imterm-windows\ >nul || exit /b 1
copy /y ..\packaging\README-WINDOWS.txt imterm-windows\README.txt >nul || exit /b 1

powershell -NoProfile -Command "Compress-Archive -Path 'imterm-windows\*' -DestinationPath 'imterm-windows.zip' -Force"
if errorlevel 1 exit /b 1
echo.
echo package: %CD%\imterm-windows\
echo package: %CD%\imterm-windows.zip
