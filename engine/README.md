# engine: vtmux's terminal emulator (generation 3 of the imterm engine)

Vendored from vtmux (https://github.com/briefnotion/vtmux, commit 6daae1d): `src/vtparser.*` (parser), `src/emulator.*` (the screen in memory),
`src/width.*`, `src/pictures.h`, with the tests that cover them, and `vtscreen/vtscreen.h` at the version vtmux pins (de41d2e).
vtmux's own repository is GPL-3.0; its author releases this copy under imterm's MIT licence (`../LICENSE`).

The layout mirrors vtmux (`src/`, `tests/`, `vtscreen/`) so that its tests run unchanged and files can be compared with `diff`.

Changes made here are marked `imterm:` in the source.  Everything else is vtmux's.  They are: a listener for ReGIS, a mark where a line ran on,
and for the ImGui layer a DCS string with final `i` (up to 8 MiB) and a short APC string (`ESC _ I ? ESC \\`), both passed to the listener only
after `Emulator::set_layer(true)`.  The tests for them are in `tests/parser_tests.cpp` and `tests/imterm_tests.cpp`.

    engine/tests/run_tests.sh              # the vendored tests, with the sanitizers
