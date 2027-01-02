# Begrensninger

**Norsk** · [English](Limitations.md)

Simuleringen erstatter ikke innkjøring på maskinen. Dette bør du vite:

- **Verktøymål som ikke står i programmet, anslås.** Se [Verktøy i simuleringen](Verktøy-i-simuleringen.md).
- **Fresehodet og revolveren** er ikke med i kollisjonskontrollen.
- **Kjoks og bakker** har typiske katalogmål til du retter dem.
- **Gjengefresing** vises uten gjengeform.
- **Maskinene** utenom Integrex er laget ut fra håndbøker og datablad, og er ikke prøvd mot virkelige maskiner. Se [Egne maskiner](Egne-maskiner.md).
- **Siemens, Heidenhain og Mazatrol** (dialogprogrammer) kan ikke leses.
- **Fresemaskiner:** bord som dreier eller vipper (A, B og C), er ikke med i simuleringen. Programmet varsler.
- **Okuma OSP** oversettes før simuleringen. Koder som ikke er med, gir et varsel. Flytt, speil, omnummerering og lignende er slått av.
- **Tiden** er kalibrert bare for Integrex.
- **Linje med bare vinkel** (`A` eller `,A` uten X og Z, der neste linje gir krysningspunktet) regnes ikke ut. Programmet varsler.
- **Mazak:** dreiing av nullpunktet med G92.5 og speiling av B-aksen (M93) er ikke med i simuleringen. Programmet varsler.
- **Hullmønster og enkelte sykluser på Mazak:** G34.1, G35, G36, G37.1, G68.4, G130 (tornadogjenging) og G148 er ikke med i simuleringen. Programmet varsler.
- **Spiral, evolvent, spline og NURBS** (G2.1, G3.1, G2.2, G3.2, G6.1 og G6.2) og gjenging med C-aksen (G1.1) vises forenklet, som rette linjer med mating. Programmet varsler.
- **Forskyvning og speiling av rundaksene:** B og C i G52 og G51.1 er ikke med i simuleringen. Programmet varsler.
- **Tommer (G20):** banen blir riktig, men emne, verktøy, grenser og tid regnes i mm. Programmet varsler i Kontroll.
- **Skjæredata** i kalkulatoren er typiske verdier.
- **Spindelretning** for roterende verktøy kontrolleres ikke i fresemodus på NTX.
- **STEP:** filer med bare ferdige trekanter kan ikke åpnes, og enkelte flatetyper leses ikke. Modellvinduet viser antallet.
- **STL-filer** av emnet kan bli store, gjerne rundt 100 MB.

Fant du en feil? Meld den på [GitHub](https://github.com/Dandyyo/ChipHappens/issues). Repoet er åpent for alle, så ikke legg ved kundens programmer eller modeller.
