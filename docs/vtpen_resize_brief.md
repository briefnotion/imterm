# Brief for a vtpen session: pen mode is decided once and never re-checked on resize

Written 2026-12-09 from a read-only look (code reading plus one imterm test) by the imterm session.  Nothing in vtpen, vtscreen, vtweather
or vtshow was changed.  Please check the claims below against the code before relying on them.

## What was seen

Running vtweather (`--no-color`) and vtshow, in imterm and in other terminals:

- **vtweather:** pen (ReGIS vector) mode is on at start.  Resize the window bigger than it started: pen mode turns **off** (the map goes to letters).
  Resize smaller than it started: pen mode comes **back**, and the drawing sits correctly on the text.
- **vtshow (moon scene):** resize bigger than it started: the vector drawing stays only in the **original area**; the vectors inside it are right.

The user suspected a vtpen bug.  The drawing code looks fine.  What is missing is a way to **re-ask the terminal how big the window is after a resize**.

## Why (from the code)

- `vtweather/src/main.cpp:70` calls `vtw::detect_pen_support(cols, rows)` **once**, which calls `vtpen::probe_terminal(...)` (`src/pen_support.cpp`).
  `pen_support_from` there sets `surface_w = min(cap.max_width or 800, cap.window_w)` and `surface_h` likewise, from the window size **at that moment**.
- Every frame, `main.cpp:202` evaluates `pen_covers(pen_support, view.cols(), view.rows())`, which is
  `cols * cell_w <= surface_w && rows * cell_h <= surface_h`.  With a bigger window `view.cols()` grows, `surface_w` does not: false, pen off.
  Smaller window: true again.  That is exactly the observed behaviour.
- `vtshow/images.h:32-48` (`vtshow_enable_images`) probes once and calls `vtscreen::set_regis_support(cell_w, cell_h, w, h)` once, with
  `w = min(max_width or 800, window_w)`.  The ReGIS screen starts at the top left and is never stretched, so a bigger window leaves the rest uncovered.
- `vtscreen::follow_resize` (`vtscreen/vtscreen.h` about line 2601) only follows the size in **cells**; nothing re-reads pixel sizes or calls
  `set_regis_support` / `set_image_support` again.
- vtpen's own README (section "When the window is resized") already says what a program should do on SIGWINCH: ask for the new cell size
  (`ESC [ 16 t`) and window size, and rebuild.  Neither program does, and vtpen gives no light way to.

Other terminals show the same because the design is the same.  (xterm also caps the ReGIS screen at its `maxGraphicSize`, which is a real limit
past which pen mode can legitimately not cover a very large window.)

## What vtpen is missing

`probe_terminal` (`include/vtpen_probe_posix.h`) is the **startup** probe: it puts the tty in raw mode, writes a dozen questions
(`Probe::questions`, `include/vtpen_probe.h` about line 131), and waits up to a second for the sentinel.  That is wrong for a running full-screen
program, and in a running program the answers would arrive on the **same input stream as the keys**, so the program would see `ESC [ 4 ; h ; w t` as typing.

## Proposed change (vtpen part: small)

1. `Probe::window_questions()` returns `"\x1b[14t\x1b[16t"` (window in pixels, one cell in pixels; maybe also `"\x1b[18t"` for cells).
2. A parser that takes **bytes from a key stream** and pulls the size reports out of them, returning what was found and the bytes that were
   **not** part of a report (so the program can keep treating those as keys).  Replies to match: `ESC [ 4 ; height ; width t`, `ESC [ 6 ; height ; width t`
   (and `ESC [ 8 ; rows ; cols t`).  Split-proof: a reply cut across two reads must not leak into the keys.  Use the same limits and
   garbage rules as `Probe::parse` (`clamp`, ignore the rest).
3. A small result struct (`window_w, window_h, cell_w, cell_h, cols, rows`, each 0 = not answered), maybe a method that updates a
   `Capabilities` copy so `usable()` and the `surface` calculation can be redone.
4. README: replace the vague resize paragraph with the call sequence.
5. Tests next to `tests/vtpen_probe_tests.cpp`: the replies in one piece, split at every byte, mixed with keys (`a`, arrows), garbage and over-long
   numbers, an answer with only one of the two, and a terminal that answers neither.

Keep everything header-only and keep `probe_terminal` and `Probe::questions` as they are.

## The program side (bigger; a separate step, probably in vtscreen)

- On SIGWINCH / `follow_resize` returning true: write `Probe::window_questions()`, read the answers from the key stream with the new parser,
  and when sizes arrived call `set_regis_support(cell_w, cell_h, w, h)` (and `set_image_support`) again with the new numbers.
  Best done once in vtscreen so vtweather and vtshow (and vtmux, which has its own outer-terminal probe) all get it.
- vtweather: `detect_pen_support` is called once and `pen_support` is a local in `main.cpp`; it needs to be refreshed from the new capabilities.
- Expect to **redraw** after the sizes change: the old drawing was laid out in the old units.

## How to test it for real: imterm

imterm (`imterm`, run `./build/imterm`) answers `CSI 14 t` and `CSI 16 t` with sizes that always match its **current** grid, and
it follows what programs were last told (so a program that asks again after a resize gets the new numbers and its old drawing is cleared).
So with a re-ask in place, in imterm: start vtweather `--no-color`, make the window bigger, and pen mode should stay on, up to the ReGIS 800 x 480 plane.
imterm's own headless test (`tests/run.sh`) runs the real vtweather and can be extended to enlarge the window and check that the drawing still covers the grid.

## Out of scope

- The ReGIS drawing code, `Regis::draw` and the `S(A[...])` handling look right; the shrinking case already works.
- Terminals that cannot report pixel sizes at all: they will keep today's behaviour (no re-ask answer: keep the old surface).
