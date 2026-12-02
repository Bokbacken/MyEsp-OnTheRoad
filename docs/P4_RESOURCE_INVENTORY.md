# ESP32-P4 – resursinventering (uppskattning)

Status: **uppskattningar** från källkod (stackstorlekar, prioriteter) och
loggar från v0.26.60. Inget här är mätt på de enskilda tasksen om inte
markerat **(mätt)**. RAM = intern RAM, PSRAM = extern. CPU är grov bedömning.

## Konfiguration som styr minnet

- `SPIRAM_USE_MALLOC=y`, `SPIRAM_MALLOC_ALWAYSINTERNAL=4096`,
  `SPIRAM_MALLOC_RESERVE_INTERNAL=65536`: allokeringar < 4 KB hamnar i
  intern RAM, resten i PSRAM. Många små allokeringar (WiFi, lwIP, httpd)
  äter därför intern RAM.
- Flash 32 MB: 2 × 7 MB app (OTA), FFat ≈ 17,9 MB, nvs 20 KB, coredump 64 KB.
- Display 480×800 MIPI-DSI; LVGL ritbuffertar 2 × 76 800 B i PSRAM.

## Uppspelning (Supernova, AVI+mp3 752×416, ~15 fps) – mätt v0.26.60

| Mått | Värde |
|---|---|
| Intern RAM ledig före start / efter spelare klara | 77 / 67 KB |
| Under uppspelning | ~72 KB (min 48 KB, största block 30 KB) |
| DMA-capable ledig | ~34 KB (dips 26 KB) |
| Video-blit | snitt ~17 ms, max 21–27 ms |
| Ring-buffert min | ~7000 / 8192 |
| Ljud | 22050 Hz mono |

Flaskhalsen är **intern RAM / DMA-RAM** (~30 KB), inte PSRAM.

## Tasks (stack = intern RAM om inte annat anges)

| Task | Körs | Stack | Prio | Uppsk. CPU | Kan stoppas? / påverkan |
|---|---|---|---|---|---|
| `lvgl` (UI) | alltid | stor (ej mätt) | – | 5–25 % (tick 33 ms under spel) | Nej |
| `audio` mixer | alltid | 8 KB | 6 | 2–5 % | Nej (ljud) |
| `board_power` (touch+PWR) | alltid | 3 KB | 2 | ~1 % (20 ms) | Nej (touch) |
| `battery_adc` | alltid | 3 KB | 2 | <1 % | Ja – batteriindikator försvinner |
| `rgb` | alltid | 2 KB | 1 | <1 % | Ja – status-LED |
| `ws_poll` (web) | alltid | 3 KB | 3 | 1–3 % | Ja i Supernova-läge – ingen webb-remote |
| my_web httpd | alltid (WiFi på) | ej läst | – | låg i vila | Ja – ingen webb/diagnostik/uppladdning |
| `kara_web` | alltid | 4 KB | 4 | låg | Ja – karaoke-webb |
| `log_sse` | alltid | 4 KB | 2 | låg, högre med diagnostiksida | Ja – ingen live-logg |
| `log_sd` | alltid | 4 KB | 1 | låg, SD-skrivningar | Ja – ingen logg till SD |
| `power_history` | alltid | 6 KB | 1 | låg | Ja – ingen effekthistorik |
| ESP-Hosted/WiFi (C6 via SDIO) | alltid | flera tasks + buffertar (~15,9 KB/RX-slot, ej mätt) | – | 3–10 % vid trafik | Bara via omstart (omstart av länken bröt RPC) |
| USB-audio host `usb_lib/cli/open` | vid USB-enhet | 4+4+6 KB | 5/4/4 | låg | Ja – ingen USB-ljud |
| `snscan` (bibliotek) | vid behov, nu en gång/boot | 8 KB | 1 | hög under scan ~19 s, väntar vid spel | Pausas redan vid uppspelning |
| `sd_recount` | en gång efter boot (+retry var 30 s ≤6) | 4 KB | 1 | kort | Redan engångs |
| `sd_trace` | endast diagnostik | 4 KB | 1 (kärna 1) | låg | Ja – diagnostik av |
| `sf2load` | vid karaoke-start | 6 KB | 3 | tillfälligt | Ej relevant i Supernova |
| `multi_scan`, `sudoku_sd` | vid behov | 8 KB vardera | 3 / 1 | tillfälligt | Ej relevant i Supernova |
| `fs_upload*`, `sd_format`, `fs_delete` | vid behov (webb) | 4–8 KB | 3 | tillfälligt, SD-tungt | Konkurrerar om SD – blockeras under uppspelning |
| `supernova_start/stop` | vid start/stopp | 8 / 4 KB | 5 | tillfälligt | – |
| esp_player/GMF (extractor, aud_dec/render, vid_dec/render, PPA) | endast vid spel | ej mätt | – | ~30–60 % (mätt indirekt: blit 17 ms/frame) | Är själva uppspelningen |

LVGL-timers (vila): 33 ms player, 230 ms pending, 300 ms browse, 500 ms web,
250 ms remote, 1 s klocka/inställningar, 100–200 ms wifi/home.

## Ungefärlig resursbild

| Resurs | Tillgängligt | Användning | Kommentar |
|---|---|---|---|
| Intern RAM | ~500 KB totalt | tight: ~48–77 KB ledig vid spel (mätt) | begränsande |
| DMA-RAM | del av intern | ~26–38 KB ledig (mätt) | SD/ljud/WiFi-buffertar konkurrerar |
| PSRAM | 32 MB | videobuffertar ~2,5 MB, LVGL 150 KB m.m. (uppsk.) | gott om utrymme |
| Flash | 7 MB/app, 17,9 MB FFat | appstorlek: se CI-artefakt (ej inmätt här) | |
| CPU | 2 × RISC-V 400 MHz | video+UI+WiFi delar kärnorna | ~15 fps är praktiskt tak |
| SD | 4-bit 40 MHz | läsning delas med webb/scan | uppspelning prioriteras |
| WiFi | SDIO till C6 | praktisk hastighet begränsar webbuppladdning | |

## Förslag: "Supernova-läge" (omstart, lämnas via omstart)

Kandidater att inte starta: `log_sse`, `log_sd`, `sd_trace`, `power_history`,
`battery_adc`, `rgb`, `kara_web`, spel-/karaoke-relaterade tasks, USB-audio,
mDNS/SNTP och valfritt hela webbservern + WiFi.

Uppskattad vinst (ej mätt): stackar ≈ 25–40 KB intern RAM, plus httpd-/lwIP-/
WiFi-buffertar om webben stängs av (potentiellt tiotals KB till, och mer
DMA-RAM). Pris: ingen webbremote, diagnostik eller uppladdning under läget.

Rekommenderad väg: gör läget stegvist (1) stäng loggning/diagnostik/effekthistorik,
(2) mät DMA/intern heap med den befintliga heap-loggen, (3) först därefter
överväg att stänga webb/WiFi. WiFi kan inte startas om i drift (ESP-Hosted-RPC),
därför omstart.

## Att mäta härnäst

- Per-task stack high-water-mark och CPU via `vTaskGetInfo`/run-time stats.
- `idf.py size-components` för P4-appen (flash/RAM per komponent).
- Heap före/efter varje avstängd task i prototypläget.
