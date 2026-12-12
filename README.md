# imterm

**Alpha (0.2.0-alpha).**  It runs, but it is early: expect rough edges and missing features (see *Not done yet*).

A terminal emulator drawn with [Dear ImGui](https://github.com/ocornut/imgui).  One window, up to nine terminals side by side, made for a small
touch screen and usable with a mouse and keyboard.

- A real terminal: bash (or `$SHELL`) on a pty, a VT/xterm-style parser and screen (from [vtmux](https://github.com/briefnotion/vtmux)),
  UTF-8, wide characters, 256-color and 24-bit color, the alternate screen, scrollback (mouse wheel, `Shift+PageUp`...), a resizable window.
- **ReGIS vector graphics** (as the VT340 had): programs such as [vtweather](https://github.com/briefnotion/vtweather) and
  [vtshow](https://github.com/briefnotion/vtshow) draw maps and scenes with lines, in the window, over the text.
- **Color:** the cells' own colors, bold, italic, underline and the rest.  **Corpo mode** shows only white, a theme color and black.
- **Several consoles**, made, closed and flipped through by swiping.  `Alt+Left` and `Alt+Right` slide from one to the next, as in vtmux.
- It started as the console of **rasfled2**, taken out on its own, and went back into rasfled as its console.
  This is **generation 3**: vtmux's parser and screen, inside rasfled's widget structure.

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

Environment: `IMTERM_CORPO=red` (or another color) starts in corpo mode (for now the only way to it).  `IMTERM_PLATFORM=wayland` uses GLFW's Wayland backend (by default imterm asks for X11 /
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

There are two kinds of item.  An **internal** one does something the program has: Copy and Paste here (the menu starts as those two),
and in rasfled also Corpo and Theme; its name is the action's.  A **command** types at the console's prompt, and has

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

## Layout

| Path | From | Notes |
|---|---|---|
| `engine/src/vtparser.*`, `emulator.*`, `width.*`, `pictures.h` | vtmux (6daae1d) | the parser (split-proof state machine, UTF-8) and the screen in memory: scrollback, alternate screen, wide characters, modes, replies.  Plain data: no pty, threads or drawing.  Changes are marked `imterm:` (a listener for ReGIS, see below; a mark where a line ran on, for copying) |
| `engine/vtscreen/vtscreen.h` | vtscreen (de41d2e, as pinned by vtmux) | only needed by the emulator for Sixel/ReGIS pictures, which imterm does not use yet.  Can go once nothing includes it |
| `engine/tests/` | vtmux | vtmux's tests for those files, unchanged: `engine/tests/run_tests.sh` |
| `source/terminal.cpp`, `.h` | new | `TERMINAL`: the shell on a pty, the reader thread, the lock, the size.  Same public face as rasfled's (`create`, `send_command`, `get_mutex`, `get_line_text`, `SHELL_EXITED`, `PLOT`...) |
| `source/regis_plot.h`, `regis_draw.h` | rasfled2, unchanged | ReGIS vector shapes, kept in step with the text through the emulator's listener |
| `source/ok_cancel.h` | new, goes with the widget | `OK_CANCEL_BOX`: a question with OK and Cancel, for any routine that wants a yes |
| `source/radial_menu.cpp`, `.h` | new, goes with the widget | `RADIAL_MENU`: items in a ring round a press, with items of their own on rings further out, for a drag or for taps.  Knows nothing of the terminal |
| `source/radial_config.cpp`, `.h` | new, goes with the widget | `RADIAL_CONFIG`: the menu's items as the user made them, the JSON file, and what an item types.  No ImGui |
| `source/radial_editor.cpp`, `.h` | new, goes with the widget | `RADIAL_EDITOR`: the forms for a new command or internal item, and the list to edit them |
| `source/gesture.h` | new, goes with the widget | `POINTER_GESTURE`: tap, long press, swipe or drag |
| `source/animate.h` | new, goes with the widget | `ANIMATE_VALUE`: a number that moves to a new value over a set time, "whoosh and stop" or straight, timed by the clock.  Anything can use it |
| `source/widgets_terminal.cpp`, `.h` | shared with rasfled2 | the ImGui widget: one entry (`display`), the consoles, gestures, layered drawing.  Written to be copied into rasfled2 as it is |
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
- DA1 names ReGIS (`CSI ? 1;2;3 c`) and `CSI 14/16/18 t` answer with rasfled's cell size (`plot_cell_size`: a screen of at most 800 x 480).

## Stress test

The build also makes `build/imterm_stress`, a load generator that stands on its own (the C++ library and POSIX only).  Run it inside the
terminal: `./imterm_stress` runs six tests (every cell its own color, random 256 colors, attributes, scrolling, non-ASCII characters,
ReGIS vectors) for 10 seconds each and reports frames and MB a second.  `--seconds N`, `--loop`, a list of test names, and `--fps N` for
a fixed load when comparing CPU use.  The figures are how fast the terminal reads the data, not how many frames it draws.

## Build (by hand)

`build/m` does this: `cmake -S source -B build && cmake --build build -j`.  Dear ImGui is the submodule `third_party/imgui` (pinned);
to build against another copy: `cmake -S source -B build -DIMGUI_DIR=/path/to/imgui` (1.92 or newer; the code also builds with older ones).

## Tests (no window needed)

    build/m test                  # build, then the next line
    tests/run.sh                  # imterm: terminal + widget + bash (set VTWEATHER_DIR to a built vtweather to add its map)
    engine/tests/run_tests.sh     # vtmux's engine tests, with the sanitizers (a few minutes)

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

- imterm has no Corpo or Theme item for the menu (rasfled adds its own with `add_action`), and the forms need a keyboard: no on-screen one.
- The gesture timings were tried by touch in rasfled, in the car, and worked; a longer paste into a slow program still waits on the main
  thread (`TERMINAL::write_all`).
- No middle-click "primary selection": there is one clipboard.
- No reflow on width changes.
- Sixel pictures are off (so vtmux, which draws pictures as Sixel, shows none inside imterm: see vtmux/TODO.md).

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
- **An ImGui layer, like Sixel and ReGIS but for ImGui apps.** An app built with a small "remote" backend sends its draw list (triangles, clip
  rectangles, texture ids, in a format of our own so ImGui versions on the two sides need not match) down the pty as one escape sequence, and only
  when the frame changed. imterm draws it inside the console, clipped to the console's area, and sends back the mouse, keys and window size as
  escape sequences. The app runs as its own process, so a crash cannot take the host down. At startup the app learns whether it is inside imterm
  (an environment variable imterm sets, or a query it answers); if not, as in gnome-terminal, it opens its own window as a desktop app. Swipes keep
  working: imterm sees the touch first, the app gets a press, and if the gesture turns out to be a swipe it gets a cancel. Vertical drags could be
  claimed by the app. Hard parts: check every draw list before drawing it (indices, sizes, counts) so a buggy app cannot crash the host; send
  textures once; raise the engine's limit on escape string size; anything between (tmux, vtmux) must pass the sequence through; colours are baked
  in, so Corpo mode would need the app to ask the host for the theme. Decode on the console's reader thread and hand the host a finished frame,
  so the main loop never waits. Start small: one full-screen app, text and rectangles, mouse only.
- **The same layer over ssh, from a Windows imterm.** Because the layer travels in the pty stream, an ImGui app run on a Linux machine through ssh
  would be drawn by imterm on the Windows PC, with the app's work done on Linux and only the drawing on Windows (a draw list is much lighter than
  pixels). The environment variable does not cross ssh, so the query is needed. Windows needs a way to talk to the remote: either ConPTY running
  ssh.exe (it may mangle or drop unknown escape sequences) or an ssh library such as libssh2, giving a raw channel, which is safer. imterm today
  uses forkpty, so the transport would become a choice: local pty, ConPTY, or ssh channel. Compress the draw lists (LZ4 or zstd, only changed
  frames, textures cached by hash); a remote host is less trusted than a local one, so the limits on what a draw list may ask for matter more.

## License

imterm is free software under the **GNU General Public License, version 3** (see `LICENSE`), because it contains the vtmux engine (GPL-3).
Parts and their licenses:

- `source/` (the widget, `regis_*.h`, `screen4_helper.*`): from rasfled2, MIT, Copyright (c) 2023 Brief; the changes here are GPL-3 with the rest.
- `engine/src`, `engine/tests`: from vtmux, GPL-3 (`engine/LICENSE-vtmux`).  `engine/vtscreen/vtscreen.h`: vtscreen, MIT.
- `third_party/imgui`: Dear ImGui, MIT, Copyright (c) 2014-2026 Omar Cornut (its own `LICENSE.txt`).
