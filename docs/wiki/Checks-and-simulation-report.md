# Checks and simulation report

**English** · [Norsk](Kontroll-og-simuleringsrapport.md)

## Checks

The **Checks** tab in the side panel is updated while you type. Click a finding to go to the line. The count is also shown in the status bar.

![Findings in Checks, in the margin and on the playback bar](bilder/en/kontroll.png)

| Mark | Meaning |
|---|---|
| Error | Must be corrected |
| Warning | May be right, but should be checked |
| Note | For information |

Some of what is checked:

- typing errors, jumps and loops, missing N numbers, and subprograms without M99
- arcs where the end point is not on the circle
- numbers without a decimal point, also C and H, and on NTX
- feed without F, or while no spindle is running. Tools that measure with G31 are exempt.
- a spindle turning the wrong way for the tool
- G96 without a spindle speed limit, and S above what the machine can do
- H and D that do not match T
- axes outside the [axis limits](Axis-limits.md)
- tools entering the [chuck or jaws](Chuck-and-jaws.md)

## Choosing what is checked

Open **Plot → Stop conditions**. At the bottom you turn the checks on and off.

- **Highest spindle speed** is set for milling, main spindle and second spindle. 0 means no check. The numbers follow [the machine](Your-own-machines.md), and for Integrex they apply to the i-450H S. Correct them for your machine.
- **Tolerance for arcs** is 0.02 mm by default.
- A left-hand cutting tool should have `LH` or `LEFT` in the comment. Otherwise you are warned when it runs with M4.

You turn on warnings about load peaks in the [tool load](Tool-load.md) window.

## Simulation report

**Plot → Simulation report** goes through the whole simulation and collects the findings:

- errors in the simulation
- outside axis limit
- rapid through the stock, also with drills, grooving tools and threading tools
- rapid below the Z limit
- feed without F
- warnings

Click a group to show only that one, and a row to go to the line.

The report needs a [stock](Stock-and-solid-simulation.md) to find rapids through the material. **Rapid below Z** must be turned on under Stop conditions.
