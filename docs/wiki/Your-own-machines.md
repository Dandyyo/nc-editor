# Your own machines

**English** · [Norsk](Egne-maskiner.md)

Every machine is a file of its own, and the files are in a folder that the program reads and lists by itself. 28 machines are included. If yours is not there, you make it in a window. You do not need to know programming.

## Choosing a machine

When you open a program, the machine is chosen from the code. Click the machine at the bottom of the window to choose another. They are sorted by manufacturer. The program recognizes Okuma, ordinary milling programs and the four machines that were there before. Haas, Nakamura, DN Solutions and others with Fanuc code look too much alike, so you have to choose those yourself.

If you always use the same machine, you can set it under **View → Settings**. It is then used when the code does not point to another.

## Making your own

**View → Machines**, or **Make or edit a machine …** at the bottom of the menu on the status bar.

![The window for machines](bilder/en/maskiner.png)

1. Choose the machine in the list that is most like yours. If you are not sure, choose **Fanuc lathe C/Y** or **Fanuc machining centre**.
2. Press **Make my own from this**, and give the machine a name.
3. Go through the tabs. Hold the pointer over a field to see what it means. Everything you do not change stays as on the machine you started from.
4. Press **Save the machine**, and then **Use for the program**.
5. Play a program you know well, and see that the path, the speeds and the warnings are right.

The machines that are included cannot be changed or deleted. Your own are marked "mine" in the list.

## The most important fields

If you are short of time, these matter most:

| Field | Where to find the answer | If it is wrong |
|---|---|---|
| Type and control | You know it | The path is wrong |
| G-code system (lathe) | If the programs have `G98`/`G99` for feed, it is A. If they have `G94`/`G95`, it is B | Feed and incremental dimensions are wrong |
| M-codes for the spindles | The M-code list of the machine | False warnings about a spindle standing still or turning the wrong way, and wrong time |
| Highest speed | The data sheet or the plate on the machine | A warning is missing, or comes too early |
| Rapids | The data sheet | The time is wrong |

![Spindles and axes](bilder/en/maskinspindler.png)

On the tab **Spindles and axes** you say which M-code starts which spindle. The code must end in 3 (clockwise) or 4 (counterclockwise). **Live tool when the C-axis is on, otherwise the main spindle** fits when the machine uses M3 for both.

You can set the times later. Time a program you have run, and use **Calibrate** in the [Time report](Time-report.md).

## Codes and snippets

- **Codes:** M- and G-codes that are special for your machine, with an explanation. They are shown in the [Reference](Reference.md), in the suggestions while you type, and when you point at the code. They do not change the simulation.
- **Snippets:** [code snippets](Code-snippets.md) for this machine only, for example a safe start.

## Sharing and importing

A machine is one file. Send it to a colleague, who presses **Import …** in the same window, or puts the file in the folder.

| System | The folder |
|---|---|
| Windows | `%APPDATA%\ChipHappens\maskiner` |
| Linux | `~/.config/chiphappens/maskiner` |

Files you put in the folder appear in the list when you return to the program, or when you press **Read the folder again**. The subfolder `standard` has copies of the machines that are included, to look at and copy from. The program writes them again at every update.

If something is wrong in a file, it is not used. The window shows which field it is, and the other machines work as before. **Delete the machine** moves the file to the subfolder `slettet`, so you can get it back.

## Writing the file yourself

The tab **The file** shows the same as text, and can be edited. A whole machine can be as short as this:

```
{
  "id": "lynx-hall-3",
  "based_on": "fl",
  "name": "Lynx in hall 3",
  "detect": ["LYNX"],
  "spindles": { "max_rpm": { "main": 4500, "tool": 6000 } },
  "time": { "rapX": 30000, "rapZ": 36000 },
  "codes": [ { "code": "M88", "title": "Open hatch" } ]
}
```

With `based_on` you include only what is different. Without it the file must have everything that differs from a simple Fanuc control. Lines with `//` are comments. If you misspell a field, the program says which one, and suggests the right one.

### The fields

| Field | Meaning |
|---|---|
| `id` | Short name with lowercase letters, digits and `-`. The programs remember the machine by this, so do not change it. If it is missing, the file name is used. |
| `based_on` | `id` of the machine it is based on |
| `name`, `maker`, `note`, `source` | Name, manufacturer, note, and where the information is from. Texts can be given in two languages: `{"nb": "…", "en": "…"}` |
| `type` | `lathe`, `turn-mill` (milling head with a B-axis) or `mill` |
| `detect` | Words that make the program choose the machine. All the words on one line must be in the program. |
| `codes` | List with `code`, `title`, `help` and `insert` (what is inserted) |
| `snippets` | List with `name` and `code`. Several lines are written as a list. |
| `chuck_inch` | `main` and `sub`: chuck in inches |
| `lookup` | Headings in the reference with this text are shown only for the machine |

### control

| Field | Meaning |
|---|---|
| `dialect` | `fanuc`, `mazak` or `okuma-osp` |
| `gcode_system` | `A` or `B`. Milling machines must have `B`, lathes with Okuma `A`. |
| `speed_limit` | `G50` or `G92`: the code for the spindle speed limit |
| `axis_order` | The order of the axes in the system variables from #5001, for example `XZCY` |
| `wait_m` | First and last M-code the channels use to wait for each other, `[100, 199]` |
| `speed_in_p` | The tool speed is in P on the M-code (Haas) |
| `g14_sub_spindle` | G14 and G15 swap spindles (Haas) |
| `two_turrets_g109` | Two turrets in the same program |
| `tool_change_g361` | Tool change with G361 and G362 (NTX) |
| `peck_fraction` | G83.5 and G83.6 select the way of drilling (NTX) |
| `g75_drilling` | G75, G77, G78 and G79 are drilling cycles (Mazak) |
| `matrix` | G4 in revolutions and mirroring with M91/M92 (Integrex) |

### axes, spindles and limits

| Field | Meaning |
|---|---|
| `b_zero_angle` | The angle between tool and spindle when B is 0: 0 on Integrex, 90 on NTX |
| `tailstock` | Tailstock |
| `u_is_c2` | U turns the sub spindle |
| `tcp_option` | Shows the choice of whether G43.4 follows the part |
| `start` | M-code and spindle: `{"3": "main", "13": "tool", "103": "sub"}`. `auto` is the live tool when the C-axis is on, otherwise the main spindle. |
| `stop` | The M-code that stops the spindle, written the same way |
| `select_main`, `select_sub` | The M-code that selects the main spindle and the sub spindle |
| `c_axis_off` | M-codes that release the C-axis, `[5, 46]` |
| `tool_codes_known` | `false` when the M-codes for live tools are unknown. The direction is then not checked. |
| `max_rpm` | `tool`, `main` and `sub`. 0 is no check. |
| `limits` | `label`, `b_min`, `b_max`, `y_min` and `y_max` for the button "Fill in for …" in [Axis limits](Axis-limits.md) |

### time

| Field | Meaning |
|---|---|
| `rapX`, `rapY`, `rapZ` | Rapids in mm/min |
| `rapB`, `rapC`, `rotFeed` | Rapids and highest speed during feed for B and C, degrees/min |
| `accRap`, `accFeed` | Acceleration in m/s² |
| `toolChange`, `turret`, `bIndex` | Tool change, turret and B indexing in seconds |
| `spAccMill`, `spAccTurn` | How fast the spindles get up to speed, rpm per second |
| `modeChange`, `mCode`, `extCall` | Mode change, other M-codes and programs that are not open, in seconds |
| `jdev`, `minBlock`, `factor` | Deviation in corners (mm), time per block (ms) and correction of the whole time (%) |

## The machines that are included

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

> [!WARNING]
> Only the Integrex has been compared with a real machine. The others are made from manuals, M-code lists and data sheets, and many speeds and times are estimated. The note in the window says what is uncertain. Check the M-codes against your own machine.

**This is not included:**

- Siemens, Heidenhain and Mazatrol (conversational programs) cannot be read, whatever the machine.
- On milling machines the part stands still. Tables that turn or tilt (A, B and C) are not simulated, and the program warns you.
- Okuma is translated to ordinary G-code before the simulation. LAP, threading, grooving, drilling, CALL and variables are included. What is not included gives a warning. Move, mirror and renumbering are turned off.
- Nakamura: the M-codes for live tools are not known. Enter them from the manual.
