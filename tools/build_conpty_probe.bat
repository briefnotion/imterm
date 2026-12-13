@echo off
rem Builds tools\conpty_probe.exe (Windows only).  Run it from a Developer prompt for Visual Studio (so that cl is on the PATH),
rem in the imterm folder:   tools\build_conpty_probe.bat
cl /nologo /std:c++17 /EHsc /utf-8 /W3 /Fe:conpty_probe.exe /Fo:conpty_probe.obj tools\conpty_probe.cpp
