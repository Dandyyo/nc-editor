# ChipHappens (C++)

NC-editor og simulator for dreiebenker, turn-mill og fresemaskiner. 28 maskiner følger med, og du kan lage din egen.
Skrevet i C++17 med Dear ImGui, GLFW og OpenGL 3.3. Samme kode for Windows og Linux.

## Nytt i 2.15.0

ChipHappens 2.15.0 gjør hver maskin til en egen fil, med 24 nye standardmaskiner og et vindu der du lager din egen.

### Maskiner

- **Egen fil for hver maskin:** filene ligger i mappen `maskiner` ved siden av innstillingene. Programmet leser mappen og viser maskinene i listen av seg selv.
- **Lag din egen:** åpne **Vis → Maskiner**, velg den som ligner mest, og trykk **Lag egen ut fra denne**. Du fyller ut type, styring, M-koder for spindlene, turtall, tider, egne koder og kodesnutter. Du trenger ikke å kunne programmere.
- **Del med andre:** en maskin er én fil. Send den, og trykk **Hent inn …** hos den andre. Er det en feil i filen, sier programmet hvilket felt det gjelder, og de andre maskinene virker som før.
- **Nye standardmaskiner:** Mazak VCN, HCN og Variaxis, DMG Mori NLX, CMX V, NVX og NHX, Okuma LB, LU, Multus og Genos M, Haas ST, DS, VF og UMC, Nakamura-Tome WT, AS og NTRX, DN Solutions (Doosan) Puma, Puma TT og DNM, Brother Speedio, og Fanuc dreiebenk med to akser og Fanuc fresemaskin.
- **Integrex, NTX, Fanuc dreiebenk og QuickTurn** er som før, og innstillingene dine for dem beholdes.

Alt er forklart i [wikien](https://github.com/Dandyyo/ChipHappens/wiki/Egne-maskiner).

### Simuleringen

- **Fresemaskiner:** bane, solid emne, kontroll og tid. Emnet er en blokk, og forslaget til emne regnes ut fra programmet.
- **Okuma OSP:** LAP (G81–G87), gjenging, sporstikking, boring, CALL og variabler leses. Koder som ikke er med, gir et varsel.
- **Haas:** turtallet til det roterende verktøyet i P (`M133 P2000`), G14/G15 og G154.
- **To nye eksempler,** ett for Okuma og ett for fresemaskin.

### Det du vil merke

- **Vanlige freseprogrammer** åpnes nå som Fanuc fresemaskin. Før ble de regnet som Integrex. Velg maskinen nederst i vinduet hvis det er feil.

## Nytt i 2.14.0

ChipHappens 2.14.0 er en gjennomgang av hele programmet: rundt 300 feil er rettet, og det går raskere. Det er ingen nye funksjoner.

### Det du vil merke først

- **Tiden blir litt lengre** på de fleste dreieprogrammer. Ved G96 ble tiden regnet med turtallet der kuttet slutter. Nå regnes den over hele kuttet. Testprogrammet økte med under 1 %, korte dreieprogrammer med opptil 15 %. Har du kalibrert tiden mot maskinen, bør du gjøre det på nytt.
- **Du kan få nye varsler** på programmer du har fra før. Ilgang inn i materialet varsles nå også for bor, brotsj, gjengetapp, stikkstål og gjengestål, og når G1 er glemt i hele operasjonen. Holderen prøves mot enden av delen, og gjengestål mot kjoks og bakker. Tall uten desimalpunkt varsles også på NTX, og i C og H på dreiebenk.
- **Egne verktøymål må legges inn på nytt** i programmer med verktøyliste øverst fra CAM. Målene hører til teksten på verktøyet, og den var feil før.
- **Skaler** tar bare faktorer over 0. Bruk Speil når delen skal speiles.

### Editor og filer

- **Krasj** når du slettet linjer nær slutten av et program, hoppet med F12 til et kortere underprogram, kopierte i sammenligningen, eller åpnet og lukket programmer fra båndet.
- **Ulagret arbeid** hentes fra en kopi hvis filen med de åpne programmene er ødelagt, for eksempel etter et strømbrudd. Før forsvant det uten beskjed.
- **To vinduer samtidig** sletter ikke lenger innstillinger, jobbinfo og åpne programmer for hverandre. Det første vinduet husker programmene til neste gang, og det andre spør om å lagre når du lukker det.
- **Lagring:** er disken full, får du en feilmelding, og den gamle filen blir stående. Før kunne programmet si «Lagret» likevel. «Lagre som» og oppsettarket spør før de erstatter en annen fil.
- **Filer som er endret av andre programmer** leses inn på nytt når du åpner dem igjen, og «Last inn fra disk» kan angres. «Lagre alle» spør om hver fil det gjelder, ikke bare den siste.
- **Skriving:** tegn og hurtigtaster forsvinner ikke når du skriver fort. Tab rykker inn de merkede linjene i stedet for å slette dem, og Ctrl+Z virker rett etter at du har brukt en knapp i båndet.
- **F12** går også til konturen i G70–G73 og G270–G273, til program med navn og til N-numre i M98 H, M97 og M99 P. Alt+venstre går tilbake dit hoppet startet.
- **Bokmerker og stoppunkter** følger linjen de ble satt på, og kommer tilbake når du angrer en sletting.
- **Små vinduer og stor skrift:** dialoger og bånd får plass.
- **Windows:** lagring prøver på nytt når et annet program holder filen et øyeblikk, og kode som kopieres til andre programmer, beholder linjene.

### Endre kode

- **Flytt, speil, roter, skaler og G90/G91** følger reglene for dreiesykluser, borsykluser på dreiebenk, linjer med vinkel, G12.1 og G7.1. Kan en endring ikke gjøres riktig, blir koden stående, og programmet sier hvorfor.
- **Omnummerer** retter også P og Q i G270–G273 og nummer etter ELSE, og lar stikkdybden Q i G73 og parameternumrene i G10 L50 stå.
- **Endre verdier** lar stigning, turtallsgrense, nullpunkter og antall stå, og lager ikke desimaler i Q, P og S.
- **Syklusveiviseren og NC-assistenten** endrer bare feltet du endrer. N-nummer, M-koder og kommentarer på linjen blir stående.
- **Kommenter** slår ikke lenger på kode som var kommentert bort fra før.

### Bane og tid

- **Nytt i simuleringen:** linjer gitt med vinkel (A og ,A), figurrotasjon (M98 med I, J og L), speiling med M91/M92, IF med ELSE uten THEN, underprogram med navn (`M98 <DEL>`), G10 uten P, stigning med E, G93, og G16 og G91 i G12.1. Speiling sammen med G68 dreier riktig vei.
- **Kommentar eller tom linje** mellom G71 og konturen gjorde at konturen ble kjørt en gang til. Det er rettet.
- **Gjenging og gjengetapping** får riktig tid også når matingen er per minutt. R uten desimalpunkt i den første G76-blokken er tusendeler, så R50 er 0,05 mm.
- **QuickTurn:** Q uten desimalpunkt i G74, G75 og G76 er tusendeler.
- **Mating på C-aksen alene** regnes i grader per minutt.
- **G70 og G270** bruker mating, turtall og G41/G42 fra konturen.
- **Integrex:** G53 går i ilgang også etter G1. R i G283–G289 gir riktig R-punkt. G274–G276 og G283–G289 følger G91. G87 (bakboring) går tilbake til startpunktet i G99. G112 leses som koder til den andre kanalen.
- **Varsel i stedet for feil bane:** hullmønster og G130 tegnes ikke, og spiral og spline tegnes som rette linjer. Programmet sier fra om det.
- **Fanuc dreiebenk:** #5002, #5042 og #5222 er Z.
- **Makro-feilsøkeren og variabellisten** viser stilling, modalkoder og nullpunkter (#5001, #4001, #5221 …).
- **Falske advarsler** om spindel som står, H1 til T1.01, H5 til T1005 på NTX, måleprober, retningen i G68 og bueblokker med både R og I/J/K er borte.

### Solid emne

- **Avspillingen:** emnet, verktøyet, tallene og tiden hører nå til linjen som er merket. Før lå de én blokk foran.
- **Dreieplaten** snus ikke lenger feil vei etter en liten retrett på skrå, som i G71. Borestål som går rett ut av hullet, tar ikke lenger av godset. Dreiestål uten holder i kommentaren lager rette vegger.
- **Planing litt forbi senter** etterlater ikke lenger en tapp midt på flaten.
- **Falske treff i ilgang** er borte for bor med usikkert mål på vei ut av hullet, for stålet når det går rett ut av sitt eget spor, og ved bytte til andre spindel.
- **G41/G42** blir riktig når Z går ned rett etter innkjøringen eller midt i et hjørne, i innerhjørner mellom linje og bue, og sammen med G7.1.
- **Avstikking:** delen blir stående når den stikkes av fra en lang stang, og stangen bak den er borte når hovedspindelen er ferdig og andre spindel tar over. Forslaget til emne tar også hensyn til avstikkingen.
- **Gjengetapper** lager gjenge i hullet også på dreiebenk.
- **Belastning** viser riktig mating og sponlykkelse ved G96.

### Verktøy, måling og CAD-modell

- **Verktøy fra kommentarene:** mange flere skrivemåter leses, som «A25R-SCLCR», «SPORSTAL B=4 R=0.4», «PINNEFRES 10MM R1», «DRILL DIA 8.5», «D10R1» og «DCLNL2525M12». Verktøylisten øverst i programmer fra CAM gir riktig mål på hvert verktøy.
- **Måling** av diameter på faser, kjegler, radier, skruelinjer og hull med rund bunn viser riktig mål. Før kunne en fas på Ø20 vise Ø25,7.
- **STEP:** noen modeller ble feil uten varsel, for eksempel med nese som ellipse eller spissbue, store kuleflater eller filer fra eldre systemer. Nå blir de riktige.
- **Avvik mot CAD:** er det skåret mer enn 5 mm for dypt, vises flaten rødt som tatt for mye, ikke blått.
- **Kompensert bane** er gul og står i tegnforklaringen.
- **Simuleringsrapporten** gjelder hele programmet, også når det er langt. **Oppsettarket** har med verktøy fra underprogrammer i andre åpne filer.

### Raskere

- Avviket mot CAD-modellen regnes omtrent tre ganger så fort. Solid emne regnes opptil dobbelt så fort på lange programmer.
- Emnet beholdes når du endrer kommentarer, S, F eller M-koder uten at verktøyet går en annen vei.
- Avspilling, hopp i tidslinjen, «Erstatt alle» med Regex og store programmer går også raskere.

## Prøvd

Linux-versjonen er startet og prøvd. Windows-versjonen er prøvd i Wine på Linux, men ikke på en ekte Windows-maskin. Den er ikke signert, så Windows kan vise en advarsel første gang.

## Vær oppmerksom på

- Bare Integrex er sammenlignet med en virkelig maskin. De nye maskinene er laget ut fra håndbøker, M-kodelister og datablad, og mange turtall og tider er anslått. Merknaden på hver maskin sier hva som er usikkert. Kontroller M-kodene mot din egen maskin.
- Okuma er ikke prøvd mot en virkelig maskin eller et virkelig program.
- På fresemaskiner står delen stille. Bord som dreier eller vipper, er ikke med i simuleringen, og programmet varsler.
- M-kodene for roterende verktøy på Nakamura er ikke kjent og må legges inn.
- Programmer for Siemens, Heidenhain og Mazatrol (dialog) kan ikke leses.
- Mål på kjoks og bakker, også segmentbakkene, er typiske katalogmål. Kontroller dem mot din egen maskin.
- Skjærvinkelen som finnes fra banen, er et anslag. Kontroller den mot verktøyet i maskinen.
- Krysningspunkt brukes bare når du velger det. Kontroller at verktøyet er målt likt i maskinen.
- Står G40 alene på en blokk, viser simuleringen at verktøyet går rett fra korrigert punkt til neste programmerte punkt. Manualen for eldre Mazak-styringer (Matrix) sier at det først går inn til det programmerte punktet, altså inn i konturen. Kontroller det på maskinen.
- Mange av de nye reglene for bane og omforming bygger på Mazaks manual for Matrix og på vanlig Fanuc-oppførsel. De er håndregnet og prøvd i simuleringen, ikke på maskin.
- Fresehode og revolver er ikke med i kollisjonskontrollen.
- Skjæredataene i kalkulatoren er typiske verdier, ikke anbefalinger fra verktøyleverandøren.
- Står ikke antall skjær i kommentaren, blir det anslått. Da er sponlykkelsen også et anslag.

## Nytt i 2.13.2

ChipHappens 2.13.2 retter banen ved G41/G42 når en blokk gjentar punktet verktøyet allerede står i.

- **Samme punkt to ganger:** etter for eksempel `X20.` og `G40 X20.` fulgte blokken foran den programmerte linjen, uten radiuskorreksjon. Nå følger den den korrigerte banen. Det gjelder også doble punkter midt i konturen og i blokken med G41/G42.
- **G40 i samme punkt** viser nå at verktøyet går fra korrigert til programmert punkt i den blokken.
- Programmer uten slike blokker får samme bane som før.

## Nytt i 2.13.1

ChipHappens 2.13.1 retter krysningspunktet på dreiestål, så det ligger der linjene som tangerer hele skjæret i X og Z møtes. Det gjelder utvendig, innvendig og ved planing.

- **Krysningspunkt:** i 2.13.0 lå punktet der de to skjærkantene ville ha møtt hverandre, og det var feil. Med CNMG 120408 på 75°-holderne ligger det riktige punktet 2,917 mm fra tuppen: i Z på DCRNR og A..-PCKNR, og i X (radius) på DCKNR.
- **Verktøyvinduet** viser de to linjene og punktet, og avstanden fra tuppen.
- **Platen** har nå samme radius på alle hjørnene når størrelsen er kjent. Før var bare nesen rund.
- Valget gjelder dreiestål. På gjengestål er det tatt bort.

## Nytt i 2.13.0

ChipHappens 2.13.0 har fått 75°-holderne DCRNR og DCKNR, den samme vinkelen innvendig, og krysningspunktet som programmert punkt på skjæret. Alt ligger under Plott > Verktøy.

- **Holder:** velg holderen fra en liste, så settes plateform, hjørne og vinkel under ett. DCRNR er 75° for utvendig lengdedreiing, DCKNR 75° for planing og A..-PCKNR 75° for innvendig dreiing.
- **100°-hjørnet** på C-plater kan velges. DCRNR, DCKNR og PCKNR skjærer med det, ikke med hjørnet på 80°.
- **Planing:** innstillingsvinkelen κ kan gjelde planing (målt fra matingen langs X) i stedet for lengdedreiing.
- **Krysningspunkt:** velg om det programmerte punktet er tuppen, der tangentene til neseradien møtes i X og Z, eller krysningspunktet (rettet i 2.13.1). Vinduet viser avstanden mellom dem.
- **Holderkoder i kommentaren** som DCRNR, DCKNR og A25R-PCKNR gir riktig vinkel og hjørne. PCKNR og PCBNR ble før lest med 80°-hjørnet, og K-holdere som lengdedreiing.
- **Skaftet** i koder som PCLNR 2525M12 og DCKNR 12 4B leses nå. Før ble bare «PCLNR 2525» forstått.
- Bytter du plate fra katalogen, beholdes holderen når plateformen er den samme.

## Nytt i 2.12.0

ChipHappens 2.12.0 lar deg bestemme vinkelen på skjæret i forhold til grunnholderen, så gjengestål, stikkstål og dreiestål står riktig også når holderen står på B45. Feltet ligger under Plott > Verktøy.

- **Skjærvinkel mot holder:** 0 når skjæret peker rett fram i holderen, 45 når det er vridd så det står rett på emnet med B45, og 90 når det står på tvers. Vinkelen følger holderen når B endres.
- **Skjæret er vridd:** velg side selv, eller la programmet finne den siden som passer med banen. Vinduet viser hvilken vinkel holderen og skjæret får fra Z.
- **Uten oppgitt vinkel** finner programmet nå ut fra bevegelsene om et stikk- eller gjengestål på en skråstilt holder står rett på emnet. Før fulgte skjæret alltid holderen.
- **Gjengeskjæret** ble vridd når programmet matet inn med G1 før gjengen. Nå står det rett.
- **Samme verktøy ved flere B-vinkler** får riktig stilling for hver vinkel. Før gjaldt den første vinkelen for alle.
- Vinkelen brukes i materialet som tas bort, 3D-verktøyet, kollisjonskontrollen, sponlykkelsen og kalkulatoren.

## Nytt i 2.11.0

ChipHappens 2.11.0 lar deg bestemme selv hvor bakkene står, og har fått segmentbakker og radius på toppen av bakkene. Alt er under Plott > Kjoks og bakker.

- **Flytt bakkene** nærmere senter eller lenger ut med knappene, 1 mm for hvert klikk, eller skriv avstanden fra senter.
- **Plasser hver bakke for seg** med egen avstand fra senter og egen vinkel.
- **Segmentbakker** som går rundt hele emnet. Diameter, høyde, antall og spalten mellom dem kan endres.
- **Radius på toppen** runder av ytterkantene på den enden av bakkene som vender mot verktøyet.
- Kollisjonskontrollen regner med bakkene slik du har plassert og formet dem.
- Vinduet sier fra når bakkene går inn i emnet, eller når det er luft mellom bakke og emne.
- Smale emner: bakkene møtes nå på gjæring midt mellom hverandre i stedet for å gå gjennom hverandre i bildet.

## Nytt i 2.10.0

ChipHappens 2.10.0 kan brukes på engelsk ved siden av norsk. *ChipHappens now also speaks English.*

- **Velg språk** under Vis > Innstillinger > Generelt. Alt byttes med en gang: menyer, vinduer, meldinger, kontroller, oppslag, sykluser, verktøykatalog og oppsettark. *Choose English under Vis > Innstillinger > Generelt (View > Settings > General).*
- **Første gang** følger programmet språket på maskinen: norsk når systemet er på norsk, ellers engelsk. Har du brukt ChipHappens før, står det fortsatt på norsk.
- **NC-programmene dine endres ikke.** Bare eksemplene og standardsnuttene finnes på begge språk, og snutter du har endret selv, blir stående.
- **Kommentarer i programmet** leses likt på begge språk, så PINNEFRES D10 og END MILL D10 gir samme verktøy.
- **Bruksanvisningen** (wikien) finnes på norsk og engelsk, og forsiden på GitHub er på engelsk.
- Teksten under Omnummerer ble kuttet når vinduet var smalt. Nå brytes den.

## Nytt i 2.9.0

ChipHappens 2.9.0 er en gjennomgang av hele programmet: feil som kunne gi tapte endringer er rettet, og grensesnittet svarer raskere.

- **Endringer rett etter lagring** kunne gå tapt: det du skrev like etter Ctrl+S, ble ikke regnet som ulagret, og programmet spurte ikke ved lukking.
- **Listene over sist brukte filer, maskinmapper, egne verktøy og overvåkninger** ble doblet hver gang programmet startet. De ryddes ved første start.
- **Ulagrede endringer fra forrige økt** kunne skrive over en nyere fil på disken uten å spørre. Nå spør programmet.
- **Omnummerer** retter også M98 H, og M99 P i et underprogram viser til riktig N i programmet som kaller. «Fjern N» stopper når numrene er i bruk.
- **Lagre når du avslutter:** programmet åpnes igjen neste gang. Før forsvant filen fra økten.
- Finner programmet ikke igjen en fil fra forrige økt, får du beskjed.
- Tegn som ikke finnes i filens tegnsett, gir et varsel når de blir til «?».
- G51 og G51.1 regner X som diameter på dreiebenk. G20 gir et varsel, fordi emne og verktøy er i mm.
- Overføring fryser ikke når en nettverksmappe er borte. Vinduet åpnes ikke på en skjerm som er koblet fra.
- Resultater fra bakgrunnen vises med en gang de er ferdige.
- En ødelagt fil med svært mange klammer kan ikke stoppe programmet.

## Nytt i 2.8.0

- **Måling** i plottet og på emnet: avstand, diameter, vinkel og dybde. Pekeren fester seg til hjørner og kanter. (Plott > Mål)
- **Klikk på en flate** på emnet, og markøren går til linjen som laget den.
- **Kjoks og bakker**, av eller på: 8", 10", 12" og 15" med harde eller myke bakker, på begge spindler. Verktøy og holder kontrolleres mot dem. Målene er typiske og kan endres. Fresehodet og revolveren er ikke med i kontrollen.
- **Belastning på verktøyet:** sponlykkelse, spontverrsnitt, avvirkning, sidesteg og dybde langs programmet, med liste over topper. Matingen endres ikke. (Verktøy og tid > Belastning)
- **Kalkulator** for turtall, mating, sponlykkelse, mating for Ra, sidesteg for Ra med radiefres, avvirkning og effekt. Kan hente tall fra blokken ved markøren.
- **Flere kontroller:** spindel feil vei for verktøyet, G96 uten turtallsgrense, S over maks, og H eller D som ikke passer til T.
- **Endegrenser** for hver akse, som slås av og på hver for seg. Også Z, B og C.
- **`,C` og `,R`** for fas og radius i hjørner.
- **Endre kode:** flytt, speil, roter og skaler, bytt eller fjern adresser, R til I/J/K og tilbake, G90 til G91 og tilbake.
- **Feilmerker på avspillingslinjen**, bokmerker, minikart og søk i alle åpne filer.
- **Oppslag** er ryddet: Integrex-kategoriene er samlet, og alt er lukket fra start.

## Nytt i 2.7.0

- **Programmet heter nå ChipHappens.** Det het NC Editor til og med 2.6.2. Navnet er byttet i vinduet, «Om», oppsettarket, filnavnene og på Linux i snarveien.
- Innstillinger, økt, jobbinfo og historikk fra NC Editor kopieres ved første start. Den gamle mappen blir liggende, så en eldre versjon fortsatt virker.

## Rettet i 2.6.2

- En ødelagt STEP-fil med en tom enhet fikk programmet til å krasje. Nå hoppes flaten over, og modellvinduet viser hvor mange flater som ikke kunne leses.
- Går maskinen tom for minne mens emnet, avviket eller modellen regnes ut, vises en melding. Før stoppet hele programmet.
- Grensesjekker er slått på i programmet for både Windows og Linux. En feil i koden stopper da programmet i stedet for å lese eller skrive feil minne.

## Rettet i 2.6.1

- **Stikkstål tok for mye** når bredden ikke sto i kommentaren: bredden ble anslått fra sidesteget, og nullpunktet ble antatt midt på platen. På testdelen forsvant hele kragen på baksiden, og omtrent 10 cm³ for mye ble tatt bort.
- Hjørnet finnes nå ut fra flatene som dreies ferdig etterpå. Er sporet grovstukket med ett stål og slettet med et annet, finnes også bredden. Det virker uten CAD-modell. På testdelen gir det samme mål som modellen.
- Gir programmet ikke noe klart svar, brukes anslaget som før, og verktøyvinduet sier fra. Mål du har satt selv, går foran.

## Nytt i 2.6.0

- **STEP-filer åpnes direkte** i «Sammenlign med modell» (AP203, AP214 og AP242), også sammenstillinger og filer i tommer. Flatene gjøres om med høyst 0,005 mm avvik på vanlige deler. STL virker som før.
- Dra en STEP- eller STL-fil inn i vinduet, så legges den inn som modell for programmet som er åpent.
- Modellen leses i bakgrunnen, og plasseringen finnes så snart emnet er klart.
- Rettet: «Finn mål på stikkstål fra modellen» kunne gi feil bredde når STL-filen var grov, fordi punkter like utenfor delen ble målt som om de lå inni.

## Nytt i 2.5.2

- **Spindelavstand fra modellen:** når CAD-modellen er lagt inn, foreslår modellvinduet lengden på delen som avstand mellom spindlenes nullpunkt.
- **Finn mål på stikkstål fra modellen:** finner stikkbredde og programmert hjørne ved å prøve standardbredder mot modellen.
- **Hele kommentarblokken** ved verktøyskiftet leses, ikke bare linjen med TOOL ID: fabrikantkode, platetype og spissvinkel («GJENGESTAL 60 GRADER»).
- **Trinnbor** (bor med forsenker), også fra koder som `462.1-0850-026`.
- Formverktøy (FORM) regnes med hals, så de ikke skjærer med skaftet.

## Rettet i 2.5.1

- G41/G42 med vippet plan (G68, G68.2, B-akse) la radiusen langs verktøyet i stedet for sideveis, så et hull kunne bli for stort med to ganger radiusen. På andre spindel kunne fresen havne på feil side av konturen.
- Verktøyet i plottet står nå på den korrigerte banen.

## Nytt i 2.5

Den solide simuleringen er skrevet på nytt.

- **Ny emnemodell:** emnet lagres som stråler langs X, Y og Z med nøyaktige skjæringspunkter og flatenormaler (tri-dexel), og overflaten bygges med «dual contouring». Plane flater blir plane, hull runde og kanter skarpe, også på fem akser og i tverrhull. Gravering er lesbar.
- **Raskere avspilling:** arbeidet fordeles på kjernene i maskinen, og bare den delen av emnet som er endret, tegnes på nytt.
- **Verktøy i 3D:** vendeskjær med tykkelse og klaring, skaft, borestang og stikkblad, freser og bor med spor, hals, skaft, spennhylse og flens. Holderen kan være gjennomsiktig, hel eller skjult (skiftenøkkelen over plottet).
- **Hele verktøyet kontrolleres:** ilgang testes med hele skjæret, ikke bare spissen. Oppgitt hals, skaft, borestang og holder testes også under mating, og delen som treffer, blir rød. For hvert roterende verktøy vises hvor langt det må stikke ut for at holderen skal gå klar.
- **Mål som ikke er oppgitt, anslås:** skaft og lengde etter DIN 6535/6527, tapper etter DIN 371/376, dreieskaft 25 mm og borestang etter hullet. Treff med anslåtte mål gir ikke feil, bare en merknad i verktøyvinduet. `PCLNR 2525M12` og `A25R-SCLCR` i kommentaren gir skaft- og stangstørrelse.
- **Bane bare for verktøyet som går**, og visningen tilpasses emnet. Trykk «Tilpass» en gang til for å se hele banen.
- **Gjengetapper** skjærer gjenger med stigningen i programmet.
- Rettet: på QuickTurn og Fanuc uten B-akse ble tverrhull og kilespor frest langs Z. Retningen finnes nå fra bevegelsene.
- Rettet: freser uten oppgitt skjærlengde etterlot materiale når de gikk dypere enn standardlengden.
- Rettet: forslaget til avstand mellom spindlene tar hensyn til ilgang ned i et gjennomgående hull.

## Nytt i 2.4

Ideene er hentet fra OpenMill (MIT/Apache-2.0) og BlenderCAM/Fabex (GPL-3.0). All kode er skrevet på nytt her; ingenting er kopiert.

- **Sammenlign med modell** (Plott → Modell …): åpne CAD-modellen som STEP eller STL, og emnet farges etter avviket. Grønt er innenfor toleransen, blått er materiale igjen og rødt er tatt for mye. Programmet finner plasseringen selv, viser andelene og går til linjen som skar for dypt.
- **Farge etter verktøy** på det solide emnet, så du ser hvilket verktøy som laget hver flate.
- **Avvirkning og luftkutt:** verktøylisten viser avvirket volum og hvor mye av matingen som går i luft. Hvert verktøy viser høyeste cm³/min med linje, og banen kan farges etter avvirkning.
- **Lagre emnet som STL**, også midt i programmet.
- **Mer nøyaktig fresing:** rette bevegelser sveipes eksakt i stedet for å stemples, og verktøyaksen følger med når B eller C går under bevegelsen.

## Nytt i 2.3

- **Solid emne** (Plott → Solid emne): 3D-modell der dreiing, fresing og boring i alle retninger tar bort materiale på samme emne. Erstatter restmaterialet for dreiing fra 2.2. Emnet følger avspillingen, og «Snitt» viser det innvendige. Løse biter faller av.
- **Andre spindel på samme emne:** operasjonene på spindel 2 fortsetter på emnet fra spindel 1. Avstanden mellom nullpunktene, vinkelen ved overføring og speiling settes under Emne. «Foreslå fra programmet» gjetter målene ut fra banen; kontroller dem.
- **Verktøy i simuleringen:** liste over verktøyene i programmet med type og mål lest fra kommentarene (ISO-koder som CNMG 120408, holderkoder som PDJNL, «1.2 RAD. 55-DEG. DIAMOND», «D16 R1», «MGMN 300» osv.). Hvert verktøy kan justeres eller byttes mot et av 339 i katalogen, og egne verktøy kan lagres. Endringer huskes per verktøynavn og kommentar.
- Dreieplaten stilles slik at den går klar av banen, og tegnes i plottet sammen med omrisset av freser og bor.
- Gjenger skjæres som ekte skruelinjer, og G41/G42 tas med i det solide emnet. Programmet finner ut om banen er konturen eller fresens senter (slitasje); valget og radiusen i D-registeret kan settes per verktøy.
- Simuleringen er målt mot fire åpne deler med CAD-modell, blant dem en frest del fra NIST (827-9999-904): over 99 % av flatene ligger innenfor 0,1 mm.
- Rettet: `U` i G270–G276 på Integrex ble lest som C-akse og dreide konturen.
- Kontroll av ilgang gjennom materialet på begge spindler, og av hals og holder når målene er oppgitt.

## Nytt i 2.2

- Makro-feilsøker (F11): steg inn, over og ut av underprogrammer, kjør til markøren, overvåk variabler og uttrykk, stopp når en verdi endrer seg eller et vilkår blir sant, og regn ut uttrykk med verdiene akkurat der. Viser kallstakken.
- Restmateriale for dreiing (kan slås av og på under Plott → Dreiing): emnet tas bort etter hvert som verktøyene går, og vises i ZX. Ilgang i dreiemodus kontrolleres mot materialet som er igjen, ikke mot råemnet. Fresing utenfor senter tas ikke med.
- Skjærkompensasjon G41/G42: plottet viser senteret av skjærradien (lilla). Radiusen leses fra verktøykommentaren («0.8 RAD.», «R0.4», «10. DIA. ENDMILL») og kan overstyres under Verktøyradius.
- Flere kontroller: mating mens ingen spindel går, og egen toleranse for sirkelbuer (standard 0,02 mm).
- Bretting: hver operasjon (fra kommentarblokken foran verktøyskiftet) og hvert underprogram kan brettes sammen til én linje.
- Kodesnutter (Ctrl+J): lagret kode per maskin, med standardsnutter for Integrex, NTX og Fanuc. Merket kode kan lagres som ny snutt.
- Historikk: hver lagring tas vare på. Sammenlign med eller gå tilbake til en tidligere versjon.
- Jobbinfo: kunde, tegning, revisjon, ordre, antall, materiale og merknad, vist på oppsettarket.
- Retter: krasj ved dreiesyklus inne i en annen syklus sin kontur, minnefeil ved underprogramkall i en kontur, krasj ved svært store tall, stoppbetingelser som viste linjen før, og frysing når en nettverksmappe ikke svarer.

## Nytt i 2.1

- Båndmeny som i CIMCO Edit (Fil, Hjem, NC-funksjoner, Plott, Verktøy og tid, Sammenlign, Overføring, Vis), med ikoner. Kan felles inn.
- Stoppbetingelser for avspilling: stoppunkt, M0/M1, verktøyskifte, utenfor endebegrensning, ilgang under Z-grense, ilgang gjennom råemnet.
- Simuleringsrapport som går gjennom hele programmet og lister funn per linje (klikk for å gå dit).
- Plottfarge etter programmert mating eller faktisk fart (fargeskala med verdier). Simuler bare merket kode.
- NC-assistent (F2 eller høyreklikk): forklarer hvert ord på linjen, lar deg endre, slette og legge til adresser.
- Oppsettark som nettside (verktøyliste med avkryssing, nullpunkt, emne, tider, bilde av plottet), og verktøyliste som CSV.
- Tidslinje for to kanaler (G109 L1/L2 eller to vinduer): viser arbeid og venting, ventekoder som synkroniserer, og flaskehals. Totaltiden for to-revolver-program regnes nå samtidig.
- Overføring via mappe: maskinmapper på nettverk eller minnepinne, med navn etter O-nummer, filtype, linjeslutt (CRLF/LF) og tegnsett. Fanen «Maskiner» i sidepanelet viser filene i mappene og åpner dem med ett klikk.

## Kjøre
- **Windows:** `ChipHappens-X.Y.Z-Windows.exe` er én fil uten installasjon. Krever OpenGL 3.3 (alle skjermkort fra de siste ti årene).
- **Linux:** `ChipHappens-X.Y.Z-Linux.AppImage` (gjør den kjørbar). Kjører på distribusjoner med glibc 2.27 eller nyere (Ubuntu 18.04+, Debian 10+).
  AppImage trenger libfuse2. Uten den: `./ChipHappens-X.Y.Z-Linux.AppImage --appimage-extract-and-run`, eller bruk `chiphappens` fra kildekoden.
- Fildialogene på Linux bruker zenity eller kdialog, som følger med vanlige skrivebord.

Innstillinger og økt lagres i `%APPDATA%\ChipHappens` (Windows) eller `~/.config/chiphappens` (Linux), alltid med trygg lagring (midlertidig fil som byttes inn).

## Mappestruktur
- `src/engine/` – NC-motoren uten avhengigheter: parser, Macro B-tolk, simulering, analyse, differanse, tekstoperasjoner og tidsmodell.
- `src/ui/` – grensesnittet: editor, plott (OpenGL), sidepanel, dialoger.
- `tools/cli.cpp` – `nccli`, kommandolinjeverktøy for motoren (`nccli --file program.nc --tools` gir tidsrapport).
- `tools/compare.py` m.fl. – sammenligner C++-motoren med JavaScript-motoren (`../app/engine.js`) på alle testtilfeller.
- `third_party/` – Dear ImGui, GLFW, nlohmann/json, portable-file-dialogs.
- `fonts/` – Barlow og JetBrains Mono (SIL OFL). `data/data.json` – oppslag, sykluser og eksempler.

## Bygge
```
./build-linux.sh      # Linux (med Zig: kjører på eldre glibc)
./build-windows.sh    # Windows-exe fra Linux med MinGW-w64
```
Krever cmake, ninja og g++. For Linux også X11-utviklingshoder (libx11-dev, libxrandr-dev, libxinerama-dev, libxcursor-dev, libxi-dev).
Pakkene til en utgivelse lages med `./build-release.sh`. Versjonen står i filen `VERSJON`.
Etter endring i `fonts/` eller `data/`: kjør skriptet i `tools/embed.py` for å bygge `gen/embedded.cpp` på nytt.

## Teste
```
tests/kjor.sh            # motor mot JS, eksempler, håndregnede tester, STEP-leser (under ett minutt)
tests/kjor.sh alt        # alt
tests/kjor.sh fuzz       # ødelagte programmer og kommentarer med ASan/UBSan
tests/kjor.sh gui        # skriptede GUI-tester med ASan
tests/kjor.sh windows    # Windows-programmet i Wine
tests/kjor.sh privat     # testprogrammet for Integrex mot CAD-modellen (testdata/privat)
```
Hvert testverktøy i `tests/verktoy/` har bruken på første linje.

## Lisens
GPL-3.0, uten garanti. Lisensteksten ligger i `LICENSE` i kildekoden. Biblioteker og skrifter har egne lisenser.
