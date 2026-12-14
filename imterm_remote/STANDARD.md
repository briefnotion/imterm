# Making an ImGui program for imterm (and rasfled)

A program built this way runs in three places from one source: **inside an imterm console** (or rasfled's console, in the car), where imterm
draws it and hands it the screen's look; **over ssh**, the same; and **in a window of its own** anywhere else. Start from the template, keep
to the rules below, and a new program (imweather, a skinned command-line tool) needs none of this worked out again.

## Start here

1. Copy `template/` (`main.cpp`, `CMakeLists.txt`) into a new folder, and imterm's `imterm_remote/` files beside it (or point
   `IMTERM_REMOTE_DIR` at them). You need Dear ImGui 1.89 or newer (`IMGUI_DIR`), GLFW and OpenGL (for the window way).
2. Put your program in `frame()`. `run_inside` and `run_window` are the two ways of running; they call it and nothing else of yours.
3. Run it from an imterm console, and again with `--window`. If both look right and answer the mouse, you are done with the plumbing.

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
- **Touch is a mouse click.** A finger arrives as the left button. A long press and a swipe left or right belong to the console (it takes them and
  tells you the press was cancelled). A swipe up or down is the console's too unless you claim vertical drags (`ImGui_ImplImterm_ClaimVerticalDrags(true)`,
  for a list you scroll by dragging).
- **Draw only when something changed, and sleep otherwise.** The library sends a frame only when it differs, and `WaitEvent(ms)` sleeps until the
  console says something. Pass a short time only while something animates. Over ssh every frame is bytes.
- **Never block the main loop** on the network, a file or a child program: do it in a thread and take the result in `frame()`. The console can
  be reached by a finger at any moment.
- **What cannot cross:** `ImDrawList::AddCallback` and extra OS windows (viewports). A frame holds at most 500 000 vertices, 20 000 draw commands,
  32 textures of at most 4096 x 4096 (these are imterm's limits, `imterm_wire.h`).
- **Pictures** go through `ImGui_ImplImterm_CreateTexture` in the console and your own texture calls in a window: put that behind one small
  interface (imweather's `TextureHost`).
- **Ending:** Ctrl+C or a closed console sets `QuitRequested()`; leave the loop, `Shutdown`, and the terminal is given back. A program that
  crashes cannot take the console down.
- **Options for slow links:** a `--no-aa` style switch (antialiasing off sends about half the points) is worth having; see imweather.
- **Fonts are yours, the size is the host's.** Load your own typeface (the font file is not handed down). `ImGui_ImplImterm_Theme().FONT_SIZE` is the host's
  text size in pixels (0: none given); to match it with Dear ImGui 1.92 or newer, set `style.FontScaleMain = FONT_SIZE / your_font_pixels` in the style hook, as imweather
  does (`run_inside` in its `main.cpp`). Older ImGui makes the font once, before the host has said anything, so it keeps its own size.
- **Run it both ways** and test the logic without ImGui where you can (imweather keeps everything that is not drawing in a library with no
  ImGui in it, and tests that with no window).

## Skinning a command-line program

A program that shows a command-line tool's work in ImGui (buttons and tables in place of typing) is built the same way, with the tool run
by your program:

1. Run the tool as a child process on a pipe (or a pty if it insists on a terminal) in a worker thread; read what it prints there, and write
   what the user did to it.
2. Parse its output into plain data (structs, not text), under a mutex or through a queue, so `frame()` only reads data.
3. Draw the data with stock widgets and, for anything of your own, theme colours; turn a click into the tool's command.
4. If the tool can be asked for machine-readable output (`--json`, `-o`), ask for it; parse as little text as you can.

This is the recommended shape, **not yet proven by a program**: the first one will show what is missing here, and this page should be
corrected from it.

## What is in `imterm_remote/`

`imgui_impl_imterm.h/.cpp` (the library: link it into your program), `imterm_theme.h` (the look: the format, and the functions both sides use),
`imterm_wire.h` (what is sent), `template/` (the starting point), `LICENSE` (MIT: use it in a program of any licence).

The wire is versioned: a program built with an older library still runs in a newer console (it just gets the console's recolouring in corpo mode),
and a program with this library runs in an older console (it keeps its own look).
