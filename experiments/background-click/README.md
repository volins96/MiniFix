# Background click trial

A small program, separate from MiniFix, that answers one question: does a game react to clicks while another game is in front?

The user picks a window and a spot, then switches to the main game. After 3 seconds the program posts 10 clicks or key presses to the picked window with `PostMessage`. It never moves the mouse, never changes the active window during a trial, never touches the game's process and does not hide itself. Games that read the mouse directly ignore these messages, and then the answer is simply no.

```
cmake -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=mingw.cmake
cmake --build build
build/trial_test.exe build/MiniFix-ArkaPlanDenemesi.exe
```

`trial_test` sends real input to the desktop, so leave the mouse alone while it runs.
