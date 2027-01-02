# Limitations

**English** · [Norsk](Begrensninger.md)

The simulation does not replace a prove-out on the machine. This is worth knowing:

- **Tool dimensions that are not in the program are estimated.** See [Tools in the simulation](Tools-in-the-simulation.md).
- **The milling head and the turret** are not included in the collision check.
- **Chuck and jaws** have typical catalogue dimensions until you correct them.
- **Thread milling** is shown without the thread form.
- **The machines** other than Integrex are made from manuals and data sheets, and have not been tested against real machines. See [Your own machines](Your-own-machines.md).
- **Siemens, Heidenhain and Mazatrol** (conversational programs) cannot be read.
- **Milling machines:** tables that turn or tilt (A, B and C) are not simulated. The program warns you.
- **Okuma OSP** is translated before the simulation. Codes that are not included give a warning. Move, mirror, renumbering and the like are turned off.
- **The time** is calibrated for Integrex only.
- **A line with only an angle** (`A` or `,A` without X and Z, where the next line gives the intersection) is not calculated. The program warns you.
- **Mazak:** rotation of the work offset with G92.5 and mirroring of the B axis (M93) are not simulated. The program warns you.
- **Hole patterns and some cycles on Mazak:** G34.1, G35, G36, G37.1, G68.4, G130 (tornado threading) and G148 are not simulated. The program warns you.
- **Spiral, involute, spline and NURBS** (G2.1, G3.1, G2.2, G3.2, G6.1 and G6.2) and threading with the C axis (G1.1) are shown simplified, as straight lines at feed rate. The program warns you.
- **Shifting and mirroring of the rotary axes:** B and C in G52 and G51.1 are not simulated. The program warns you.
- **Inches (G20):** the toolpath is right, but stock, tools, limits and time are calculated in mm. The program warns you in Checks.
- **Cutting data** in the calculator are typical values.
- **Spindle direction** for rotating tools is not checked in milling mode on NTX.
- **STEP:** files with only finished triangles cannot be opened, and some face types are not read. The model window shows the number.
- **STL files** of the stock can be large, often around 100 MB.

Found a bug? Report it on [GitHub](https://github.com/Dandyyo/ChipHappens/issues). The repository is open to everyone, so do not attach your customer's programs or models.
