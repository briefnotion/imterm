# OpenConsole.exe (not stored here)

On Windows, imterm runs each console on Windows Terminal's `OpenConsole.exe`: the built-in pseudo console drops the strings that carry the
ImGui layer, Sixel and ReGIS (see `tools/conpty_probe.cpp`), and OpenConsole passes them on.

`build\m.bat` fetches it, when it is not already beside `imterm.exe`, from Microsoft's own package
**Microsoft.Windows.Console.ConPTY 1.25.261109001** (<https://www.nuget.org/packages/Microsoft.Windows.Console.ConPTY/>), checks the
package's SHA-256, and puts `OpenConsole.exe` and `OpenConsole-LICENSE.txt` next to `imterm.exe`.  The binary is Microsoft's, MIT licensed
(copyright Microsoft Corporation; `LICENSE` here is a copy of <https://github.com/microsoft/terminal>'s), and is not part of imterm's source.
Keep `OpenConsole-LICENSE.txt` with it if imterm.exe is handed on.  To use another one: set `IMTERM_OPENCONSOLE` to its path.
