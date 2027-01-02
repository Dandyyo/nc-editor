# Kom i gang

**Norsk** · [English](Getting-started.md)

## Installere

Last ned filen for systemet ditt fra [utgivelser](https://github.com/Dandyyo/ChipHappens/releases).

| System | Fil | Slik gjør du |
|---|---|---|
| Windows | `ChipHappens-X.Y.Z-Windows.exe` | Dobbeltklikk. Det er ingen installasjon. |
| Linux | `ChipHappens-X.Y.Z-Linux.AppImage` | `chmod +x` på filen, og start den. |
| Linux uten AppImage | `ChipHappens-X.Y.Z-Linux.tar.gz` | Pakk ut, og start `chiphappens`. |

Programmet krever OpenGL 3.3. Starter ikke AppImage-filen, mangler trolig `libfuse2`. Da kan du starte den slik:

```
./ChipHappens-X.Y.Z-Linux.AppImage --appimage-extract-and-run
```

Kommer du fra NC Editor (2.6.2 eller eldre), kopieres innstillingene dine ved første start.

## Språk

Første gang følger programmet språket på maskinen din: norsk når systemet er på norsk, ellers engelsk. Bytt under **Vis → Innstillinger → Generelt**, øverst. Kommer du fra en versjon før 2.10, står det på norsk til du bytter.

## Din første simulering

Første gang åpner programmet noen eksempler, så du kan prøve med en gang.

1. Dra et NC-program inn i vinduet, eller trykk <kbd>Ctrl</kbd>+<kbd>O</kbd>.
2. Se nederst i vinduet at riktig maskin er valgt. Programmet gjetter ut fra koden. Velg selv hvis det er feil. Står ikke maskinen din der, kan du [lage den](Egne-maskiner.md).
3. Åpne **Plott → Emne** og legg inn råemnet. **Foreslå fra programmet** gir et utgangspunkt. Rett målene til det virkelige emnet, og trykk **Lagre**.
4. Kontroller at **Plott → Solid emne** er på.
5. Åpne **Plott → Verktøy …** og se at verktøyene er lest riktig. Rader merket «gjettet» eller «ukjent» bør du rette.
6. Trykk <kbd>F5</kbd> for å spille av.
7. Åpne **Plott → Simuleringsrapport**. Klikk på et funn for å gå til linjen.

## Videre

- [Emne og solid simulering](Emne-og-solid-simulering.md)
- [Verktøy i simuleringen](Verktøy-i-simuleringen.md)
- [Kontroll og simuleringsrapport](Kontroll-og-simuleringsrapport.md)
