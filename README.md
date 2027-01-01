# MiniFix

Free, open-source and lightweight gaming tools for Windows 11: mouse macro, keyboard macro, Anti-AFK and Auto-Farm, together in one small program.

[Türkçe](README.tr.md)

> **Some online games and servers forbid macros and may ban your account.** Check the rules of the game before you use MiniFix. MiniFix does not hide itself from anti-cheat software and never will.

## Tools

- **Mouse macro**: clicks the left, right or middle button 5 to 100 times per second, or keeps it held down (off every time MiniFix starts). Manual mode adds exact speed, press share, varying speed and a click limit.
- **Keyboard macro**: records keys and clicks, lets you edit every action and its delay, and plays the macro once, a set number of times, while a key is held, or until you press again.
- **Anti-AFK**: repeats your own list of key presses, clicks, mouse moves and waits, by count, by time or without a limit.
- **Auto-Farm**: sends clicks, keys and mouse moves to a second game while you play another one. Each step can hold a button or key for as long as you choose and then wait, for example to break a block and wait for the next one. **Hold** simply keeps one button or key down until you stop it, for example on a cobblestone generator. **Field** harvests and replants a Minecraft field of up to 32 x 32 blocks at walking speed and goes on where it stopped (Minecraft Java 1.13 or newer). It can also only break the crops, or only pick up what lies on the ground, and you choose how many slots hold seeds. Your mouse and the game in front are not touched. It does not work in every game, so press **Try** first. The game must stay open on the screen, not minimized. Minecraft pauses itself when you switch to another window: press F3 and P together in the game to turn that off, or use our free mod [No Pause Menu](https://www.curseforge.com/minecraft/mc-mods/no-pause-menu) (Fabric).

Also in the program:

- **Window lock**: the first three tools only work in the game you choose. It is off every time MiniFix starts; your chosen game is remembered.
- **Panic key**: stops everything at once and releases held keys. It is F9 until you choose another.
- **Sounds**: a short sound when a tool turns on or off, ours or your own file. Off until you turn it on.
- **Profiles**: one for each game, with import and export.
- **Devices**: choose which mouse or keyboard may start macros.
- English, Turkish, Spanish and Russian, dark and light theme, six accent colors.

## Installing

MiniFix needs 64-bit Windows 11. Download it from the [releases page](https://github.com/volins96/MiniFix/releases/latest). There are two files:

- `MiniFix-Setup.exe` installs it for your user account. No administrator rights needed.
- `MiniFix.exe` runs without installing. To keep the settings next to it, for example on a USB stick, create an empty file named `portable.txt` in the same folder.

The files are not signed, so Windows may show an "unknown publisher" warning the first time.

## Good to know

- Macros never click inside the MiniFix window. Press Start, then switch to your game.
- If a game runs as administrator, Windows blocks input from normal programs. MiniFix tells you when that happens. Start MiniFix as administrator too.
- While a tool is working, Windows does not go to sleep by itself.
- Settings are kept twice. If the file is damaged, MiniFix restores the backup and tells you.
- Closing the window keeps MiniFix running next to the clock. Right-click its icon to exit.
- Once a day MiniFix asks GitHub whether there is a new version. It sends nothing else, and it never updates itself.

## Building

With Visual Studio 2022:

```
cmake -B build
cmake --build build --config Release
```

On Linux with MinGW-w64:

```
cmake -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake-mingw.cmake
cmake --build build
```

`core_tests` checks settings and calculations. `input_tests` and `ui_tour` send real clicks and keys to the desktop, so leave the mouse alone while they run.

New tools are easy to add: see [docs/ADDING_A_TOOL.md](docs/ADDING_A_TOOL.md).

## License

The code is licensed under the [GPL-3.0](LICENSE). The MiniFix name and logo are not covered by it and may not be used without permission: see [TRADEMARK.md](TRADEMARK.md).
