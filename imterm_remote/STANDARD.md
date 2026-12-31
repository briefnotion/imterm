# Making an ImGui program for imterm (and rasfled)

A program built this way runs in three places from one source: **inside an imterm console** (or rasfled's console, in the car), where imterm
draws it and hands it the screen's look; **over ssh**, the same; and **in a window of its own** anywhere else. Start from the template, keep
to the rules below, and a new program (imweather, a skinned command-line tool) needs none of this worked out again.

## Start here

1. Copy `template/` (`main.cpp`, `CMakeLists.txt`) into a new folder, and imterm's `imterm_remote/` files beside it (or point
   `IMTERM_REMOTE_DIR` at them). You need Dear ImGui 1.89 or newer (`IMGUI_DIR`), GLFW and OpenGL (for the window way).
2. Put your program in `frame()`. `run_inside` and `run_window` are the two ways of running; they call it and nothing else of yours.
3. Run it from an imterm console, and again with `--window`. If both look right and answer the mouse, you are done with the plumbing.

The template takes `--window`, `--no-aa` and `--help`, keeps the host's text size through the style hook, and follows corpo mode in its backdrop;
it has been run in an imterm console (normal and corpo mode) and in a window of its own. If you are making several small tools, or a skin for a
command-line program, see "Skinning a command-line program" below and the `imtools` repository.

`tools/imgui_demo.cpp` in imterm is a bigger example (pictures, a plot, the textures, the demo window), and imweather is a whole program.

## The look: what comes from the host

The host (rasfled, or imterm standing alone) hands down its **theme** (`imterm_theme.h`): ImGui's style (colours and sizes), a table of colours
for your own drawing, the corpo state, and its font size as a suggestion. It is sent when your program says hello and again whenever it changes
(a fade, corpo mode, a new colour), so a program follows the screen it is in. The library does the receiving.

| You want | Do this |
|---|---|
| Buttons, sliders, frames, title bars, scrollbars, tabs, tables ... | Use them. They have the host's colours and sizes already. **Do not set their colours or rounding** |
| Text | `ImGui::Text`. The host's text colour is in the style |
| A colour of your own drawing that is a look (land, water, a gauge's face, a grid) | `ImGui_ImplImterm_Theme().corpo_colour(your_colour)`: your colour, moved toward the corpo scale as the host's screen is. Without a host it returns your colour unchanged |
| A colour that should be the host's (an accent, an "on" state) | `ImGui_ImplImterm_Theme().color(imterm_theme::BASE_BLUE, imterm_theme::ROLE_STANDARD)`. The roles are text, background, dim, standard, standard_v, hovered, active, for each of black, white, grey, red, orange, yellow, green, cyan, blue, purple, pink, monochrome |
| A colour that **means** something (a scale of rain, red for an alarm) | Use your own colour as it is. Do not pass it through the theme, or in corpo mode the meaning goes |
| An option that belongs to the style (antialiasing off for a slow link, a bigger scrollbar) | `ImGui_ImplImterm_SetStyleHook(...)` before `Init`: it runs after each time the theme sets the style |
| To keep your own style altogether | `ImGui_ImplImterm_ApplyTheme(false)` before `Init`. The console then recolours what you draw in corpo mode, as it does for a program that knows nothing of themes |
| To know when the theme changed (you keep colours made from it) | `ImGui_ImplImterm_ThemeChanges()` counts them |

Without a console (your own window, or an older host) `Theme()` gives rasfled's normal colours and your own style stays as you set it, so the
same code runs in both places.

**The hierarchy:** rasfled (or imterm standing alone) owns the look; the console passes it on unchanged; the program takes it. Nothing goes
back up. A change to the look is made in the host, and every program follows.

## Rules

- **Sizes are pixels of the host's screen.** What the console tells you is the size of its window in pixels; `io.DisplaySize` is that, and it
  changes when the console's window does. The host's style sizes (rounding, scrollbar) are chosen for its screen (a touch screen in the car), so
  they are right for you too.
- **Touch is a mouse click.** A finger arrives as the left button. A long press and a swipe any way belong to the console: you never see them. You
  get a tap when the finger lifts, and a drag a quarter second after it starts, from where it began. So scroll and pan by dragging, act on release
  (as ImGui's buttons do), and do not count on a press being told while the finger rests. (`ImGui_ImplImterm_ClaimVerticalDrags` kept up and down
  swipes for the app on older hosts; newer ones ignore it.)
- **Draw only when something changed, and sleep otherwise.** The library sends a frame only when it differs, and `WaitEvent(ms)` sleeps until the
  console says something. Pass a short time only while something animates. Over ssh every frame is bytes.
- **Never block the main loop** on the network, a file or a child program: do it in a thread and take the result in `frame()`. The console can
  be reached by a finger at any moment.
- **What cannot cross:** `ImDrawList::AddCallback` and extra OS windows (viewports). A frame holds at most 500 000 vertices, 20 000 draw commands,
  32 textures of at most 4096 x 4096 (these are imterm's limits, `imterm_wire.h`).
- **Pictures** go through `ImGui_ImplImterm_CreateTexture` in the console and your own texture calls in a window: put that behind one small
  interface (imweather's `TextureHost`).
- **Ending:** Ctrl+C or a closed console sets `QuitRequested()`; leave the loop, `Shutdown`, and the terminal is given back. `Shutdown` also reads off whatever the console sent in its last moments before the terminal is given back (an app built before 2026-12-15 does not, and can leave one stray message at the prompt if it quits in the very moment the console changes something: rebuild it). A program that
  crashes cannot take the console down.
- **Options for slow links:** a `--no-aa` style switch (antialiasing off sends about half the points) is worth having; see imweather.
- **Fonts are yours, the size is the host's.** Load your own typeface (the font file is not handed down). `ImGui_ImplImterm_Theme().FONT_SIZE` is the host's
  text size in pixels (0: none given); to match it with Dear ImGui 1.92 or newer, set `style.FontScaleMain = FONT_SIZE / your_font_pixels` in the style hook, as imweather
  does (`run_inside` in its `main.cpp`). Older ImGui makes the font once, before the host has said anything, so it keeps its own size. With the built-in font use
  `AddFontDefaultVector()` on 1.92 or newer (`AddFontDefault()` picks a bitmap or a scalable font from the size at that moment and logs an error when the
  host's size changes it later; the template does this).
- **Button height is the host's, if it has one.** imterm's Settings window gives the height a button should be (a touch screen wants tall ones, a mouse does not). Use
  `ImGui_ImplImterm_Theme().button_height(own)`: the host's height in pixels, or `own` (what you would have used) when there is no host or it has no opinion
  (rasfled gives none). imicro and imweather do.
- **Run it both ways** and test the logic without ImGui where you can (imweather keeps everything that is not drawing in a library with no
  ImGui in it, and tests that with no window).

## Skinning a command-line program

A program that shows a command-line tool's work in ImGui (tables and buttons in place of typing) keeps the tool and the drawing apart. The
worked example is **imnet** in the `imtools` repository (`~/source/imtools`, not yet published): the network as `ip` and `nmcli` print it, read-only.
Its parts, in the order data travels (the first three have no ImGui in them, so tests run them with no screen):

1. **Run the program** (`common/command.cpp`, `run_command`). Give the program and its arguments as a list: no shell, so nothing printed or typed
   can be taken for shell syntax. It sets `LC_ALL=C` (the words the tool prints must not change with the user's language, or the parser breaks on
   a German machine), closes stdin, has a time limit and a cancel flag (the program is killed, so shutdown is quick), and caps what it keeps.
   Exit code 127 means "could not be run": the tool is not installed.
2. **Parse its output into plain data** (`imnet/net_data.cpp`: structs, no text). Ask for machine-readable output where the tool has it
   (`ip -j`, `--json`, `-o`). Where it has none, use its terse mode with the fields named (`nmcli -t -f DEVICE,TYPE,STATE,CONNECTION`), so the
   columns are yours and not the tool's default, and split with its escapes (`\:` inside a value). Skip a line that is not in the shape (a
   warning); never let a stray line become a row. Take every field defensively: a missing key is an empty string, not a crash.
3. **A worker thread makes a snapshot** (`imnet/net_source.cpp`). It runs the programs now and then (and when the user asks), builds one whole
   `SNAPSHOT` struct that nothing changes afterwards, and swaps a `shared_ptr<const SNAPSHOT>` in under a mutex that is held for the swap and never
   while a program runs. `frame()` copies the pointer and draws from it; it never waits for a program. Errors are data in the snapshot
   (`IP_PROBLEM`, `NM_PROBLEM`: "nmcli: could not be run") that the window shows, so a missing tool, a stopped service or a hung program is a line
   of text and not a frozen or crashed window. A destructor sets the stop flag under the lock, wakes the thread and joins.
4. **Draw the snapshot** (`imnet/main.cpp`) with stock widgets (tables, tabs, buttons) and, for anything of your own, the host's colours by role.
   `common/app_runner.cpp` is the shared part of every tool (the two ways of running, `--window`, `--no-aa`, `--help`, the font, the backdrop); a
   tool is a class with `frame()` and a few options.

Rules this taught:

- **The window wakes by timer.** There is no call a thread can make to wake `WaitEvent` (the library has none), so the loop sleeps `idle_ms` (250) and
  looks for a new snapshot; a frame identical to the last is not sent, so an idle tool costs the link nothing. In a window of its own the same
  (`glfwWaitEventsTimeout`).
- **Do not carry meaning by colour alone.** In corpo mode every host colour is one hue: imnet's "UP" (host green) and "DOWN" (host grey) both turn red.
  The state is also the word. Use the host's role colours to make a thing easier to read, and a word or a mark to make it say something. A colour that
  must mean something regardless (a problem) is your own literal colour (imnet's orange error line), which the theme does not touch.
- **Read-only first.** A tool that only shows is safe to try anywhere. When a click must change something, the click puts a request in a queue that
  the worker takes, runs the command there, and the result comes back as the next snapshot; ask first for anything that cannot be undone.
- **A program of your own to stand in.** imnet takes `--ip PROGRAM --nmcli PROGRAM`, which the tests and the screen scripts point at scripts
  that print fixed text. That tests the parsers on real-shaped text, the worker on success, on a missing program and on one that hangs, and gives
  a picture with data in it on a machine with no network.
- **Several small tools, one repository.** `imtools` keeps one copy of `imterm_remote/` and the shared runner, and one folder per tool. A single tool
  can start from `template/` instead.

## What is in `imterm_remote/`

`imgui_impl_imterm.h/.cpp` (the library: link it into your program), `imterm_theme.h` (the look: the format, and the functions both sides use),
`imterm_wire.h` (what is sent), `template/` (the starting point), `LICENSE` (MIT: use it in a program of any licence).

The wire is versioned: a program built with an older library still runs in a newer console (it just gets the console's recolouring in corpo mode),
and a program with this library runs in an older console (it keeps its own look).
