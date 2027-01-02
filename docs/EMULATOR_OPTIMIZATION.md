# Optimeringar i Tim/otr_dos: sammanställning och lärdomar

Underlag för PC-spåret (`components/otr_pc386`). Källa: `CHANGELOG.md` (0.30.x-serien) och ägarens hårdvarologgar.
Siffror är de som då rapporterades; de är inte omätta om inget annat anges. Sammanställningen är ett arbetsdokument, inte en
garanti för att samma åtgärd ger samma effekt i pc386.

## Vad som gav effekt

| Åtgärd | Effekt (enligt changelog) |
|---|---|
| Snabb tolkväg `Cpu::fastRun`: trådad dispatch (computed goto), instruktionsbyte via värdpekare (tiny386-stil) | Infördes framför den gamla `step()`; effekten mättes via MIPS-raden |
| Emuleringstasken flyttad från kärna 0 till kärna 1 | Ljudmixern (prio 6, OPL/PCM) på kärna 0 kostade 173-220 cykler/instruktion mot ~130 utan ljud |
| Emuleringstask prio 1 i stället för 3 | CPU-bunden task svalt lvgl-tasken; bilden låg långt efter spelet |
| Bilden skalas/roteras av PPA rakt in i panelens framebuffer | CPU slipper skala pixel för pixel; ersatte hela CPU-skalningen |
| Publicera bara när videominnet ändrats, inkrementellt; `renderPlanar` med en 32-bitsläsning per 8 pixlar | Publicering kostade ~230 ms/s innan; därefter kunde klockan höjas 3,0 → 4,0 MIPS |
| Hoppa över väntloopar i emulerad tid (`fix=idle`, `.opt` `wait-flag-loop`, Cosmos bildgränsare) | Loggen visar `skipped N kinstr/s`; Cosmos gränsare var 48-66 % av tiden |
| `INC`/`DEC` och carry-hopp läser väntande carry direkt i stället för alla lata flaggor | Hetaste avpackningsloopen använder `inc [bp-n]` varje varv |
| Hetaste loopen (4- till 8-bitars sprite-avpackare) körs som inbyggd kod, igenkänd på kodbytes | 1,3 → 1,6 MIPS i spel; bildhastighet oförändrad (~14 fps) |
| Spelläge: ingen Wi-Fi/webb, mer ledigt internminne | BLE aktivt gav 0,4-1,1 MIPS mot ~1,7 (C6-länken); därför spelläge |
| Klockpacing (`ips`, 1,5-4,0 MIPS) | Spelklockan följer `instrCount / ips`; enheten som inte hinner går långsammare men jämnt |
| Profilverktyg (PC-prov var 2000:e instruktion, `prof`-rader, cykler/instruktion, heta 4 KB-sidor, perf-logg till SD) | Gjorde att varje val nedan kunde mätas i stället för gissas |

## Vad som INTE gav effekt (och togs bort igen)

| Försök | Resultat |
|---|---|
| Tolken i IRAM | 1,12 mot 1,15 MIPS, kostade ~22 KB internminne; borttagen |
| Spegling av heta gästsidor i internminne (4 KB-sidotabell) | ~1,05 med mot 1,15 utan; cachen täckte redan det heta |
| Internminnesfönster för VGA-planen | Träffade 14-37 % av åtkomsterna, ingen mätbar vinst |
| 256 KB L2-cache-inställning | Bootade inte (`Could not reserve internal/DMA pool`); borttagen |
| MPU-401/GM via SoundFont | ~10 % av en kärna och ~1 bild/s, ingen vinst i spelet |
| tiny386 som kärna i Tim (bänk) | Inte snabbare än vår tolk på enkla instruktioner; borttagen. Loopar med föravkodade block mättes aldrig klart |
| Hopptabeller för `switch` | Experiment, effekt mättes av MIPS-raden, inte antagen |

## Lärdomar

1. **Mät först.** Profilen visade att gissningarna (IRAM, cache) sällan var flaskhalsen; publicering, väntloopar och
   kärnfördelning var det.
2. **Konkurrens på kärnorna väger tungt.** Ljudmixer, lvgl och C6-länken (BLE/Wi-Fi) åt mer än tolken själv. Spelläge och
   fast kärnplacering gav mer än mikrooptimering.
3. **Gör inget arbete som inte syns.** Bara ändrade rader, bara när minnet ändrats, hoppa över tomgång.
4. **Flytta pixelarbete till PPA** (skala, rotera) och håll CPU åt emulering.
5. **Värmekartor före minnesflytt.** Internminnet är litet (~85 KB fritt i spelläge); dyra flyttar gav ingen vinst.

## Tillämpat på pc386 (PC-spåret)

Redan på plats: PPA-skalad presentation, bara ändrade bilder, spelläge, JIT för heta block. Ägarens keen4-logg (96 mätpunkter,
`terminal-20270102-001442-879.txt`): snitt 2,7, högst 9,3, lägst 0,02 M instr/s; ~6 bilder presenterade per sekund. Takten
svänger kraftigt, vilket pekar på JIT-kompilering och PSRAM-åtkomst snarare än en jämn tolkgräns.

Förslag, i mätordning (inget av detta är genomfört):

1. **Profil i pc386**: samma PC-provtagning och cykler/instruktion som i Tim, plus tid per del (`pc_step`, VGA-rendering,
   `esp_cache_msync`, PPA, `vTaskDelay`). Loggen skiljer då CPU, grafik och väntan.
2. **JIT-cachens träffbild**: antal kompilerade block, tömningar och tid i kompilatorn per sekund; svängningarna ovan är
   den starkaste ledtråden.
3. **Grafiken**: `vga.c` renderar till RGB565 på CPU. Mät kostnaden per `pc_vga_step` (var 10:e ms) och lägg
   uppdateringen på ändrade rader/lägen; PPA gör redan skalningen.
4. **Väntloopar**: pc386 går efter verklig tid (tiny386:s PIT använder `get_uticks()`), inte efter instruktionsantal som
   Tim. Att hoppa över en väntloop ger därför ingen högre spelhastighet där; den sparar bara värdtid. Vinsten för pc386
   ligger i de heta *beräkningsloopar* som kartan nedan visar (till exempel Keens Huffman-uppackare).
5. **Gästminne**: i dag 16 MB gäst i PSRAM. Många DOS-spel klarar 4-8 MB, vilket ger färre cachemissar; mät innan.
6. **DMA2D**: i P4 är det PPA-blocket (skala, rotera, blanda, färgkonvertera) som redan används. Det ersätter inte
   emuleringens CPU-arbete. Möjlig användning är att flytta kvarvarande bildkonvertering (t.ex. palett- eller lägesbyte)
   från CPU. Vad IDF 6.2 ändrar här är inte undersökt; verifiera mot dokumentationen innan något byggs.
## Karta över heta loopar (värdprofil)

Verktyget `tools/dosprof.cpp` kör ett DOS-program utan skärm i Tim på PC:n, provtar CS:IP och skriver ut de hetaste
kodfönstren med bytes. Bygg och kör:

```
g++ -std=c++17 -O2 -Icomponents/otr_dos/include tools/dosprof.cpp components/otr_dos/otr_dos.cpp components/otr_dos/otr_x86.cpp components/otr_dos/otr_opt.cpp -o dosprof
dosprof <spelmapp> <program.exe> [miljoner instruktioner] [ips] [fil.opt]
```

Enter, blanksteg och Esc trycks i tur och ordning var 3:e miljon instruktioner för att ta sig förbi menyer. Med `.opt`-fil
skrivs också hur stor andel av instruktionerna som hoppades över. Profilen visar bara det som händer i titel och meny;
spelets egna loopar kräver riktig spelning (skript med knapptryck är en möjlig fortsättning). Mätt på 200 M instruktioner:

| Spel | Hetaste kod | Typ | Åtgärd |
|---|---|---|---|
| Keen 4, Keen 5 | `WaitTicks`: jämför 16-bitars timerräknare med förra värdet, 44 % / 35 % av titelfasen | väntloop | `counter-wait-loop`, `docs/opt/keen-id.opt` (0.32.69) |
| Keen 4, 5, 6, Dreams | Huffman-uppackare (`8A 2C 46 B1 01 84 CD 75 ...`), 6-29 % vid laddning | beräkning | kandidat för inbyggd rutin (som spriteuppackaren i Tim) |
| Keen 6 | EGA-skrivloopar (`1DDC:065A`, `146C:0784`) | grafik | ej analyserad |
| Comic 1 | `cmp byte cs:[X],1 ; jnz back` (timerflagga), 15 %; huvudloop 80 % | väntloop | nytt mönster behövs (`wait-flag-loop` med CS-prefix) |
| Comic 2 | `cmp byte cs:[X],0 ; jz back` (`2E 80 3E .. 74 F8`), ~70 % | väntloop | samma |
| Cosmo 1 | `cmp word [X],0Dh ; jb back` | väntloop | redan inbyggd (`idleSkip`) |
| Lemmings | `cmp byte [X],FFh` | väntloop | redan med (`lemmings.opt`) |
| Arkanoid | BIOS-tick | väntloop | redan med (`arkanoid.opt`) |
| Pac-Man | `in al,dx ; test al,8 ; jz back` (CGA-retrace, port 3DAh) | väntloop | ej gjort |
| Bash 1, 2 | läser port 201h (spelspak) i tät loop | port | ej gjort |
| Galaxian | sprite-ritning, 90 % | beräkning | kandidat |
| Defender, Frogger | väntar i HLT/BIOS-stub | idle | redan tomgång |
| Clyde, CC1, Tim, Jill | spridd, ingen enskild hetloop | - | - |

Slutsats: väntloopar hjälper Tim (virtuell tid) men inte pc386 (verklig tid). För pc386 är de intressanta posterna
beräkningsloopar och grafikskrivningar; samma `.opt`-format kan bära dem (mönster på bytes, alltid overksamt vid fel).