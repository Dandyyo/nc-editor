# Getting started

**English** · [Norsk](Kom-i-gang.md)

## Installing

Download the file for your system from [releases](https://github.com/Dandyyo/ChipHappens/releases).

| System | File | What to do |
|---|---|---|
| Windows | `ChipHappens-X.Y.Z-Windows.exe` | Double-click it. There is no installation. |
| Linux | `ChipHappens-X.Y.Z-Linux.AppImage` | Run `chmod +x` on the file, and start it. |
| Linux without AppImage | `ChipHappens-X.Y.Z-Linux.tar.gz` | Unpack it, and start `chiphappens`. |

The program needs OpenGL 3.3. If the AppImage does not start, `libfuse2` is probably missing. You can then start it like this:

```
./ChipHappens-X.Y.Z-Linux.AppImage --appimage-extract-and-run
```

If you come from NC Editor (2.6.2 or older), your settings are copied the first time you start.

## Language

The program follows the language of your system the first time it starts: Norwegian on a Norwegian system, otherwise English. Change it under **View → Settings → General**, at the top. Settings from a version before 2.10 stay in Norwegian until you change them.

## Your first simulation

The first time, the program opens some examples, so you can try it right away.

1. Drag an NC program into the window, or press <kbd>Ctrl</kbd>+<kbd>O</kbd>.
2. Check at the bottom of the window that the right machine is selected. The program guesses from the code. Choose it yourself if it is wrong. If your machine is not there, you can [make it](Your-own-machines.md).
3. Open **Plot → Stock** and enter the raw stock. **Suggest from the program** gives you a starting point. Correct the dimensions to match the real stock, and press **Save**.
4. Check that **Plot → Solid stock** is on.
5. Open **Plot → Tools …** and see that the tools are read correctly. You should correct rows marked “guessed” or “unknown”.
6. Press <kbd>F5</kbd> to play.
7. Open **Plot → Simulation report**. Click a finding to go to the line.

## Next

- [Stock and solid simulation](Stock-and-solid-simulation.md)
- [Tools in the simulation](Tools-in-the-simulation.md)
- [Checks and simulation report](Checks-and-simulation-report.md)
