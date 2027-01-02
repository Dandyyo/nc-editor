# ChipHappens

Het NC Editor til og med 2.6.2. Editor og simulator for NC-programmer til dreiebenker, turn-mill og fresemaskiner. Daniel bruker Mazak Integrex (SmoothAi). Hver maskin er en egen fil. Brukeren er maskinist.

## Arbeidsregler
- Svar alltid på norsk. Kommentarer i koden er også på norsk. Grensesnittet er på norsk og engelsk: norsk står i koden, engelsk i `cpp/data/en.json`. `README.md` er på engelsk, `cpp/README.md` og utgivelsesteksten på norsk, og wikien på begge språk (bestemt av Daniel 29.12.2026).
- Feilsøk hele programmet og prosjektet før hver bygging, ikke bare det som er endret: `tests/kjor.sh alt`. Runner kjører det før hver utgivelse. Underveis holder det med `tests/kjor.sh` og testene endringen gjelder.
- Brukerens egne NC-programmer og modeller skal aldri inn i git eller i kildekodepakker. De ligger i `testdata/privat/`, som git ignorerer.
- Bruk verktøyinformasjonen i programkommentarene. Mål brukeren har satt, går foran.
- Ta bare ideer fra GPL-prosjekter (CAMotics, BlenderCAM). All kode skrives selv.
- Utgivelser går gjennom prosjektet «ChipHappens Runner» (bestemt av Daniel 31.12.2026). Se «Ny versjon» under. Runner trenger ikke godkjenning fra Daniel for å oppdatere og legge ut. Repoet er offentlig, så se etter private filer og navn før du pusher.
- Si fra når noe er anslått eller ikke prøvd. Se på bilder av simuleringen før du sier at den er riktig, og finn årsaken når noe ser rart ut.

## Ny versjon
Arbeidet er delt i to. **Er du i prosjektet «ChipHappens Runner»: følg bare `runner/LES-MEG.md`.** Resten av denne filen gjelder prosjektet «ChipHappens».

«ChipHappens» gjør klart alt som krever at man forstår endringen, på én gren:
1. Kode og nye tester. Kjør `tests/kjor.sh` og testene endringen gjelder. Kjør også `./build-linux.sh` med samme Zig som Runner (`pip install ziglang==VERSJON`, se `runner/Dockerfile`): pakken bygges med clang og libc++, som avviser kode g++ godtar, og testene bruker g++.
2. Nummeret i `cpp/VERSJON` («Om» og Windows-manifestet følger den).
3. «## Nytt i X.Y.Z» i `cpp/README.md` (én setning som ingress, så punktene). Se over «Prøvd» og «Vær oppmerksom på». Dette blir utgivelsesteksten.
4. `docs/revisjon/X.Y.Z.md`, teksten til revisjonsdokumentet: første linje til oversikten, så ingressen, så punktene. `{tester}` byttes med antall tester som besto. Se `docs/revisjon/2.13.2.md`.
5. `docs/wiki/` på begge språk og `README.md` når funksjoner er nye eller endret.
6. Flett inn det nyeste fra `main`, push, og lag en pull request til `main`. Ikke flett den selv, og ikke lag pakker eller utgivelse.
7. Overlever til Runner: tråden melder til koordinatoren, som sender videre, i denne formen:
   > Klar for Runner. Gren: `GREN`. Versjon: X.Y.Z. Pull request: NR. Kjør på maskinen til Daniel, i `/home/daniel/nc-editor`: `runner/gi-ut.sh ny X.Y.Z GREN`. Følg `runner/LES-MEG.md`.

   Uten nytt versjonsnummer (for eksempel bare wiki eller skript): `runner/gi-ut.sh endring GREN`.
8. Melder Runner `STOPPET`, rettes feilen her på samme gren, og den samme overleveringen sendes på nytt. Melder den `FERDIG`, si fra til Daniel at versjonen er ute.

Runner kjører hele testsettet, bygger, fletter, lager utgivelsen `vX.Y.Z`, legger ut wikien, fører inn i revisjonsdokumentet og oppdaterer `/home/daniel/nc-editor`. Skyøkter får ikke lage utgivelser eller skrive til wikien (HTTP 403), så alt dette går fra maskinen til Daniel.

## Mapper
- `cpp/` – programmet (C++17, Dear ImGui, GLFW, OpenGL 3.3). Alt arbeid skjer her.
- `app/`, `test/` – JavaScript-versjonen 1.5.3. `app/engine.js` er fasit for motoren; ikke endre den.
- `desktop/` – gammelt Electron-skall, ikke i bruk.
- `runner/` – skriptet som tester, bygger og legger ut (`gi-ut.sh`), og reglene for Runner. Etter endring: `runner/prov-skriptet.sh`, og så `runner/gi-ut.sh prov X.Y.Z GREN` på maskinen til Daniel.
- `docs/revisjon/` – teksten til revisjonsdokumentet, én fil per versjon fra 2.13.2. Selve dokumentet ligger i `dokumentasjon/` på maskinen til Daniel, utenfor git.
- `docs/wiki/` – kilden til wikien på GitHub, én side per funksjon på hvert språk (`Måling.md` og `Measuring.md`, `Home.md` er den engelske forsiden og `Forsiden.md` den norske). Begge språkene endres samtidig. Endres her, ikke på nettsiden, og legges ut av Runner med `docs/wiki/publiser.sh` etter fletting til `main`.
- `testdata/privat/` – `integrex-test.eia` og `Test.STEP` (eller `Test.stl`). Mangler de, hopper testene over dem.

## Maskinfiler
Bestemt av Daniel 2.1.2027: hver maskin har sin egen fil, i en mappe programmet leser og lister opp selv, og brukere uten programmering skal kunne lage sine egne.
- `cpp/data/maskiner/*.json` er standardmaskinene, bygget inn med `tools/embed.py`. Brukerens egne ligger i `maskiner` ved siden av innstillingene, og `machinedir::sync` skriver kopier av standardmaskinene i undermappen `standard`.
- `machinefile.cpp`: `fields()` er den eneste listen over feltene, brukt både til lesing og skriving. Nytt felt: én linje der, feltet i vinduet (`app_machines.cpp`) og i tabellene i `docs/wiki/Egne-maskiner.md` og `Your-own-machines.md`.
- `osp.cpp` oversetter Okuma linje for linje til Fanuc før tolking. Linjetallet må være likt, for alt annet peker på linjene.
- `machines()` kan byttes mens programmet går: lagre aldri en peker til en `MachineDef` utover et kall, og ha `machinesGen()` i nøkler.

## Kommandoer (kjøres i `cpp/`)
```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && ninja -C build
tests/kjor.sh            # «rask»: motor mot JS, eksempler, håndregnede tester, STEP (under ett minutt)
tests/kjor.sh alt        # alt. Runner kjører den før hver utgivelse (rundt 10 min på fire kjerner)
tests/kjor.sh kjoks gui-okt   # bare tester med dette i navnet. --feilet: bare de som feilet sist. --liste: alle
tests/kjor.sh privat     # testprogrammet mot CAD-modellen
tests/kjor.sh fuzz       # ASan/UBSan; N=36 gir flere tilfeller
tests/kjor.sh gui        # skriptet GUI med ASan
tests/kjor.sh windows    # bygger exe-filen og prøver den i Wine
./build-windows.sh       # chiphappens.exe med MinGW-w64
./build-linux.sh         # med Zig mot glibc 2.28
./build-release.sh       # alle pakkene i ut/, versjonen fra VERSJON
```
Kjør `cmake .` på nytt i byggemappen når det kommer nye filer (GLOB). Etter endring i `fonts/` eller `data/`: `python3 tools/embed.py`.
Skriptet GUI: `build/chiphappens --test skript.txt`. Kommandoene står i `src/ui/main.cpp` (`open`, `guess`, `matsim 1`, `pos N`, `yaw a b`, `zoom k`, `plotshot fil`, `shot fil`, `wait bilder` …). `ro` venter til alt arbeid i bakgrunnen er ferdig; bruk den før et bilde eller en kontroll. `wait` teller bare bilder. `=== ny start` i en fil i `tests/gui` starter programmet på nytt med samme innstillinger.

## Oppskrifter
Kjør bare testen det gjelder underveis. Runner kjører `alt` til slutt.
- **Ny maskin:** én fil i `data/maskiner` (feltene er forklart i wikien og i `machines.h`), med kilden i `source` og det som er anslått i `note`, så `python3 tools/embed.py`. Skal den kjennes igjen, `detect` i filen eller en regel i `detect()` i `index.cpp`. Menyer, tidsmodell, kontroller, oppslag og snutter følger filen. `tests/kjor.sh maskiner` sier hva som mangler. Før den også inn i tabellen i wikien og `README.md`. Skill aldri maskiner med `ctl == "…"` i koden: legg til en egenskap i `MachineDef`.
- **Ny M-kode som gjelder en maskin** (spindel, C-akse, ventekode): filen til maskinen i `data/maskiner`.
- **Ny G-kode:** `gcodes()` i `machine.cpp` (kodene er ganget med 10: G43.4 = 434), kontroll i `analyze.cpp`, forklaring i `data/data.json`. Regler JavaScript-versjonen ikke har, står bak `!opt.legacyTime`. Flytter koden verktøyet, må regelen også inn i `Job::block` i `xform.cpp` og i `Gen` i `tests/verktoy/omforming.cpp`, ellers blir omformingen feil. Prøv i `tests/verktoy/nytt.cpp`.
- **Ny innstilling:** felt i `Settings` (`src/ui/settings.h`) og én linje i `fields()` i `settings.cpp`. Påvirker den simuleringen, må den også inn i `simOpt()` og nøkkelen i `refresh()`. `tests/kjor.sh innstillinger`.
- **Nytt felt i tidsmodellen:** `TimeCfg` og `TIME_FIELDS` (`timing.*`). Dialog, lagring og `nccli --set` følger listen.
- **Ny verktøytype:** `ToolDef::Kind`, `toolDefFromText`, `toolProfile`, `toolBody` og katalogen i `tools.cpp`, formen i `toolmesh.cpp`.
- **Ny test uten vindu:** `tests/verktoy/navn.cpp` og en linje i `enkle` i `tests/kjor.py`. **Test av vinduet:** `tests/gui/navn.txt`. Kommandoer som `dirtyis`, `lineis`, `measis`, `probhas` og `msgis` skriver AVVIK når noe er feil, og da feiler testen.
- **Ny dialog:** `beginModal(tittel, open, bredde, høyde)`. Uten høyde følger den innholdet. Den får alltid plass i vinduet.
- **Nytt felt i `Step` eller `ToolDef` som `runSolid` leser:** legg det også i `solidPath()` eller `solidKey()`, ellers beholdes et gammelt emne.
- **Ny fil i `src/ui` uten ImGui:** legg den i listen `SOLID` i `CMakeLists.txt`, så kan den prøves uten vindu.

- **Ny eller endret tekst i grensesnittet:** `tr("norsk")` i koden, `N_("norsk")` i tabeller som lages før språket er valgt (og `tr()` der de vises), `trList("a\0b\0")` til `ImGui::Combo`, `trc("ord|sammenheng", "ord")` når samme ord har to betydninger. Legg engelsken i `data/en.json`, og kjør `python3 tools/embed.py` og `tests/kjor.sh sprak`, som sier fra om det som mangler. `OpenPopup` og `BeginPopup` må få samme oversatte tittel. Nøkler som lagres (`Item::sub`, `sev`), skal ikke oversettes.
- **Nye skjermbilder:** `python3 tools/skjermbilder.py en` (eller `nb`) `[navn]`. Se på dem før de legges inn.

## Arkitektur
- `src/engine/machines.*` – listen over maskiner, `machinefile.*` – filformatet, `osp.*` – Okuma OSP, `src/ui/machinedir.*` – mappen med brukerens egne, `src/ui/app_machines.cpp` – vinduet. `mill`, `lathe` og `mazt` finnes bare i testene mot JavaScript.
- `src/engine/` – parser, Macro B, simulering til `Step`-liste, analyse, tidsmodell. Uten avhengigheter.
  - `Step.t`: 0 ilgang, 1 mating, 2/3 bue, 4 gjenge. `rpm` er snittet av turtallet over steget i G96, og `rate` er F ganger `rpm`. `cyl` er radien fra G7.1; `compensate()` regner da på den utbrettede mantelen. `ref` = G28/G30/G53. `v` er verktøyaksen, `stepAxis()` når den svinger.
  - `inferAxes()` finner retningen til roterende verktøy på maskiner uten B-akse, ut fra bevegelsene.
- `src/ui/tri.*` – emnet: stråler langs X, Y og Z (tri-dexel) med eksakte ender og normaler, «dual contouring» i blokker på 32³ (`SolidMesher`). Fliser deles mellom sjekkpunkter og kopieres ved endring.
- `src/ui/solid.*` – program til former som tas bort (`Runner`), dreieplatens stilling, holdere, treff, `guessStock`, `fitGroove`.
- `src/ui/tools.*` – verktøy fra kommentarer, katalog, profiler og kropp. `refineTool` leser hele kommentarblokken.
- Skjæret mot holderen: `ToolDef::sa` (0–180, -1 = fra banen) og `saSide`, regnet i `makeTurnShape` fra holderaksen `TurnShape::base` til `dir`. `turnOps` deler operasjonen når B endres. `skjaervinkel.cpp` prøver det.
- Dreieholdere: tabellen `turnHolders()` i `tools.cpp` (κ, plateform, hjørne, planing, borestang). C-plater skjærer med 100°-hjørnet på 75°-holdere (`ToolDef::ang` = 100). `ToolDef::face`: κ måles fra X-matingen. `ref = CROSS`: programmert i krysningspunktet mellom linjene som tangerer hele skjæret i X og Z (bekreftet av Daniel 31.12.2026), regnet i `insertPoly`. Ved G41/G42 regner styringen fra tuppen likevel (`TurnShape::tz/tr`). `holdere.cpp` prøver det.
- `TurnShape::rap` er det som prøves i ilgang (alle mangekantene må treffe), og `TurnShape::body` skaft og holder på bor i senter. `emneform.cpp` er stedet for tester av formen verktøyet etterlater.
- `src/ui/cutsim.*` – G41/G42. `model.*` – CAD-modell, avvik og tilpasning. `toolmesh.*` – 3D-verktøy. `plot.*` – OpenGL.
- `src/engine/xform.*` – endring av kode (flytt, speil, roter, skaler, R til I/J/K, G90/G91). Nye regler i motoren som JS-versjonen ikke har, står bak `!opt.legacyTime`.
- `src/ui/checks.*` – spindelretning mot verktøy. `calc.h` – formlene i kalkulatoren. `measure.*` – måling og flate til linje.
- `src/ui/fixture.*` – kjoks og bakker (`placeChuck`), treff i `Runner`. `FixGeo::jaws` har én post per bakke; `inside()` (fres), `prof` (dreiing) og `chuckMesh()` må beskrive samme form, og `kjoks.cpp` kontrollerer det. Anslåtte holdermål gir merknad (`fixEst`), ikke feil (`fixHits`).
- `src/ui/loads.*` – belastning per steg ut fra fjernet volum og `SolidRun::cut` (så langt av steget som skar). `Prim::s0/s1/dir` sier hvor på steget en form ligger. Uten dem blir sidesteget for lite når steget starter i luft.
- `src/ui/step.*` – STEP-leser uten bibliotek: teksten tolkes ved behov, hver kant deles i punkter én gang, og hver flate trianguleres i (u, v) med `cdt.*` (heltall, eksakt). `Cdt::startAt` sier hvor letingen begynner; uten den går den gjennom hele nettet. Avvik høyst 0,005 mm. `NC_STEP_LOGG=1` skriver flater som ikke kunne leses.
- `src/engine/i18n.*` – språket. `i18n::en` sier om engelsk er valgt, `i18n::comments` oversetter kommentarene i eksempler og snutter. `App::setLang` bytter mens programmet går.
- `src/ui/background.h` – alle bakgrunnstråder går gjennom `bg::start`/`bg::each`/`bg::parallel`, som fanger unntak (tomt minne) i stedet for å la dem stoppe programmet. Bruk aldri `std::thread` direkte til nytt arbeid. `bgfail`/`bgcheck` i skriptet GUI prøver feilene.
- `src/ui/settings.*` – innstillinger, emne og modell til og fra JSON. `textdoc.*` – teksten med angre og «ulagret», og bokmerker (`marks`) og stoppunkter (`stops`), som følger linjene. `textops.*` – søk, erstatt og kommenter. `history.h` – tidligere versjoner på disken. `files.*` – lesing og trygg lagring.
- `src/ui/cycles.h` – syklusveiviseren uten vindu: den skriver bare om ordene som er endret. `dbgvalue.h` – systemvariabler i makro-feilsøkeren.
- `src/ui/app_*.cpp` – vinduer, bånd og innstillinger. `App::fresh()` sier om simuleringen er av programmet som vises; rett etter et fanebytte og i delt vindu er den ikke alltid det, så spør den før `sim` brukes sammen med `cur()`. `simPending()` låser; les aldri `pending` direkte.
- Det første vinduet eier økten (`session.lock`, `ownSession`). Flere vinduer deler innstillingene, og `mergeSettings` skriver bare det som er endret i dette vinduet.

## Lært underveis
- Innstillingene lå i `~/.config/nc-editor` og `%APPDATA%\NC Editor` før navnebyttet. `files::configDir()` kopierer dem ved første start; ikke fjern det.
- Integrex: G94/G95 er mating per minutt/omdreining, G98/G99 returnivå. Tall uten desimalpunkt er mm. `G10.9 X0/X1` er radius/diameter.
- G41/G42 regnes i planet på tvers av **verktøyaksen**, ikke i XY. Med vippet plan (G68) ga XY hull som ble to radier for store.
- Om G41 betyr kontur eller bare slitasje, avgjøres av innkjøringene i hele programmet. I testprogrammet er banen konturen.
- G41/G42: en blokk som gjentar samme punkt, får ikke eget punkt i `compensate()` (hjørnet regnes mellom naboene), men steget må likevel få bane (`still`), ellers faller naboen tilbake til programmert bane. `g40.cpp` prøver det. G40 alene på en blokk vises uten bevegelsen inn til programmert punkt, som Matrix-manualen beskriver (side 13-35); ikke kontrollert på SmoothAi.
- G43.4: koordinatene følger ikke delen som standard på Integrex (`tcpT=false`); bekreftet med testdelen.
- Stikkstål kan være programmert i midten, ytre eller indre hjørne. `inferGrooves()` finner hjørnet når midten ville ha fjernet en hel flate som dreies ferdig etterpå, og bredden når sporet er grovstukket og slettet med hvert sitt stål (likt sletterom på veggene og i bunnen). Er svaret flertydig, endres ingenting. På testdelen: T12 3,00 ytre, T13 4,00 ytre, T14 2,39 indre, likt med CAD-tilpasningen.
- Avstanden mellom spindlenes nullpunkt er lengden på den ferdige delen (51,0 mm på testdelen). `guessStock` gir bare en øvre grense når overføringsmakroen mangler.
- Fres uten oppgitt skjærlengde regnes å skjære i hele utstikket.
- Treff med anslåtte holdermål er merknader, ikke feil.
- STEP: løse flater ved siden av et legeme er måleplan og hjelpegeometri og tas ikke med. Noen systemer (OpenCASCADE) skriver kantløkkene baklengs på enkelte torusflater; `findTurned` retter det ut fra naboflatene.
- Programindeksen i motoren huskes per `Doc` id og `ver`: tester må gi hver `Doc` sin egen `ver`.
- `Step.dt` er i minutter.
- To dokumenter kan ha samme `TextDoc::ver`: nøkler for mellomlagring må også ha nummeret til dokumentet.
- `std::regex` i libstdc++ bruker stabel for hvert tegn. Uttrykk kjøres derfor ikke på linjer over 500 tegn.
- ImGui holder rekkefølgen mellom tegn og Enter bare når `PlatformImeData.WantTextInput` var satt i forrige bilde. Uten den forsvinner tegn når man skriver fort.
- Rekkefølgen på aksene i #5001, #5021, #5041, #5061 og #5201 er `MachineDef::sysAx`: X, Z, C, Y på Fanuc dreiebenk, X, Y, Z, … ellers.
- Fletting av grener: `cpp/gen/embedded.cpp` lages på nytt med `tools/embed.py`, og nye linjer i `en.json` legges sist.
- Bruk `SimResult::gen` eller en teller i nøkler for mellomlagring, aldri en peker: en ny simulering kan få samme adresse som den gamle.
- Spør aldri disken i tegningen av et vindu. En nettverksmappe som er borte, kan bruke et halvt minutt. Se `diskStat` i `app_ribbon.cpp`.
- `xvfb-run -a` kan gi to samtidige tester samme skjerm, og da feiler de uten grunn. `kjor.py` gir derfor hver sitt nummer å lete fra.
- Wine stopper ved start med enkelte miljøvariabler satt. `tests/kjor.py` starter det derfor med tomt miljø (`env -i`).
- Wine dreper (kode 137) et program som ikke er helt borte et halvt sekund etter at det avsluttet selv. Det stoppet Runner i 2.15.0. Programmet skriver derfor «test: slutt» aller sist, og `kjor.py` godtar 137 bare når linjen står der.
- I libc++ er leddene i en `fs::path` midlertidige: `for (const fs::path& q : p)`, ikke `auto&`. Det stoppet Runner i byggingen av 2.14.0.
- Zig slår av grensesjekkene i libc++ på to steder (`_LIBCPP_HARDENING_MODE` og `_LIBCPP_ASSERTION_SEMANTIC_DEFAULT`); begge må settes. `nccli --grensetest` skal krasje, og byggeskriptene kontrollerer det.

## Fasit
- Motor: alle tilfeller like JavaScript. Tid for testprogrammet: 1:18:41 (maskinen: 1 t 18 min). Til og med 2.13.2 var den 1:18:02; forskjellen er at G96 nå regnes over hele steget, ikke av diameteren der det slutter. Ingen konstanter er justert.
- Testdelen mot CAD: 399,2 cm³ mot 400,57, 87 % innenfor 0,1 mm, 0 ilgangstreff. Resten er forskjeller mellom program og modell: Ø165,2/165,0 (op. 84), Ø22,4/22,0 (op. 38), R22,625/22,5 (T58), gjenger og gravering.
- Åpne deler (nc2sc, NIST smstestbed) er brukt tidligere og ligger ikke her: https://github.com/mkinney/nc2sc og https://github.com/usnistgov/smstestbed

## Åpent
- Maskiner: bare Integrex er sammenlignet med en virkelig maskin. Okuma er ikke prøvd mot et virkelig program, og at D, U og H er diameterverdier der, er ikke bekreftet. Nakamura mangler M-koder for roterende verktøy. Rundbord på fresemaskiner er ikke med i simuleringen. Siemens og Heidenhain kan ikke leses.
- Windows-versjonen er prøvd i Wine, men ikke på ekte Windows.
- G20 (tommer): banen blir riktig, men emne, verktøy, grenser og tid regnes i mm. Programmet varsler.
- STL-eksporten er stor (rundt 100 MB for testdelen) fordi plane flater ikke slås sammen.
- Gjengefres tar hele ytterdiameteren som en sylinder, uten gjengeform.
- Tidsmodellen er kalibrert bare for Integrex.
- Kjoks og bakker har typiske mål (Kitagawa B-200 og katalogbakker), ikke målt på brukerens maskin. Fresehode og revolver er ikke med i kollisjonskontrollen.
- Skjæredata i kalkulatoren (kc med mer) er typiske verdier.
- STEP: filer med bare ferdige trekanter (AP242 «tessellated») kan ikke åpnes. Kanter som bare er gitt som PCURVE, og COMPOSITE-/avgrensede flater, leses ikke; antallet vises i modellvinduet.
