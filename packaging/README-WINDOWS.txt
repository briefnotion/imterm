imterm for Windows
==================

imterm is a terminal: PowerShell (or cmd, or any program) in a window with its own look, several consoles side by side, and it can draw
ImGui apps that run on another machine (Linux, over ssh) inside its window.

Run it
------
  Double-click imterm.exe.  You get a PowerShell console.  (Needs Windows 10 version 1809 or later.)
  Keep OpenConsole.exe in the same folder as imterm.exe: it is what lets pictures and the ImGui apps through.  Without it imterm is a
  plain text terminal.  It is Microsoft's, from Windows Terminal (MIT licence, see OpenConsole-LICENSE.txt).

A desktop icon for a Linux ImGui app
------------------------------------
  The app runs on the Linux machine and is drawn here.  It must be built with imterm's app library (imterm_remote), as tools/imgui_demo
  is.  You need ssh working from this PC (Settings > Apps > Optional features > OpenSSH Client), ideally with a key.  In PowerShell, in
  this folder:

    .\make_shortcut.ps1 -Name "Demo on Linux" -SshTarget you@linuxbox -Remote "~/source/imterm/tools/imgui_demo"

  If PowerShell refuses to run the script:  powershell -ExecutionPolicy Bypass -File .\make_shortcut.ps1 -Name ... (same arguments)

  A shortcut for a Linux shell:     .\make_shortcut.ps1 -Name "Linux" -SshTarget you@linuxbox
  A shortcut for a program here:    .\make_shortcut.ps1 -Name "PowerShell 7" -CommandLine "pwsh.exe -NoLogo"

  The same thing by hand, in any shortcut or prompt:
    imterm.exe --hold --title "Demo on Linux" ssh -t you@linuxbox "~/source/imterm/tools/imgui_demo"
  The window closes when the program ends; with --hold it stays, with what was said, if the program ends with an error.

The long press menu is drawn where your hand does not cover it:
    imterm.exe --right-handed (the default) | --left-handed | --both-handed (upper half only) | --no-touch (no long press menu)

Sixel pictures (img2sixel, chafa and the like) are shown.  imterm.exe --no-sixel turns them off.

Where things are
----------------
  %LOCALAPPDATA%\imterm\imterm.log      what imterm printed (which OpenConsole it uses; any error)
  %APPDATA%\imterm\radial_menu.json     the radial menu
  IMTERM_OPENCONSOLE                    (environment) the path of another OpenConsole.exe, or "system" for the one built into Windows
  SHELL                                 (environment) the program a console runs, if not PowerShell

Licences: LICENSE.txt (imterm, GPL-3), LICENSE-imgui.txt (Dear ImGui, MIT), LICENSE-glfw.txt (GLFW, zlib), OpenConsole-LICENSE.txt.
Source: https://github.com/briefnotion/imterm
