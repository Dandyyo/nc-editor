# Kontroll og simuleringsrapport

**Norsk** · [English](Checks-and-simulation-report.md)

## Kontroll

Fanen **Kontroll** i sidepanelet oppdateres mens du skriver. Klikk på et funn for å gå til linjen. Antallet står også i statuslinjen.

![Funn i Kontroll, i margen og på avspillingslinjen](bilder/kontroll.png)

| Merke | Betydning |
|---|---|
| Feil | Må rettes |
| Advarsel | Kan være riktig, men bør kontrolleres |
| Merk | Til opplysning |

Blant det som kontrolleres:

- skrivefeil, hopp og løkker, N-numre som mangler, og underprogram uten M99
- buer der sluttpunktet ikke ligger på sirkelen
- tall uten desimalpunkt, også C og H, og på NTX
- mating uten F, eller mens ingen spindel går. Verktøy som måler med G31, er unntatt.
- spindel som går feil vei for verktøyet
- G96 uten turtallsgrense, og S over det maskinen klarer
- H og D som ikke passer til T
- akser utenfor [endegrensene](Endegrenser.md)
- verktøy som går inn i [kjoks eller bakker](Kjoks-og-bakker.md)

## Velge hva som kontrolleres

Åpne **Plott → Stoppbetingelser**. Nederst slår du kontrollene av og på.

- **Høyeste turtall** settes for fres, hovedspindel og andre spindel. 0 betyr ingen kontroll. Tallene følger [maskinen](Egne-maskiner.md), og for Integrex gjelder de i-450H S. Rett dem for din maskin.
- **Toleranse for buer** er 0,02 mm fra start.
- Et venstreskjærende verktøy bør ha `LH` eller `VENSTRE` i kommentaren. Ellers får du melding når det går med M4.

Varsel om topper i belastningen slår du på i vinduet for [belastning](Belastning.md).

## Simuleringsrapport

**Plott → Simuleringsrapport** går gjennom hele simuleringen og samler funnene:

- feil i simuleringen
- utenfor endebegrensning
- ilgang gjennom emnet, også med bor, stikkstål og gjengestål
- ilgang under Z-grensen
- mating uten F
- advarsler

Klikk på en gruppe for å vise bare den, og på en rad for å gå til linjen.

Rapporten trenger et [emne](Emne-og-solid-simulering.md) for å finne ilgang gjennom materialet. **Ilgang under Z** må slås på under Stoppbetingelser.
