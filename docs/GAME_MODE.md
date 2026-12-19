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

## Begränsningar och nästa steg

- Statiskt internt minne (BSS, task-stackar) frigörs inte; bara den dynamiska heapen.
- Om detta inte räcker (t.ex. för DOTT) är alternativet en separat OTA-appartition med egen sdkconfig (läge B).
- Äventyr-knappen i huvudmenyn öppnar en hubb med Chip's Challenge, BASS, Loom, Day of the Tentacle och Monkey Island 1 och 2; alla körs i spelläge.
- Supernova, Karaoke, tärningsspel och tidsfördrivet (Sudoku, Hitori, Patiens, Färgsortering) använder normalläge.
