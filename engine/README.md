# engine: vtmux's terminal emulator (generation 3 of the imterm engine)

Vendored from vtmux (https://github.com/briefnotion/vtmux, commit 6daae1d): `src/vtparser.*` (parser), `src/emulator.*` (the screen in memory),
`src/width.*`, `src/pictures.h`, with the tests that cover them, and `vtscreen/vtscreen.h` at the version vtmux pins (de41d2e).
vtmux is GPL-3.0 (`LICENSE-vtmux`).

The layout mirrors vtmux (`src/`, `tests/`, `vtscreen/`) so that its tests run unchanged and files can be compared with `diff`.

Changes made here are marked `imterm:` in the source.  Everything else is vtmux's.

    engine/tests/run_tests.sh              # the vendored tests, with the sanitizers
