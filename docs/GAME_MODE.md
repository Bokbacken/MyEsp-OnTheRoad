# Spelläge (game mode)

Minnesintensiva ScummVM-spel (Loom, Beneath a Steel Sky, senare DOTT m.fl.) behöver internt RAM och DMA-minne som nätverksstacken
(esp_hosted mot C6, Wi-Fi, lwip, TLS, webbserver, uppdateringskontroll) normalt upptar.

## Hur det fungerar

- `main/game_mode.*`: en engångsflagga `otr_boot/gm` i NVS.
- `GameMode::enterFor("chips"|"loom"|"sky"|"tentacle"|"monkey"|"monkey2"|"indy3"|"indy4")` (anropas först i `UiLoom::show()` / `UiSky::show()`) sparar flaggan och startar om.
- `app_main` läser och rensar flaggan direkt efter NVS-init. I spelläge hoppas Wi-Fi, host-radio, webb och uppdateringskontroll över;
  skärm, SD, ljud, touch och RTC startar som vanligt. Klockan kommer från RTC-kretsen (ingen NTP behövs).
- Spelet startas direkt (spelarval, sedan motorn). Alla vägar tillbaka till huvudmenyn (`UiYatzy::showMenu`) startar i spelläge om
  till normalläge.
- Flaggan är engångs: en krasch eller ström av/på ger normalläge.
- Heap mäts vid start: loggraden `game mode '<id>': internal free ..., largest ..., DMA largest ..., PSRAM free ...`.

## Minnesregler för spel- och portkod (obligatoriska)

Spelläget är samma image som normalläget. Allt statiskt (`.data`/`.bss`) i internt RAM laddas vid varje boot, även i normalläge
där spelet aldrig körs. Därför gäller för all spel-, emulator- och portkod:

1. Inga stora globala/`static` buffertar, tabeller eller strukturer i internt RAM. Nollinitierade data märks med `EXT_RAM_BSS_ATTR`
   (i Keen `EXT_RAM_ATTR`); `-fcommon`-globaler i C-portar räknas också (ett sektionsattribut gör dem icke-COMMON).
2. Helst allokeras spelets data dynamiskt (`heap_caps_calloc(..., MALLOC_CAP_SPIRAM)`) när spelet startar och frigörs vid avslut.
3. Initierade tabeller (`.data`) som inte måste ändras ska vara `const` (hamnar i flash). Föränderliga tabeller kopieras till PSRAM vid start.
4. Allt som DMA/SDIO/Wi-Fi behöver (internt DMA-minne) får aldrig tas av spelkod i normalläge.
5. Mät efter varje ny port: jämför interna statiska RAM-summan (IRAM+`.data`+`.bss` i `.map`) mot föregående version.
   Ökning över ca 4 KB per port måste motiveras i CHANGELOG. Historik: 306 KB (0.29.0), 341 KB (0.30.0), 414 KB (0.30.16).

## Uppdateringsläge (update mode)

Knappen på Administration-sidan (Inställningar → Administration, PIN-skyddad) bootar om med spel-läges-flaggan `update`: bara Wi-Fi, webbserver och OTA-uppladdning startas (ingen SD-omräkning, uppdateringskontroll eller spelkod). Skärmen visar Wi-Fi-status, IP och minne; Avsluta bootar tillbaka. Samma image som normalt läge, så statiskt RAM är oförändrat. Ej verifierat på hårdvara.

## Begränsningar och nästa steg

- Statiskt internt minne (BSS, task-stackar) frigörs inte; bara den dynamiska heapen.
- Om detta inte räcker (t.ex. för DOTT) är alternativet en separat OTA-appartition med egen sdkconfig (läge B).
- Äventyr-knappen i huvudmenyn öppnar en hubb med Chip's Challenge, BASS, Loom, Day of the Tentacle och Monkey Island 1 och 2; alla körs i spelläge.
- Supernova, Karaoke, tärningsspel och tidsfördrivet (Sudoku, Hitori, Patiens, Färgsortering) använder normalläge.
