<div align="center">

<img src="cpp/res/chiphappens.png" width="88" alt="">

# ChipHappens

**Write, check and simulate NC programs before they go into the machine.**

For lathes, turn-mills and milling machines from Mazak, DMG Mori, Okuma, Haas, Nakamura-Tome, DN Solutions and others with a Fanuc control. [Make your own machine](https://github.com/Dandyyo/ChipHappens/wiki/Your-own-machines) if yours is missing. One file, no installation, for Windows and Linux. In English and Norwegian.

[User manual](https://github.com/Dandyyo/ChipHappens/wiki) · [Features](#features) · [Machines](#machines) · [Getting started](#getting-started) · [Keyboard shortcuts](#keyboard-shortcuts) · [Accuracy](#accuracy) · [Development](#development) · [Release notes (Norwegian)](cpp/README.md)

🇳🇴 [Norsk bruksanvisning](https://github.com/Dandyyo/ChipHappens/wiki/Forsiden)

</div>

![The main window: the program on the left, and a 3D simulation of an end mill cutting a tilted face](docs/bilder/en/hovedvindu.png)

ChipHappens works through the program block by block, with Macro B, subprograms, cycles and tilted planes. It then removes material from a solid workpiece while you play it. You see what each tool does, how long it takes, and where something is wrong.

## Features

Every function is explained in the [user manual](https://github.com/Dandyyo/ChipHappens/wiki), with pictures and step by step.

### 3D simulation

- Turning, milling, drilling and threading on **[the same workpiece](https://github.com/Dandyyo/ChipHappens/wiki/Stock-and-solid-simulation)**, also when the part moves to spindle 2.
- [Tools](https://github.com/Dandyyo/ChipHappens/wiki/Tools-in-the-simulation) are read from the **comments in the program** (`CNMG 120408`, `PCLNR 2525M12`, `D16 R1`). They can be adjusted, or replaced with one of 339 in the catalog. Turning, grooving and threading inserts can be set at an angle to the base holder, for example 45° with the holder at B45. Common turning holders (PCLNR, DCRNR, DCKNR, boring bars) can be picked from a list, and the programmed point can be the tip or the intersection point of the lines touching the insert in X and Z.
- Warnings about **rapids through the material**, and about neck, shank and holder colliding when the dimensions are given.
- [Playback](https://github.com/Dandyyo/ChipHappens/wiki/Plot-and-playback) can stop at a breakpoint, M0/M1, tool change, axis limit, rapid through the stock or collision with the chuck. Errors and warnings are marked on the playback bar.
- Section view, colour by tool, compensated path (G41/G42), removed volume and air cutting per tool.
- Click a surface on the workpiece, and the cursor goes to the line that made it.

<p align="center"><img src="docs/bilder/en/fire-visninger.png" width="620" alt="XY, 3D, ZX and YZ at once, with a section and one colour per tool"></p>

### Measuring, clamping and load

- **[Measuring](https://github.com/Dandyyo/ChipHappens/wiki/Measuring)** of distance, diameter, angle and depth on the workpiece and in the toolpath. The pointer snaps to corners and edges.
- **[Chuck and jaws](https://github.com/Dandyyo/ChipHappens/wiki/Chuck-and-jaws)** (8", 10", 12", 15" or custom dimensions) on both spindles, with soft, hard or pie jaws you can position yourself, checked against tool and holder.
- **[Tool load](https://github.com/Dandyyo/ChipHappens/wiki/Tool-load)** along the program: chip thickness, chip cross section, removal rate, stepover and depth of cut, with a list of peaks.

![Chuck with soft jaws around the workpiece](docs/wiki/bilder/en/kjoks.png)

### Checks before you run

- **[Checks](https://github.com/Dandyyo/ChipHappens/wiki/Checks-and-simulation-report)** while you type: typing errors, jumps, arcs, missing feed and decimal points.
- A spindle turning the wrong way for the tool, G96 without a spindle speed limit, S above the maximum, and H or D that does not match T.
- **[Axis limits](https://github.com/Dandyyo/ChipHappens/wiki/Axis-limits)** for X, Y, Z, B and C, turned on and off one by one.
- **Simulation report** that collects all findings. Click a finding to go to the line.

### Comparing with a CAD model

Open a **STEP** or **STL** file, and the program finds the position and [colours the workpiece by deviation](https://github.com/Dandyyo/ChipHappens/wiki/Comparing-with-a-CAD-model). Green is within tolerance, blue is material left, and red is overcut. You can go straight to the line that cut too deep.

![Deviation from the model: the tilted face is red because it is milled too deep](docs/bilder/en/avvik.png)

*In this example the tilted face is milled 1 mm too deep on purpose.*

### Macro debugger

Step through [Macro B line by line](https://github.com/Dandyyo/ChipHappens/wiki/Macro-debugger), in and out of subprograms. Watch variables and expressions, and stop when a value changes or a condition becomes true.

![The macro debugger with call stack and watched variables](docs/bilder/en/feilsoker.png)

### Editing

- **[NC assistant](https://github.com/Dandyyo/ChipHappens/wiki/NC-assistant)** that explains every word on the line, and a **[cycle wizard](https://github.com/Dandyyo/ChipHappens/wiki/Cycle-wizard)** to fill in and change cycles.
- **[Move, mirror, rotate and scale](https://github.com/Dandyyo/ChipHappens/wiki/Editing-code)** a selection of the code, swap or remove addresses, and convert R to I/J/K and G90 to G91, both ways.
- Renumbering, changing many values at once, [code snippets](https://github.com/Dandyyo/ChipHappens/wiki/Code-snippets) and folding of operations.
- [Bookmarks, navigator and search in all open files](https://github.com/Dandyyo/ChipHappens/wiki/Finding-your-way), and a minimap beside the code.
- **[Reference](https://github.com/Dandyyo/ChipHappens/wiki/Reference)** for G and M codes, Macro B and variables for the machine you have chosen.
- **[Two programs side by side](https://github.com/Dandyyo/ChipHappens/wiki/Comparing-programs)**, with the differences marked and copying both ways.
- **[History](https://github.com/Dandyyo/ChipHappens/wiki/Files-history-and-job-info):** every save is kept, so you can go back to an earlier version.

![Two revisions of the same program side by side, with the differences marked](docs/bilder/en/sammenlign.png)

### Cutting data, time and transfer

- **[Calculator](https://github.com/Dandyyo/ChipHappens/wiki/Calculator)** for spindle speed, feed, chip thickness, stepover, power and surface roughness (Ra). It can take numbers from the program.
- **[Time report](https://github.com/Dandyyo/ChipHappens/wiki/Time-report)** per tool, with acceleration, tool changes and spindle starts.
- **[Timeline for two channels](https://github.com/Dandyyo/ChipHappens/wiki/Two-channels)** that shows waiting and bottlenecks.
- **[Setup sheet](https://github.com/Dandyyo/ChipHappens/wiki/Setup-sheet)** for printing, with tool list, work offsets, stock, times and an image of the plot.
- **[Transfer](https://github.com/Dandyyo/ChipHappens/wiki/Transfer-to-machine)** through a network folder or USB drive, with file name, line endings and character set per machine.

## Machines

28 machines are included:

| Manufacturer | Lathe and turn-mill | Milling machine |
|---|---|---|
| Mazak | Integrex, QuickTurn C/Y | VCN, HCN, Variaxis |
| DMG Mori | NTX, NLX | CMX V (Fanuc), NVX, NHX |
| Okuma | LB / Genos L, LU, Multus | Genos M |
| Haas | ST, DS | VF, UMC |
| Nakamura-Tome | WT, AS, NTRX / Super NTX | |
| DN Solutions (Doosan) | Puma, Puma TT | DNM |
| Brother | | Speedio |
| Fanuc, all makes | Fanuc lathe C/Y and two axes | Fanuc machining centre |

You choose the machine at the bottom of the window.

**[Make your own](https://github.com/Dandyyo/ChipHappens/wiki/Your-own-machines)** under **View → Machines**: start from the one most like yours, and fill in M-codes, speeds and times. Every machine is one file in a folder the program reads by itself, so it is easy to share. No programming is needed.

> [!NOTE]
> Only the Integrex has been compared with a real machine. The others are made from manuals, M-code lists and data sheets, and many speeds and times are estimated. Tables that turn or tilt on milling machines are not simulated. Siemens, Heidenhain and Mazatrol programs cannot be read.

Examples you can open: [Integrex](cpp/tests/eksempler/eksempel-integrex.eia), [NTX](cpp/tests/eksempler/eksempel-ntx.nc), [Fanuc lathe](cpp/tests/eksempler/eksempel-aksel.nc), [QuickTurn](cpp/tests/eksempler/eksempel-quickturn.nc), [Okuma](cpp/tests/eksempler/eksempel-okuma.min) and [milling machine](cpp/tests/eksempler/eksempel-fres.nc). The examples have Norwegian comments. The first time the program starts in English, it opens the same examples with English comments.

## Getting started

### Starting the program

| System | File | What to do |
|---|---|---|
| Windows | `ChipHappens-X.Y.Z-Windows.exe` | Double-click it. |
| Linux | `ChipHappens-X.Y.Z-Linux.AppImage` | Run `chmod +x` on the file, and start it. |
| Linux without AppImage | `ChipHappens-X.Y.Z-Linux.tar.gz` | Unpack it, and start `chiphappens`. |

The program needs OpenGL 3.3. Finished files are under [releases](../../releases), or you can [build them yourself](#development). Up to and including 2.6.2 the program was called NC Editor, and the files there begin with `NC-Editor-`.

<details>
<summary>AppImage does not start?</summary>

AppImage needs `libfuse2`. Without it you can start like this:

```
./ChipHappens-X.Y.Z-Linux.AppImage --appimage-extract-and-run
```

</details>

### Language

The program starts in Norwegian on a Norwegian system, otherwise in English. Change it under **View → Settings** (**Vis → Innstillinger** in Norwegian), at the top.

### Your first simulation

1. Drag an NC program into the window, or press <kbd>Ctrl</kbd>+<kbd>O</kbd>.
2. Check that the right machine is selected at the bottom.
3. Open **Plot → Stock** and enter the raw stock. **Suggest from the program** gives you a starting point; check the dimensions.
4. Check that **Plot → Solid stock** is on, and press <kbd>F5</kbd> to play.
5. Open **Plot → Simulation report** to see all findings. Click a finding to go to the line.

You find more help in the [user manual](https://github.com/Dandyyo/ChipHappens/wiki).

## Keyboard shortcuts

| Key | What it does |
|---|---|
| <kbd>F5</kbd> | Play / pause |
| <kbd>F10</kbd> / <kbd>Shift</kbd>+<kbd>F10</kbd> | One block forward / back |
| <kbd>F2</kbd> | NC assistant for the line |
| <kbd>F9</kbd> | Cycle wizard |
| <kbd>F11</kbd> | Macro debugger |
| <kbd>F7</kbd> / <kbd>Shift</kbd>+<kbd>F7</kbd> | Next / previous difference |
| <kbd>F12</kbd> | Go to GOTO target, macro or where the variable is set |
| <kbd>Alt</kbd>+<kbd>↓</kbd> / <kbd>Alt</kbd>+<kbd>↑</kbd> | Next / previous tool change |
| <kbd>Ctrl</kbd>+<kbd>G</kbd> | Go to line, N, T, O or text |
| <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>F</kbd> | Search in all open programs |
| <kbd>Ctrl</kbd>+<kbd>B</kbd> / <kbd>F8</kbd> | Bookmark on/off / next bookmark |
| <kbd>Ctrl</kbd>+<kbd>J</kbd> | Insert code snippet |

The whole list is under **View → Keyboard shortcuts** and in the [wiki](https://github.com/Dandyyo/ChipHappens/wiki/Keyboard-shortcuts).

## Accuracy

**Time:** a real Integrex program was calculated to 1:18:41. The machine used 1 h 18 min. The time model is calibrated against this program, and for Integrex only. For the other machines the time is an estimate.

**Shape:** the share of the surfaces that lay within 0.1 mm of the CAD model, measured on open parts with version 2.3:

| Part | Within 0.1 mm |
|---|---:|
| [NIST](https://github.com/usnistgov/smstestbed) 827-9999-904, side 1 | 100.0 % |
| NIST 827-9999-904, side 2 | 99.4 % |
| [nc2sc](https://github.com/mkinney/nc2sc) first-part | 99.9 % |
| nc2sc bracket | 100.0 % |
| nc2sc part4 (16,700 lines) | 94.5 % |

The measurement covers surfaces seen from above, without points right at the edges.

> [!WARNING]
> The simulation does not replace a prove-out on the machine. Tool dimensions that are not in the program are estimated, and thread milling is shown without the thread form. Check stock, work offsets and tools before you run.

## Development

The program is written in C++17 with Dear ImGui, GLFW and OpenGL 3.3. Comments in the code and commit messages are in Norwegian. On Ubuntu, Debian or WSL:

```bash
./oppsett.sh                 # installs what is needed
cd cpp
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C build
build/chiphappens tests/eksempler/eksempel-integrex.eia
```

| Command in `cpp/` | What it does |
|---|---|
| `tests/kjor.sh` | Tests the engine, examples, STEP reader and playback (a few minutes) |
| `tests/kjor.sh alt` | All the tests, including fuzzing and the interface with memory checks |
| `./build-windows.sh` | Builds `chiphappens.exe` from Linux |
| `./build-linux.sh` | Builds for Linux, including older distributions |
| `./build-release.sh` | Makes all the packages in `ut/` |

The engine can also be used from the command line. This prints the time per tool (in Norwegian):

```bash
build/nccli --file tests/eksempler/eksempel-integrex.eia --tools
```

### Adding a standard machine

One JSON file in [`cpp/data/maskiner`](cpp/data/maskiner), in the same format as your own machines. Then run `python3 tools/embed.py` and `tests/kjor.sh maskiner`, which says what is missing. Write where the numbers come from in `source`, and what is estimated in `note`.

### Translating

The Norwegian texts are in the code, inside `tr("…")`. The English ones are in [`cpp/data/en.json`](cpp/data/en.json), with the Norwegian text as the key. Run `python3 tools/embed.py` in `cpp/` after a change, and `python3 tests/sprak.py` to see whether anything is missing.

### Folders

| Folder | Contents |
|---|---|
| [`cpp/`](cpp) | The program. All new work happens here. |
| [`cpp/src/engine/`](cpp/src/engine) | Parsing, Macro B, moves, analysis and time model |
| [`cpp/src/ui/`](cpp/src/ui) | Interface, solid stock, tools and CAD models |
| [`cpp/tests/`](cpp/tests) | Tests and example programs |
| [`docs/wiki/`](docs/wiki) | The source of the wiki, in English and Norwegian. `docs/wiki/publiser.sh` publishes it. |
| [`app/`](app), [`test/`](test) | The JavaScript version 1.5.3, which the engine is tested against |
| [`desktop/`](desktop) | The old Electron shell, not in use ([README for 1.x](README-1.x.md), Norwegian) |

> [!IMPORTANT]
> Your own NC programs and models must not go into git. Put them in `testdata/privat/`, which git ignores.

Architecture, working rules and known limitations are in [CLAUDE.md](CLAUDE.md) (Norwegian).

## License

ChipHappens is free software under [GPL-3.0](LICENSE). You may use, change and share the program. If you pass it on, also in changed form, the source code must come with it under the same license. The program comes without any warranty.

### Third party

[Dear ImGui](https://github.com/ocornut/imgui), [GLFW](https://github.com/glfw/glfw), [nlohmann/json](https://github.com/nlohmann/json) and [portable-file-dialogs](https://github.com/samhocevar/portable-file-dialogs). The fonts are Barlow and JetBrains Mono, and the icons are from Lucide. These have their own licenses.
