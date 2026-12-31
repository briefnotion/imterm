# imterm

**Version 1.4.0.**  It runs and is in daily use, on Linux and on Windows.  It is still young, so expect some rough edges and missing features (see *Not done yet*).

A terminal emulator drawn with [Dear ImGui](https://github.com/ocornut/imgui).  One window, up to nine terminals side by side, made for a small
touch screen and usable with a mouse and keyboard.

- A real terminal: bash (or `$SHELL`) on a pty, a VT/xterm-style parser and screen (from [vtmux](https://github.com/briefnotion/vtmux)),
  UTF-8, wide characters, 256-color and 24-bit color, the alternate screen, scrollback (mouse wheel, `Shift+PageUp`...), a resizable window.
- **ReGIS vector graphics** (as the VT340 had): programs such as [vtweather](https://github.com/briefnotion/vtweather) and
  [vtshow](https://github.com/briefnotion/vtshow) draw maps and scenes with lines, in the window, over the text.
- **Sixel pictures:** `img2sixel`, `chafa`, `vtview`, vtmux and the like draw images in the window, in the text (see "Sixel pictures").
- **An ImGui layer:** an ImGui app run in a console is drawn inside it (and in a window of its own anywhere else); see "The ImGui layer".
- **Color:** the cells' own colors, bold, italic, underline and the rest.  **Corpo mode** shows only white, a theme color and black.
- **Several consoles**, made, closed and flipped through by swiping.  `Alt+Left` and `Alt+Right` slide from one to the next, as in vtmux.
- It started as the console of **rasfled2**, taken out on its own, and went back into rasfled as its console.
  This is **generation 3**: vtmux's parser and screen, inside rasfled's widget structure.

## Download and install

No compiling: take the files from the [Releases](https://github.com/briefnotion/imterm/releases) page (built by GitHub from this repository, see
`.github/workflows/release.yml`).

- **Windows 10 (1809) or later:** `imterm-<version>-windows-setup.exe` installs it for you alone (no administrator), with a Start menu entry
  and, if you tick it, a desktop icon; Windows will say "unknown publisher" because the installer is not signed (More info, Run anyway).
  `imterm-<version>-windows-portable.zip` is the same folder to unzip anywhere.  See *Windows* below.
- **Debian / Ubuntu 24.04 or later:** `sudo apt install ./imterm_<version>_amd64.deb` (it brings the libraries and the DejaVu font it needs;
  imterm then shows in the app menu).  `packaging/make_deb.sh` makes it from a build.
- **Other Linux:** build it (next section).

## Quick start

Linux, a C++20 compiler, CMake, GLFW and OpenGL development files:

    sudo apt install g++ cmake libglfw3-dev libgl-dev      # Debian / Ubuntu
    git clone --recursive https://github.com/briefnotion/imterm.git
    cd imterm/build
    ./m                    # build  (./m test: build and run the tests, ./m clean: remove what was built)
    ./imterm
    ./install              # optional: copy it to ~/.local/bin  (./install --system, ./install DIR, ./install --remove); also installs missing fonts

(Cloned without `--recursive`?  `./m` fetches the Dear ImGui submodule itself.)

The console font is DejaVu Sans Mono (bold and oblique too), with Noto Sans Symbols 2 and Noto Sans CJK (half-width
katakana only) merged in, taken from `/usr/share/fonts/truetype/dejavu`, `.../truetype/noto` and `/usr/share/fonts/opentype/noto`
(`./install` in `build/` installs any that are missing; `./install --fonts` does only that, `--no-fonts` leaves them out).  Missing
fonts are skipped; at least DejaVu Sans Mono is
needed for a good result, or ImGui's own font is used.

Environment: `IMTERM_CORPO=red` (or another color) starts in corpo mode (or add the Corpo item to the long-press menu, below).  `IMTERM_PLATFORM=wayland` uses GLFW's Wayland backend (by default imterm asks for X11 /
XWayland: GLFW 3.4's Wayland backend crashes in `glfwTerminate` when the window closes).  `IMTERM_EXIT_AFTER_FRAMES=N` closes the window
after N frames (for tests).

## Using it

There are no buttons on the screen.  A finger arrives as the left mouse button, so everything below works with either.

| To | Touch or mouse | Keyboard |
|---|---|---|
| Go to the next console | swipe left | `Alt+Right` |
| Go to the one before | swipe right | `Alt+Left` |
| New console | swipe down, then **OK** | |
| Close the one on the screen | swipe up, then **OK** | `exit` (not asked about) |
| The radial menu | hold still half a second, move onto an item, let go; an item with a **>** opens its own ring, for taps | |
| Add or change a menu item | the **+** in a ring: **Command**, **Internal** or **Edit** | |
| Select | drag; double tap a word; triple tap a line | |
| Copy again | **Copy** in the menu | `Ctrl+Shift+C`, `Ctrl+Insert` |
| Paste | **Paste** in the menu; middle button | `Ctrl+Shift+V`, `Shift+Insert` |
| Look back | mouse wheel; drag above the text while selecting | `Shift+PageUp`, `PageDown`, `Home`, `End` |

**Consoles** sit side by side in a row, and the row goes round from either end.  Moving takes a second (a longer way up to two), fast
at first and slowing to a stop; only the one or two in view are drawn, each in its own bordered panel, and keys typed meanwhile go to the
one being moved to.  A new console pushes the old one off to the left and comes down from the top, just to its right.  A closed one (or
one whose shell exits) goes up off the top and its neighbour comes in.  The only console cannot be closed with a swipe; when its shell
exits, the window closes.  Nine at most.  Because imterm takes `Alt+Left` and `Alt+Right`, programs do not get them (`Ctrl+Left` and
`Ctrl+Right` still move by words in bash).

**Making and closing** by hand is asked about first, **OK** or **Cancel** (`Enter` or `Esc`).  Closing ends whatever is running in the
console.

**The radial menu** is yours to arrange.  Hold still half a second and a ring comes up round the finger; move onto an item and let go,
and it is done.  The more items in a ring, the bigger it is.  An item that has items of its own opens them on a ring further out when
you let go on it, and from then on the menu waits for taps (the finger is up already): tap an item, tap the middle to go back a ring
(from the first ring, to put the menu away), or tap away from it.  The last item in every ring is a **+**: **Command** and **Internal**
make an item in that ring, **Edit** lists everything with Edit, Up, Down and Delete (Delete asks once more) and a **+ Command** and
**+ Internal** at the end of each list.  The forms take the keyboard, and the screen behind them is darkened.  At most 16 items in a
ring, and three rings deep.

**Which hand.**  The hand that holds the press covers what is under and beside it, so the ring leaves that part empty: **`--right-handed`**
(the default) leaves the lower right, **`--left-handed`** the lower left, **`--both-handed`** the whole lower half (the ring is then a half
ring over the finger, and can be pressed at the bottom edge of the window).  The items spread over the rest, and the rings of a deeper level
are kept out of the hand's part too.  **`--no-touch`** has no long press menu at all: a long press is only a press held (the swipes are as
they were).  Give one hand at most (two different ones are refused).

There are two kinds of item.  An **internal** one does something the program has: Copy, Paste, Corpo (switches corpo mode, with its fade) and Theme (a window
to choose the color corpo mode uses), as in rasfled (the menu starts as Copy and Paste; add the others with the **+**); its name is the action's.  A **command** types at the console's prompt, and has

- a **name**, which is what the ring shows;
- **Change directory first** and a path: `cd <path>` and Enter are typed before anything else;
- **Type this**: the text;
- **Press Enter after**: whether the text is ended with Enter;
- **Has sub items**: choosing it only opens its own ring.

Examples (the path is what you type; leave the box unchecked to stay where the console is):

| Name | Change directory first | Type this | Enter | Sub items | Types |
|---|---|---|---|---|---|
| CD Source | `/home/me/` | `cd source/` | yes | no | `cd /home/me/` ↵ `cd source/` ↵ |
| VTPlay | `/home/me/` | `./source/vtplay/play/play` | yes | no | `cd /home/me/` ↵ `./source/vtplay/play/play` ↵ |
| Programs | | | no | yes | nothing: it only holds others |
| VTWeather | `/home/me/` | `./source/vtweather/build/vtweather` | no | yes | nothing yet; see below |

and for VTWeather two items inside it: **color** (nothing typed, Enter) and **no-color** (`--no-color`, Enter).  Choosing **color** types
`cd /home/me/` ↵ `./source/vtweather/build/vtweather` ↵, and **no-color** the same with ` --no-color` before the Enter.  So an item
inside another carries on what the one it came from began: its change of directory, its text, a space between, and Enter where the
text is ended.  (A change of directory is not typed again part way along a line.)  An item is typed at whatever has the console: at a
prompt that is what you want, inside htop or vim it is typed into them.

The items are kept in `radial_menu.json` in `$XDG_CONFIG_HOME/imterm/` (or `~/.config/imterm/`), written at once after each change,
to a temporary file and then renamed, so a power cut cannot leave half a file.  A file that cannot be read is left alone (and
kept as `radial_menu.json.bad` when the next change is saved); the menu then starts as Copy and Paste.  It can be edited by hand:

    {"version": 1, "items": [
      {"type": "internal", "action": "copy"},
      {"type": "command", "name": "VTWeather", "cd": true, "cd_path": "/home/me/", "text": "./source/vtweather/build/vtweather",
       "enter": false, "sub": true, "items": [
         {"type": "command", "name": "color", "cd": false, "cd_path": "", "text": "", "enter": true, "sub": false},
         {"type": "command", "name": "no-color", "cd": false, "cd_path": "", "text": "--no-color", "enter": true, "sub": false}]}]}

**Swipe or drag:** a quick flick (over within a quarter second, 80 pixels or more) is a swipe; anything slower is a drag.  Start moving
within half a second, or the press is a long one and brings up the menu.  These figures are at the top of `source/gesture.h`.

**Selected text** is copied at once.  Typing, a tap, or a program writing over it takes the mark off.  A program's own copy request
(OSC 52) goes to the clipboard too.  Pasted text is marked as a paste when the program asks for that (bash then waits for `Enter`).

**Programs that ask for the mouse** (htop, mc, vim with `mouse=a`) get taps, drags, the right and middle buttons and the wheel.  Hold
`Shift` to keep them from it, to select there (there is no way to do that by touch alone).  Long presses and swipes are never passed on.
A program drawn with Dear ImGui (below) gets a tap when the finger lifts, and a drag a quarter second after it starts.

## Layout

| Path | From | Notes |
|---|---|---|
| `engine/src/vtparser.*`, `emulator.*`, `width.*`, `pictures.h` | vtmux (6daae1d) | the parser (split-proof state machine, UTF-8) and the screen in memory: scrollback, alternate screen, wide characters, modes, replies.  Plain data: no pty, threads or drawing.  Changes are marked `imterm:` (a listener for ReGIS, see below; a mark where a line ran on, for copying) |
| `engine/vtscreen/vtscreen.h` | vtscreen (de41d2e, as pinned by vtmux) | the emulator's Sixel decoder (see "Sixel pictures"); its ReGIS decoder is not used |
| `engine/tests/` | vtmux | vtmux's tests for those files, unchanged: `engine/tests/run_tests.sh` |
| `source/terminal.cpp`, `.h` | new | `TERMINAL`: the shell on a pty, the reader thread, the lock, the size.  Same public face as rasfled's (`create`, `send_command`, `get_mutex`, `get_line_text`, `SHELL_EXITED`, `PLOT`...) |
| `source/regis_plot.h`, `regis_draw.h` | rasfled2, unchanged | ReGIS vector shapes, kept in step with the text through the emulator's listener |
| `source/ok_cancel.h` | new, goes with the widget | `OK_CANCEL_BOX`: a question with OK and Cancel, for any routine that wants a yes |
| `source/radial_menu.cpp`, `.h` | new, goes with the widget | `RADIAL_MENU`: items in a ring round a press, with items of their own on rings further out, for a drag or for taps.  Knows nothing of the terminal |
| `source/radial_config.cpp`, `.h` | new, goes with the widget | `RADIAL_CONFIG`: the menu's items as the user made them, the JSON file, and what an item types.  No ImGui |
| `source/radial_editor.cpp`, `.h` | new, goes with the widget | `RADIAL_EDITOR`: the forms for a new command or internal item, and the list to edit them |
| `source/gesture.h` | new, goes with the widget | `POINTER_GESTURE`: tap, long press, swipe or drag |
| `source/animate.h` | new, goes with the widget | `ANIMATE_VALUE`: a number that moves to a new value over a set time, "whoosh and stop" or straight, timed by the clock.  Anything can use it |
| `source/imgui_layer.cpp`, `.h` | new, goes with the widget | `IMGUI_LAYER`: what an ImGui app sends (see "The ImGui layer"): decoded and checked off the main thread, handed over as a finished frame |
| `imterm_remote/` | new, **MIT** (own `LICENSE`) | what an ImGui app links to draw in imterm: `imgui_impl_imterm.*` (the backend), `imterm_wire.h` (the format, base64, LZ4; shared with the host), `imterm_theme.h` (the look handed down: format and functions, shared with the host), `STANDARD.md` (how to make an app) and `template/` (its starting point) |
| `tools/` | new | `imgui_demo.cpp` (a small demo app: runs in imterm or in a window of its own), `imterm_layer_send.cpp` (sends a canned frame), `build_demo.sh` |
| `source/widgets_terminal.cpp`, `.h` | shared with rasfled2 | the ImGui widget: one entry (`display`), the consoles, gestures, layered drawing.  Written to be copied into rasfled2 as it is |
| `source/theme_build.h` | new, goes with the widget | `make_theme`: the theme made from the program's ImGui style and rasfled's colour classes (the same in rasfled and here) |
| `source/cell_colors.h`, `corpo_colors.h` | new, goes with the widget | what color each cell is drawn in, and the corpo mode scale |
| `source/screen4.cpp`, `.h` | rasfled2 | the colors of windows, panels and buttons.  imterm only: rasfled has its own |
| `source/system.h`, `widgets.h`, `screen4_helper.*` | small stand-ins | what the widget uses, same names as rasfled (the consoles are the list `TERMINAL_THREADS`) |
| `source/main.cpp` | new | GLFW window, fonts, frame loop |
| `legacy_rasfled/` | rasfled2 (9ca4f62) | the old hand-written terminal engine.  Not built.  Kept for reference |
| `tests/` | new | headless check: real bash, real widget, real vtweather if built, no window |

## How ReGIS works here

rasfled's ReGIS shapes (`REGIS_PLOT`) are kept.  The emulator is told with `set_regis(true)` and a listener, and then:

- `ESC P p ... ST` goes to the listener, not to vtscreen's pixel decoder (`TERMINAL::regis` -> `PLOT.decode`).
- Every place the emulator wipes a cell (a letter written over it, erase, insert/delete) calls `TERMINAL::cells_wiped` -> `PLOT.wipe_cells`.
  This is the same rule rasfled's engine had: a letter written into a cell takes the ReGIS in that cell away, as in xterm.
- Clearing the whole screen or a reset clears the drawing.
- DA1 names ReGIS (`CSI ? 1;2;3;4 c`, the 4 is Sixel, see below).  Until a program asks how big the window is, its plane is rasfled's cell
  size (`plot_cell_size`: a screen of at most 800 x 480); a program that asks is told the real cell size (see "Sixel pictures").

## Sixel pictures

A picture a program prints (`ESC P q ... ST`) is decoded by the emulator (vtscreen's decoder, as vtmux uses it), cut into one tile for every
character cell it covers, and kept in a layer beside the cells: the cursor moves down and under it as the program expects, it scrolls with the
text and into the scrollback, and a letter written over a cell wipes that cell's piece.  `source/widgets_terminal.cpp` draws it from
**one texture for each picture** (made through the same texture hooks the ImGui layer uses, `set_layer_textures`, so nothing new is needed
of the program: imterm's `main.cpp` and rasfled's `screen4.cpp` already have them), as one rectangle for each run of cells of one
picture on a row.  A picture has a texture only while a cell of the screen shows it (looking back at one makes it again), so the graphics
memory follows what is on the screen; the pictures in the emulator are kept up to 64 MiB, oldest first out.

- Programs are told Sixel is there (DA1 feature 4) and the **real** size of a cell in whole pixels (`CSI 14/16 t`, and the pty's pixel size),
  so a picture made to fit it fits.  A different cell size (the font changed) drops the pictures: they were cut for the old cells.  The
  ReGIS plane is not changed by this: it still starts at rasfled's 800 x 480 size, and a program that asks is told the real one.
- ReGIS is still drawn as vector shapes (it is not turned into pixels): vtweather run straight in imterm looks the same with Sixel on and
  with `--no-sixel`.  `--no-sixel` turns Sixel off, and programs are told it cannot (chafa then draws with block characters).
- Decoding takes tens of milliseconds for an ordinary picture and half a second at the biggest (4096 x 4096, the limit), so the screen is let
  go of while it decodes (`EmulatorListener::decoding_begins/ends`): drawing never waits for it (`tests/headless_test.cpp` times this: the
  longest wait while a 4096 x 4096 picture decodes is a few milliseconds, against 240 without).  Making the texture of a picture is done in one
  go, on the drawing thread (one texture call; not timed for a big picture on the Pi).
- Not done: pictures are not recoloured in corpo mode, selecting text over a picture selects the cells under it, and Sixel is not passed
  through to ImGui apps.

## Stress test

The build also makes `build/imterm_stress`, a load generator that stands on its own (the C++ library and POSIX only).  Run it inside the
terminal: `./imterm_stress` runs six tests (every cell its own color, random 256 colors, attributes, scrolling, non-ASCII characters,
ReGIS vectors) for 10 seconds each and reports frames and MB a second.  `--seconds N`, `--loop`, a list of test names, and `--fps N` for
a fixed load when comparing CPU use.  The figures are how fast the terminal reads the data, not how many frames it draws.

## Build (by hand)

`build/m` does this: `cmake -S source -B build && cmake --build build -j`.  Dear ImGui is the submodule `third_party/imgui` (pinned);
to build against another copy: `cmake -S source -B build -DIMGUI_DIR=/path/to/imgui` (1.92 or newer; the code also builds with older ones).

## Windows (in progress, branch `windows-port`)

Windows 10 version 1809 or later, Visual Studio 2019 or later with "Desktop development with C++" (it brings CMake and Ninja), and `git`.
From a normal prompt:

    git clone --recursive https://github.com/briefnotion/imterm.git
    cd imterm\build
    .\m.bat
    .\imterm.exe

`m.bat` finds Visual Studio itself and has cmake fetch GLFW (3.4) unless one is installed.  Each console is a Windows pseudo console (ConPTY)
running your shell (`%SHELL%` if it names a program, else PowerShell, else cmd), taken from vtmux's Windows code (`source/terminal_win.inc`).
The built-in pseudo console drops the ImGui layer's strings, Sixel and ReGIS (`tools/conpty_probe.cpp` shows it); Windows Terminal's
`OpenConsole.exe` passes them both ways, so `m.bat` fetches Microsoft's (the ConPTY package, MIT, checksummed; see `third_party/openconsole`)
beside `imterm.exe`, and imterm uses one when it finds it: `IMTERM_OPENCONSOLE` (a path, or `system` to use the built-in
one), beside `imterm.exe`, `%LOCALAPPDATA%\imterm\openconsole`, the copy vtmux keeps in `%LOCALAPPDATA%\vtmux\openconsole`, or (a copy of) the
one beside the Windows Terminal it runs in.  Fonts are Consolas, Segoe UI Symbol and MS Gothic (from Windows); the radial menu's file is
`%APPDATA%\imterm\radial_menu.json`.  An ImGui app run on a Linux machine through `ssh.exe` in a console is meant to be drawn by imterm.

**Starting straight into a program.**  `imterm [--title TEXT] [--hold] [--right-handed | --left-handed | --both-handed | --no-touch] [--no-sixel] [--] [program [arguments...]]` (on Linux too): the first console runs the
program instead of the shell, and the window closes when it ends.  `--hold` keeps the console, with what the program said and a note, if it
ends with an error, until a key is pressed (so a failed ssh can be read).  With this, a desktop shortcut can open an ImGui app that runs on
a Linux machine, drawn by the Windows imterm:

    imterm.exe --hold --title "Demo on Linux" ssh -t you@linuxbox "~/source/imterm/tools/imgui_demo"

`tools\make_shortcut.ps1` makes such a shortcut (with the icon): `.\make_shortcut.ps1 -Name "Demo on Linux" -SshTarget you@linuxbox -Remote "~/path/to/app"`.
(The app must be built with `imterm_remote`: it is for ImGui apps, not any Linux program with a window.)

**A package.**  `build\package.bat` builds and makes `build\imterm-windows\` and a zip of it: `imterm.exe` (the C runtime inside it, so no
Visual C++ runtime is needed), `OpenConsole.exe`, the licences, the shortcut maker and `packaging\README-WINDOWS.txt`.  Copy the folder anywhere.

## Tests (no window needed)

    build/m test                  # build, then the next line
    tests/run.sh                  # imterm: terminal + widget + bash (set VTWEATHER_DIR to a built vtweather to add its map)
    engine/tests/run_tests.sh     # vtmux's engine tests, with the sanitizers (a few minutes); imterm adds a few for DCS i and APC
    # tests/run.sh also checks the wire format (base64, LZ4) under the sanitizers, and runs a small ImGui app (tests/layer_probe.cpp) in a console

## Display

ImGui's text calls draw one color per call, so rows are drawn with the draw list instead (`TERMINAL_SCREEN::draw_rows`): the terminal gives
each row as cells (`TERMINAL::get_row`: character, colors, attributes), backgrounds are one rectangle per run of cells with the same
background, letters are one `AddText` call per run of cells with the same style, placed by column (`column * cell width`).  Underline and
strike are lines, non-block cursors are rectangles.  A wide character ends its run.

**One function decides colors:** `resolve_cell_style` in `source/cell_colors.h` takes a cell and returns the colors and attributes to draw
with (corpo mode is laid over it by `resolve_cell_style_corpo`).  Anything to be done with colors (a theme, a limited palette, tinting)
goes there, not in the widget.

Cells are drawn with their own attributes: 16/256/24-bit colors, bold (bright first eight colors and the bold font), dim, italic (the
oblique font), underline, strike, blink, reverse.  Bold and italic fonts are DejaVu Sans Mono Bold and Oblique from the same directory as
the plain one; if missing, the plain font is used.

Not done: a per-pixel treatment (dithering, palette limits, scanlines) would need the text-to-bitmap approach; `resolve_cell_style` would
be shared by it.

## Look

ImGui's windows, panels and buttons are colored by rasfled's `SCREEN4::set_screen_default_colors` (`source/screen4.cpp`), applied at
the start and while colors fade, with rasfled's rounded corners.  Panel borders are its dim background blue (the theme's shade in
corpo mode).

## Settings

A long press menu item, **Settings**, opens a window for the size of things: the **text**, the **scrollbars**, the **buttons** and the **space
between** things.  Two presets start it off: **Touch** (big, with a wide scrollbar: the look imterm has always had) and **Mouse and keyboard**
(smaller, with the scrollbar Windows makes, 17 pixels, and buttons only as high as they need to be).  With nothing chosen, Windows starts with
Mouse and keyboard and anything else with Touch.  Changes show at once, in imterm and in the ImGui apps that run in it.  **Save** keeps them in
`settings.json` beside `radial_menu.json` (`~/.config/imterm/`, or `%APPDATA%\imterm\` on Windows); closing the window without saving puts back what
was kept; **Defaults** gives the platform's preset.  The file is JSON, and any key can be left out (it then takes the preset's value):

```
{"version": 1, "preset": "mouse", "text": 16, "scrollbar": 17, "button": 1.7, "spacing": 0.75}
```

Every number is held to what is usable (text 10 to 32 pixels, scrollbar 8 to 40, button 1.2 to 4 text heights, spacing 0.5 to 2), so no file can
make a window that cannot be used.  The button height goes to the apps as part of the theme (`THEME::button_height(own)`, see
`imterm_remote/STANDARD.md`).  rasfled has none of this: its look is its own, and apps run inside it keep using their own sizes.

The first time (no `radial_menu.json` yet) the menu has Settings in it.  A menu you made earlier is left as it is: add the item with the menu editor
(the **+** in the ring, then Edit, then **+ Internal** and Settings).

## Corpo mode

A third look, from rasfled: only white, a theme color and black (with the shades between).  rasfled's objects each name the color they
fade to; a letter on a terminal screen cannot, so its own color is placed by brightness on one scale: black, theme, grey, white
(`source/corpo_colors.h` has the levels).  A letter that would land too close to its background is moved to black or white.  ReGIS lines
are put on the same scale.

`IMTERM_CORPO=red|orange|yellow|green|cyan|blue|purple|pink|white|grey|RRGGBB` starts in it; there is no switch for it on the screen
at present.  The theme color and the change of theme
fade by rasfled's `NEO_COLOR` classes (copied unchanged into `screen4_helper.*`), and so does the change into and out of corpo mode;
the frame time is set once per main loop.

## ReGIS colours and layers

ReGIS shapes keep the colour register they were drawn in (`W(I..)`, number or letter); the colour map (`S(M..)`, HLS, RGB or a letter,
a VT340's sixteen to start with) is kept when the drawing is cleared and reset on a terminal reset.  A line is drawn in its register's colour.  Layers, bottom to top: cell backgrounds, ReGIS lines, letters.

## ReGIS and the size of the window

Programs like vtweather and vtshow ask the terminal how big the window and a cell are (`CSI 14 t`, `CSI 16 t`) once, at the start, and lay
their pictures out in cells of that size from then on.  So imterm keeps a **plane**: the grid and cell size the last asking program was told
(`TERMINAL::plane`).  ReGIS is drawn on the plane from the top left, one of the program's cells on one text cell.

- **Window made smaller:** the program redraws for the smaller grid, in its old cell size, and the drawing covers exactly the new text grid.
  (Before the plane, the picture was stretched over the new grid and no longer lined up with the letters.)
- **Window made bigger:** vtweather finds the surface it was told too small for the new grid, and goes back to letters.  That is its own
  choice (it never asks again); the way back is to restart it in the bigger window.  A program that asks again after a resize gets the new
  sizes, the plane changes with them, and its old drawing is cleared so it can draw the new one.
- Until a program asks, the plane is the grid, so a drawing from a program that never asks fills the text area, as in rasfled.

## The ImGui layer

An ImGui app run from the shell in an imterm console is drawn **inside the console**: it sends what ImGui drew (triangles, clip rectangles,
texture ids), imterm checks it and draws it in the console's area, and sends back the mouse, the keys and the size of the window.  The app is
a process of its own: if it crashes, the console is still there.  Everything ImGui draws crosses (text, images, plots, colours, clipping);
custom draw callbacks, extra operating-system windows (viewports) and video do not, and cursor shape, clipboard and IME are not carried yet.

**Making an app that can.**  Link `imterm_remote/imgui_impl_imterm.cpp` (MIT; works with ImGui before and after 1.92) and use it as a backend:

    if (ImGui_ImplImterm_Detect())            // inside imterm? (the environment says so; over ssh the terminal is asked, 300 ms)
        ImGui_ImplImterm_Init();              // yes: draw in the console
    else
        { /* GLFW + OpenGL as always: a window of its own, as in gnome-terminal */ }
    ...
    ImGui_ImplImterm_NewFrame();  ImGui::NewFrame();  ...  ImGui::Render();  ImGui_ImplImterm_RenderDrawData(ImGui::GetDrawData());
    ImGui_ImplImterm_WaitEvent(500);          // sleeps until the console says something (or this long); skip it for an app that animates
    ImGui_ImplImterm_QuitRequested();         // Ctrl+C, hangup or terminate

`ImGui_ImplImterm_CreateTexture/UpdateTexture/DestroyTexture` make pictures of your own for `ImGui::Image`.  Swipes, up and down too, and long
presses are the console's: a program scrolls or pans by a drag that is not a flick.  (`ClaimVerticalDrags`, which used to keep up and down swipes
for the app, is still there for older hosts and does nothing here.)  The demo, `tools/imgui_demo.cpp`, does
all of it, in the console and in a window with the same code: `tools/build_demo.sh <output folder>` builds it (and `imterm_layer_send`), then run
it from imterm's shell; `env -u IMTERM_IMGUI imgui_demo` or `imgui_demo --window` opens its own window.

**On the wire** (all in `imterm_remote/imterm_wire.h`): the app writes `ESC P <type> i <base64> ESC \` (a DCS string, final `i`, up to 8 MiB):
bye, hello (version, pid, flags), frame, texture, texture free, heartbeat, and a packed string (LZ4 inside; frames and pictures are mostly the
same bytes over again, so over a slow link this matters).  The frame is a format of our own (vertices of 20 bytes, indices, commands), not
ImGui's structs, so ImGui on the two sides need not be the same version.  Only frames that changed are sent, with a heartbeat every second.
The console sends `ESC _ I <kind>;... ESC \`: pointer move, button down and up, wheel, pointer left, cancel, window size (pixels and a
character's size), and a request to send everything again.  Keys go as the ordinary VT key sequences, which the library reads from stdin.

**What the console does with it.**  The string is only copied by the thread that reads the pty (latest frame wins); another step decodes and
checks it outside the lock and hands the drawing thread a finished frame, so the main loop never waits for an app.  Every frame is checked
before it is drawn: the magic number, the exact size, counts under hard limits (500 thousand vertices, 1.5 million indices, 20 thousand commands,
65535 vertices to a command, 32 textures of at most 4096 per side, 256 MiB of textures, 64 MiB waiting), floats finite, clip rectangles the right
way round, whole triangles, every index inside its vertices, every texture alive.  A wrong frame is dropped and counted; ten in a row end the
layer.  Packed strings are unpacked to the size they say, no bigger than 32 MiB, and refused if they lie.

**When the layer ends** (the text comes back): the app says bye (Ctrl+C in it does); for an app running here, its process is gone; no frame or
heartbeat for 5 s; ten wrong frames in a row; the console closes; or the user picks **Leave app** in the radial menu (always there while an app
shows, so a stuck app cannot trap the console).  After Leave app what the app sends is ignored until it says hello again.  Once the layer has ended the console sends the app nothing more (a change of colours or of window size would otherwise be printed at the prompt, by the tty); the theme is sent at most ten times a second while colours fade.  The library's `Shutdown` reads off and drops what the console sent in its last moments, so an app should be built with the current library (one built before 2026-12-15 can leave a single stray message at the prompt if it quits at the very moment of a change).

**Touch and mouse.**  With an app showing, a long press (the menu) and a swipe any way are the console's, so a press of the left button is
held back until it is known what it is.  A tap reaches the app when the finger lifts (its release 50 ms after its press); a drag once it has gone
on for a quarter second, from where it began; a swipe or a long press never does.  The right and middle buttons and the wheel go at once.  While
the menu is open the pointer is the menu's.

**Asking, for ssh.**  The environment variable `IMTERM_IMGUI` does not cross ssh, so with none the library writes `ESC _ I ? ESC \` and waits at
most 300 ms for `ESC _ I ! version;width;height;cell width;cell height ESC \`.  Another terminal ignores the question and the app opens its own
window.  Tests send an app through a relay that cuts the bytes into small pieces and delays them, both ways (`tests/relay.py`), which stands in
for ssh; **a real ssh, a real network, a touchscreen and the Pi were not tried**.  Things between the app and imterm (tmux, vtmux) must pass
DCS and APC strings through; they are not asked to here.

**The look is handed down (the theme).**  The program that holds the console (rasfled, or imterm standing alone) owns the look.  It makes a
*theme*, `imterm_remote/imterm_theme.h`, from ImGui's style it has set (every colour slot and the sizes: rounding, borders, padding, scrollbar,
tessellation) and its colour roles (for each of rasfled's base colours, the colours for text, background, dim, standard, standard_v, hovered and
active, as they are this moment, so they fade), with the corpo state and its text size, and gives it to the screen with
`TERMINAL_SCREEN::set_theme` whenever the colours change (`theme_build.h` makes it from rasfled's colour classes; `main.cpp` here and
`SCREEN4::share_theme` in rasfled call it).  The console sends it to every app that has said hello, before the window's size and again on every
change, as `ESC _ I t ; <base64> ESC \` (about 900 bytes, only when it differs from the last).  The library sets the app's ImGui style from it
at the start of the next frame, so every stock widget has the host's look and fades with it; the app's own drawing asks
`ImGui_ImplImterm_Theme().color(base, role)` or `.corpo_colour(c)` (corpo mode's scale, the same arithmetic as the console's letters).  An app that
sets `ImGui_ImplImterm_ApplyTheme(false)`, or was built before, is not left out: its hello lacks the `themed` flag, and the console recolours
what it draws as corpo mode fades in (every colour moved onto the corpo scale, opacity kept, pictures untouched).  So: host to console to app, one
way down.  The sizes in a theme are the host's own pixels, for its own screen.  Making a program for this, from a template, with the rules, is in
`imterm_remote/STANDARD.md`.

This costs the engine nothing: DCS `i` and the APC question are the only parser changes (marked `imterm:`), and they are not passed on at all
until a console turns the layer on.

## Scrollback and resizing

The grid follows the window: as many whole cells as fit.  The shell is told the new size (SIGWINCH), and so are programs that ask (CSI 14/16/18 t).

- **Smaller window:** the top lines scroll into the scrollback (2000 lines), so the cursor line stays where it is.
- **Bigger window:** the newest lines of the scrollback come back onto the top of the screen and the cursor goes down with them, as in xterm and tmux
  (`Emulator::set_pull_back_on_grow`, an imterm addition; vtmux's own behaviour, empty rows at the bottom, is the default there).
  A program on the alternate screen (vim, less) has no scrollback, so nothing comes back for it.
- **Looking back:** the mouse wheel (3 lines a notch), `Shift+PageUp` / `Shift+PageDown` (a page), `Shift+Home` (the oldest line), `Shift+End` (live).
  A small note at the top right says how far back you are.  Typing shows the live screen again.  New output while you look back does not move the
  lines you are reading (`Emulator::scrollback_pushed` counts what scrolled off, so the view moves along with it).
- **ReGIS** belongs to the live screen: it is hidden while looking back.

Width is cropped, not reflowed (the engine's rule): a line cut by a narrower window does not come back when the window gets wider.

## Not done yet

- the menu's forms need a keyboard: no on-screen one.
- The gesture timings were tried by touch in rasfled, in the car, and worked; a longer paste into a slow program still waits on the main
  thread (`TERMINAL::write_all`).
- No middle-click "primary selection": there is one clipboard.
- No reflow on width changes.
- The ImGui layer has not been tried over a real ssh or network, on a touchscreen, or inside rasfled on the Pi (see "The ImGui layer").
- Sixel pictures: see "Sixel pictures" for what is not done.  (vtmux, which draws its pictures as Sixel, now shows them inside imterm.)

## Future ideas

Only ideas, nothing here is started. They are tied to the cyberdeck console, if it takes off.

- **Menus that know what is running** (gen 2). The console knows its shell and whether a full-screen program is up, but not what is running at the
  prompt. Asking the pty for its foreground process group (`tcgetpgrp`, no waiting) would tell a prompt from a program, and `/proc` gives the
  program's name. Items could then grey out while a program runs, and a menu could be picked by program name: nano gets cut, paste and Ctrl+X,
  micro gets cut, paste and Ctrl+Q, each with its search and replace, vtweather gets only Quit; the usual menu stays for the prompt. It needs a
  third kind of item that sends named keys (`ctrl+x`, `esc`), since text items strip control characters on purpose, and profiles in the JSON file.
  Watch for `sudo nano` showing up as `sudo`, and a script that starts a program showing up as the script.
- **Paths to other consoles and straight to the deck** (gen 3).
- **Direct in and out to the Pi's pin control, through a module in the deck** (gen 4).
- **The ImGui layer, further.** Done locally (see "The ImGui layer"); left: cursor shape, clipboard and IME messages; Corpo recolouring (the app
  would ask the host for the theme); a way through tmux and vtmux; moving the layer into rasfled2 (the shared files are written for it, but
  nothing there is changed yet, and the Pi cannot be tried from here).
- **The same layer over ssh, from a Windows imterm.** The pieces that travel are there: the layer is in the pty stream, the app can ask whether
  it is in imterm, and frames are packed.  Windows needs a way to talk to the remote: either ConPTY running ssh.exe (it may mangle or drop unknown
  escape sequences) or an ssh library such as libssh2, giving a raw channel, which is safer.  imterm today uses forkpty, so the transport would
  become a choice: local pty, ConPTY, or ssh channel.  Textures cached by hash (a picture is sent again after a resend today).

## License

imterm is free software under the **MIT License** (see `LICENSE`).
Parts and where they come from:

- `source/` (the widget, `regis_*.h`, `screen4_helper.*`): from rasfled2, MIT, Copyright (c) 2023 Brief.
- `engine/src`, `engine/tests`: from vtmux (its own repository is GPL-3; its author releases this copy under MIT).  `engine/vtscreen/vtscreen.h`: vtscreen, MIT.
- `imterm_remote/`: MIT, Copyright (c) 2026 Brief (its own `LICENSE`, so that it can be copied into an app as it is).
- `third_party/imgui`: Dear ImGui, MIT, Copyright (c) 2014-2026 Omar Cornut (its own `LICENSE.txt`).
- `third_party/openconsole`: Microsoft's OpenConsole, from Windows Terminal, MIT (its own `LICENSE`).
