# Egne maskiner

**Norsk** · [English](Your-own-machines.md)

Hver maskin er en egen fil, og filene ligger i en mappe som programmet leser og viser i listen av seg selv. 28 maskiner følger med. Finner du ikke din, lager du den i et vindu. Du trenger ikke å kunne programmere.

## Velge maskin

Når du åpner et program, velges maskinen ut fra koden. Klikk på maskinen nederst i vinduet for å velge en annen. De står etter produsent. Programmet kjenner igjen Okuma, vanlige freseprogrammer og de fire maskinene som var med fra før. Haas, Nakamura, DN Solutions og andre med Fanuc-kode ligner for mye på hverandre, så dem må du velge selv.

Bruker du alltid den samme maskinen, kan du sette den under **Vis → Innstillinger**. Da brukes den når koden ikke avslører noe annet.

## Lage din egen

**Vis → Maskiner**, eller **Lag eller endre maskin …** nederst i menyen på statuslinjen.

![Vinduet for maskiner](bilder/maskiner.png)

1. Velg den maskinen i listen som ligner mest på din. Er du usikker, velg **Fanuc dreiebenk C/Y** eller **Fanuc fresemaskin**.
2. Trykk **Lag egen ut fra denne**, og gi maskinen et navn.
3. Gå gjennom fanene. Hold pekeren over et felt for å se hva det betyr. Alt du ikke endrer, blir som på maskinen du begynte med.
4. Trykk **Lagre maskinen**, og så **Bruk på programmet**.
5. Spill av et program du kjenner fra før, og se at banen, turtallet og varslene stemmer.

Standardmaskinene kan ikke endres eller slettes. Dine egne er merket «egen» i listen.

## Det viktigste å fylle ut

Har du dårlig tid, er det disse som betyr mest:

| Felt | Hvor du finner svaret | Hvis det er feil |
|---|---|---|
| Type og styring | Du vet det | Banen blir feil |
| G-kodesystem (dreiebenk) | Står det `G98`/`G99` for mating i programmene, er det A. Står det `G94`/`G95`, er det B | Mating og inkrementelle mål blir feil |
| M-koder for spindlene | M-kodelisten til maskinen | Falske varsler om spindel som står eller går feil vei, og feil tid |
| Høyeste turtall | Databladet eller skiltet på maskinen | Varsel mangler, eller kommer for tidlig |
| Ilgang | Databladet | Tiden blir feil |

![Spindler og akser](bilder/maskinspindler.png)

På fanen **Spindler og akser** sier du hvilken M-kode som starter hvilken spindel. Koden må slutte på 3 (med klokken) eller 4 (mot klokken). **Roterende verktøy når C-aksen er på, ellers hovedspindelen** passer når maskinen bruker M3 til begge.

Tidene kan du stille inn senere. Mål tiden på et program du har kjørt, og bruk **Kalibrer** i [Tidsrapport](Tidsrapport.md).

## Koder og snutter

- **Koder:** M- og G-koder som er spesielle for maskinen din, med forklaring. De vises i [Oppslag](Oppslag.md), i forslagene mens du skriver, og når du peker på koden. De endrer ikke simuleringen.
- **Snutter:** [kodesnutter](Kodesnutter.md) som bare gjelder denne maskinen, for eksempel sikker start.

## Dele og hente inn

En maskin er én fil. Send den til en kollega, som trykker **Hent inn …** i samme vindu, eller legger filen i mappen selv.

| System | Mappen |
|---|---|
| Windows | `%APPDATA%\ChipHappens\maskiner` |
| Linux | `~/.config/chiphappens/maskiner` |

Filer du legger i mappen, kommer i listen når du går tilbake til programmet, eller når du trykker **Les mappen på nytt**. Undermappen `standard` har kopier av maskinene som følger med, til å se på og kopiere fra. Programmet skriver dem på nytt ved hver oppdatering.

Er det noe galt i en fil, brukes den ikke. Vinduet viser hvilket felt det gjelder, og de andre maskinene virker som før. **Slett maskinen** flytter filen til undermappen `slettet`, så den kan hentes tilbake.

## Skrive filen selv

Fanen **Filen** viser det samme som tekst, og kan redigeres. En hel maskin kan være så kort som dette:

```
{
  "id": "lynx-hall-3",
  "based_on": "fl",
  "name": "Lynx i hall 3",
  "detect": ["LYNX"],
  "spindles": { "max_rpm": { "main": 4500, "tool": 6000 } },
  "time": { "rapX": 30000, "rapZ": 36000 },
  "codes": [ { "code": "M88", "title": "Luke opp" } ]
}
```

Med `based_on` tar du bare med det som er annerledes. Uten den må filen ha alt som ikke skal være likt en enkel Fanuc-styring. Linjer med `//` er kommentarer. Skriver du et felt feil, sier programmet hvilket, og foreslår det riktige.

### Feltene

| Felt | Betydning |
|---|---|
| `id` | Kort navn med små bokstaver, tall og `-`. Programmene husker maskinen på dette, så ikke endre det. Mangler det, brukes filnavnet. |
| `based_on` | `id` til maskinen den bygger på |
| `name`, `maker`, `note`, `source` | Navn, produsent, merknad, og hvor opplysningene er fra. Tekster kan gis på to språk: `{"nb": "…", "en": "…"}` |
| `type` | `lathe` (dreiebenk), `turn-mill` (fresehode med B-akse) eller `mill` (fresemaskin) |
| `detect` | Ord som gjør at maskinen velges. Alle ordene på én linje må finnes i programmet. |
| `codes` | Liste med `code`, `title`, `help` og `insert` (det som settes inn) |
| `snippets` | Liste med `name` og `code`. Flere linjer skrives som en liste. |
| `chuck_inch` | `main` og `sub`: kjoks i tommer |
| `lookup` | Overskrifter i oppslaget med denne teksten vises bare for maskinen |

### control

| Felt | Betydning |
|---|---|
| `dialect` | `fanuc`, `mazak` eller `okuma-osp` |
| `gcode_system` | `A` eller `B`. Fresemaskiner skal ha `B`, dreiebenker med Okuma `A`. |
| `speed_limit` | `G50` eller `G92`: koden for turtallsgrensen |
| `axis_order` | Rekkefølgen på aksene i systemvariablene fra #5001, for eksempel `XZCY` |
| `wait_m` | Første og siste M-kode kanalene venter på hverandre med, `[100, 199]` |
| `speed_in_p` | Turtallet til verktøyet står i P på M-koden (Haas) |
| `g14_sub_spindle` | G14 og G15 bytter spindel (Haas) |
| `two_turrets_g109` | To revolvere i samme program |
| `tool_change_g361` | Verktøyskifte med G361 og G362 (NTX) |
| `peck_fraction` | G83.5 og G83.6 velger boremåte (NTX) |
| `g75_drilling` | G75, G77, G78 og G79 er borsykluser (Mazak) |
| `matrix` | G4 i omdreininger og speiling med M91/M92 (Integrex) |

### axes, spindles og limits

| Felt | Betydning |
|---|---|
| `b_zero_angle` | Vinkelen mellom verktøy og spindel når B er 0: 0 på Integrex, 90 på NTX |
| `tailstock` | Bakdokke |
| `u_is_c2` | U dreier andre spindel |
| `tcp_option` | Viser valget om G43.4 følger delen |
| `start` | M-kode og spindel: `{"3": "main", "13": "tool", "103": "sub"}`. `auto` er roterende verktøy når C-aksen er på, ellers hovedspindelen. |
| `stop` | M-koden som stopper spindelen, skrevet på samme måte |
| `select_main`, `select_sub` | M-koden som velger hovedspindel og andre spindel |
| `c_axis_off` | M-koder som slipper C-aksen, `[5, 46]` |
| `tool_codes_known` | `false` når M-kodene for roterende verktøy er ukjente. Da kontrolleres ikke retningen. |
| `max_rpm` | `tool`, `main` og `sub`. 0 er ingen kontroll. |
| `limits` | `label`, `b_min`, `b_max`, `y_min` og `y_max` til knappen «Fyll inn for …» i [Endegrenser](Endegrenser.md) |

### time

| Felt | Betydning |
|---|---|
| `rapX`, `rapY`, `rapZ` | Ilgang i mm/min |
| `rapB`, `rapC`, `rotFeed` | Ilgang og største fart under mating for B og C, grader/min |
| `accRap`, `accFeed` | Akselerasjon i m/s² |
| `toolChange`, `turret`, `bIndex` | Verktøyskifte, revolver og B-indeksering i sekunder |
| `spAccMill`, `spAccTurn` | Hvor fort spindlene kommer opp i fart, o/min per sekund |
| `modeChange`, `mCode`, `extCall` | Modusbytte, andre M-koder og program som ikke er åpnet, i sekunder |
| `jdev`, `minBlock`, `factor` | Avvik i hjørner (mm), tid per blokk (ms) og korreksjon på hele tiden (%) |

## Maskinene som følger med

| Produsent | Dreiebenk og turn-mill | Fresemaskin |
|---|---|---|
| Mazak | Integrex, QuickTurn C/Y | VCN, HCN, Variaxis |
| DMG Mori | NTX, NLX | CMX V (Fanuc), NVX, NHX |
| Okuma | LB / Genos L, LU, Multus | Genos M |
| Haas | ST, DS | VF, UMC |
| Nakamura-Tome | WT, AS, NTRX / Super NTX | |
| DN Solutions (Doosan) | Puma, Puma TT | DNM |
| Brother | | Speedio |
| Fanuc, alle merker | Fanuc dreiebenk C/Y og to akser | Fanuc fresemaskin |

> [!WARNING]
> Bare Integrex er sammenlignet med en virkelig maskin. De andre er laget ut fra håndbøker, M-kodelister og datablad, og mange turtall og tider er anslått. Merknaden i vinduet sier hva som er usikkert. Kontroller M-kodene mot din egen maskin.

**Dette er ikke med:**

- Siemens, Heidenhain og Mazatrol (dialogprogrammer) kan ikke leses, uansett maskin.
- På fresemaskiner står delen stille. Bord som dreier eller vipper (A, B og C), er ikke med i simuleringen, og programmet varsler.
- Okuma oversettes til vanlig G-kode før simuleringen. LAP, gjenging, sporstikking, boring, CALL og variabler er med. Det som ikke er med, gir et varsel. Flytt, speil og omnummerering er slått av.
- Nakamura: M-kodene for roterende verktøy er ikke kjent. Legg dem inn fra håndboken.
