# Adding a tool

Every tool has the same three parts. The mouse macro is the shortest example to copy.

1. **Settings** (`src/core/model.h` and `model.cpp`): add a struct for the options of the tool, put it in `Profile`, and read and write it in `readProfile` and `profileJson`. Limit every number while reading, because profiles come from other people.
2. **Work** (`src/tools/`): derive a class from `Runner` and implement `step()`. One call does one click or one loop. Use only `press`, `release`, `moveMouse` and `wait` of the base class. They take care of the window lock, the panic key and of releasing held keys. When `interrupted()` is true, return. Add a `make...` function to `runner.h` and the file to `CMakeLists.txt`.
3. **Page** (`src/ui/pages.cpp`): add a function that draws the page, a value in `App::Page`, a case in `App::frame` and a card in `App::sidebar`.

Then connect them in `src/engine.h` and `engine.cpp`: a value in `Tool`, a higher `kToolCount`, a case in `Engine::make` and `Engine::fingerprint`, and its shortcut in `Engine::configure`.

Texts go to `src/core/strings.inc` in all four languages. Finish with a test in `tests/input_tests.cpp`.

## Rules

- No features that hide MiniFix from anti-cheat software.
- An idle tool uses no processor time: no polling, no timers.
- Tools that games may forbid show a warning on their page.
