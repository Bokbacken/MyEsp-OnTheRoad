# Changelog

Version history and historical delivery notes for MyEsp-OnTheRoad.
For current capabilities and setup, see [README.md](README.md).

Add new entries above the historical archive, newest first. Describe actual
changes and migration requirements; distinguish automated checks from
owner-reported hardware verification. A merged change is not automatically
a published GitHub Release.

## 0.32.88

- PC-spåret (diagnostik): bildfilerna från 0.32.87 visar att felen (saknade bokstäver, grå och gröna block i startskärmen) finns i bilden som emuleringen ritar, inte i visningen; spelbilden var ren i dumparna. Finns filen `/sdcard/pc386_nojit` görs ingen inbyggd kod (JIT) och processorn kör bara de förtolkade blocken. Försvinner felen är det JIT-kompilatorn som räknar fel. Ej verifierat på hårdvara.

## 0.32.87

- PC-spåret (diagnostik): `pc386_fullredraw` gav inga förändringar (störningarna fanns kvar i både text och grafik), så de kommer inte från hoppa-över-ritningen. Finns filen `/sdcard/pc386_dumpfb` sparas bilden som emuleringen ritat som `/sdcard/pc386_fb1.bmp`, `_fb2.bmp` och `_fb3.bmp` efter 20, 40 och 60 s. Visar BMP-filen samma fel som skärmen sitter felet i emuleringen; är den ren sitter det i visningen. Ej verifierat på hårdvara.

## 0.32.86

- PC-spåret (diagnostik): finns filen `/sdcard/pc386_fullredraw` ritas varje bild helt, utan att ord, rader eller textceller hoppas över. Försvinner störningarna med filen ligger felet i den ändringsbaserade ritningen; annars ligger det i själva emuleringen. Utan filen är beteendet som i 0.32.85. Ej verifierat på hårdvara.

## 0.32.85

- PC-spåret: rättar ett fel i 0.32.84 där PPA-vägen fick höjden 0 och därför aldrig visade någon bild (utan filen `/sdcard/pc386_cpublit` syntes inget). Med CPU-vägen (0.32.84) fanns bildstörningarna kvar, så de kommer inte från PPA. Ej verifierat på hårdvara.

## 0.32.84

- PC-spåret (diagnostik): finns filen `/sdcard/pc386_cpublit` när spelet startas skalas och roteras bilden med processorn i stället för PPA, för att se om störningarna i bilden kommer från PPA/skärmminnet. Utan filen är allt som i 0.32.83. Cache-synken av bilden räknas nu ut på riktiga adresser. Ej verifierat på hårdvara.

## 0.32.83

- PC-spåret: där spelet ritar varje punkt och rad dubbelt (320x200 i EGA och läge 13h) ritas nu en riktig 320x200-bild i stället för 640x400, en fjärdedel av pixlarna. Visningen skalar bara själva bilden (upp till 600 px bred) i stället för hela 800x600-bufferten. Ej verifierat på hårdvara.

## 0.32.82

- PC-spåret: timertick som missades medan emulatorn ritade bilden (upp till 8 perioder) tas nu igen i stället för att kastas. Tidigare gick spel som räknar tid med timern (Keen 4) långsamt vid scrollning, eftersom ritningen tog flera tick. Ej verifierat på hårdvara.

## 0.32.81

- PC-spåret: bildtaket sänkt till 15 bilder/s och radspårningen för EGA 320x200 är på igen. Med 0.32.80 gick ca 45 % av tiden till ritning och bildskickning vid scrollning i Keen 4. Ej verifierat på hårdvara.

## 0.32.80

- PC-spåret: loggningen stal tid under spel. Textdumpen (25 rader över serieporten var 2:a sekund, och i grafikläge ändras minnet hela tiden så den gick varje gång) körs nu bara utan spel, och profilrapporten går var 30:e sekund i stället för var 5:e när ett spel körs. Ej verifierat på hårdvara.

## 0.32.79

- PC-spåret: bildtakt och retrace (Keen 4 var segt och hade flimrande streck). Retrace-bitarna följer nu klockan (60 Hz) och bilden tas i början av varje retrace, strax innan ett program kan se den; tidigare avancerade retrace bara var 10:e ms (ca 33 Hz). Grafiktaket höjt från 20 till 30 bilder/s (tidigare ritades ca 14 av ca 27 begärda). Testläge: radspårningen är avstängd för 320x200 16-färgsläge (EGA), för att utesluta den som orsak till flimret. Tangentdiagnosens printf borttagna. Ej verifierat på hårdvara.

## 0.32.78

- PC-spåret: ljud. AdLib, Sound Blaster och PC-högtalare fanns i emulatorn men ingenting skickade deras utdata till appens mixer. Gästens mixer körs nu i takt med klockan och nedmixas till mixerns 22,05 kHz mono (ringbuffert 16 KB i PSRAM). Ej verifierat på hårdvara.
- PC-spåret: pekknappar. Back-knappen skapades aldrig (skärmen har ingen rubrik, så `Theme::screenBack` gav ingenting). I marginalerna bredvid bilden finns nu Back, Esc, Enter, Space, Y, N, piltangenter, Ctrl, Alt och Shift; knapparna hålls av pekkontakterna så två kan tryckas samtidigt. Ej verifierat på hårdvara.

## 0.32.77

- PC-spåret: pil som fastnade. Loggen visade orsaken: spelet läser varje scancode-byte två gånger (sin egen rutin och BIOS). När en släppning och ett nytt tryck kom nästan samtidigt låg två byte i kön, så den andra läsningen tog nästa byte och spelets rutin missade släppningen (`E0 CB` följt av `E0 4D`). Tangenthändelser skickas nu först när föregående tangent är läst och minst 4 ms gått. Diagnosloggen från 0.32.76 finns kvar. Ej verifierat på hårdvara.

## 0.32.76

- PC-spåret, diagnosbygge: loggar varje tangenthändelse som skickas in (`kbd put`) och varje byte spelet läser från tangentbordsporten (`kbd read`), för att hitta varför en pil ibland fastnar. Ingen funktionsändring. Ej verifierat på hårdvara.

## 0.32.75

- PC-spåret: en tangentsläppning kunde försvinna när indatakön (64 platser) hann fyllas av muspekarhändelser medan emulatorn var upptagen, och då fortsatte spelet gå åt ett håll. Musrörelser slås nu ihop med föregående musrörelse i kön och tangenthändelser får ersätta äldsta musrörelse om kön ändå är full. Orsaken är inte bekräftad på hårdvara. Ej verifierat på hårdvara.

## 0.32.74

- PC-spåret: grafikuppdateringen (58 % av tiden i Keen, cirka 36 ms per ritning) använder nu tiny386:s egna snabba vägar som tidigare låg avstängda: `VGA_PLANAR_FAST` (16-färgslägen ritas åtta pixlar åt gången och oförändrade ord hoppas över) via `VGA_STORE_CHANGED`, och `VGA_LINE_TRACK` (bara rader med ändrat videominne ritas). Bilden ska vara oförändrad. Ej verifierat på hårdvara.

## 0.32.73

- Internt RAM i rent ESP32-läge: pc386 (0.32.57) la fast cirka 50 KB internt RAM i binären även när spelet inte kördes (32 KB TLB-cache `ftlb_both`, 4 KB profiltabell och cirka 16 KB `IRAM_ATTR`-kod). TLB-cachen allokeras nu först när pc386 kör (internt RAM, PSRAM som reserv), profiltabellen ligger i PSRAM och pc386-koden körs från flash via cache i stället för IRAM. Förväntat: `meminv` total cirka +50 KB och fritt minne efter boot cirka +50 KB jämfört med 0.32.72. Ej verifierat på hårdvara; hastigheten i pc386 kan påverkas av att koden inte längre ligger i IRAM.

## 0.32.72

- PC-spåret: mätkörningen (`pc386.test`) skickar inga tangenttryck längre (inga `B:`, `LM600` eller mellanslag); bara spelbibliotekets startkommando skrivs. Profilen loggar även grafikuppdateringar per sekund som begärs, hoppas över av 20/s-taket och ritas (`prof vga refresh/s`), eftersom 0.32.71 inte ändrade VGA-andelen (ca 58 %). Ej verifierat på hårdvara.

## 0.32.71

- PC-sp�ret: profilen (0.32.70, Keen 2) visade att VGA-uppdateringen tog ca 58 % av tiden och emulerad CPU bara ca 22 % i spelet; uppdateringen k�rdes 100 g�nger/s medan panelen visar 20. Grafikuppdateringen �r nu begr�nsad till 20/s (VGA_GRAPHIC_FPS_CAP=20). Ej verifierat p� h�rdvara.

## 0.32.70

- PC-spåret: profilbygge. Var 5:e sekund loggas tidsfördelning (CPU-kärna, enheter, VGA-uppdatering, panelvisning, yield), CPU:ns VGA-skrivningar per sekund, JIT-statistik (andel instruktioner i inbyggd kod, kompileringstid, kodstorlek) och de fyra hetaste 64-byteblocken med bytes. Se `docs/PC386.md`. Inga funktionsändringar. Ej verifierat på hårdvara.

## 0.32.69

- Tim: ny `.opt`-mönstertyp `counter-wait-loop` hoppar över id Softwares `WaitTicks` (Keen 4 och 5: 44 % respektive 35 % av instruktionerna under titelfasen i värdmätning). Exempel `docs/opt/keen-id.opt`; sätt `optimize=keen-id.opt` i `game.ini`. Nytt värdverktyg `tools/dosprof.cpp` hittar heta loopar; sammanställning i `docs/EMULATOR_OPTIMIZATION.md`. pc386 påverkas inte (går efter verklig tid). Ej verifierat på hårdvara.

## 0.32.68

- PC-spåret: ny speltyp `pc386` i spelbiblioteket (startknapp, ingen `pc386.test` behövs). `game.ini` pekar ut avbilder med `img-a`, `img-b`, `img-c` (filnamn, `.img` valfritt; söks i spelmappen och sedan `/sdcard/img`). Avbilder upp till 2,88 MB blir disketter (A:, sedan B:, högst två), större blir hårddisk (C:). `args` skrivs som kommando efter start. Tillbaka avslutar gästen och startar om till normalt läge. Nytt verktyg `tools/make_hdd_img.py` bygger en FAT16-hårddiskavbild (standard 80 MB) från en mapp; bara 8.3-namn tas med. Ej verifierat på hårdvara.

## 0.32.67

- Rättar 0.32.66: spelläget `pc386` saknade en gren i uppstarten, så enheten startade direkt om till normalt läge innan gästen hann visas. Ej verifierat på hårdvara.

## 0.32.66

- PC-spåret: `pc386.test` startar nu gästen i spelläge (ingen Wi-Fi/webb, mer ledigt minne); när testet slutar eller Tillbaka trycks startar enheten om till normalt läge. Loggen visar även största lediga interna block (P4 har inget separat IRAM; kod kan köras från internminne). Ej verifierat på hårdvara.

## 0.32.65

- PC-spåret: BLE-tangentbord och BLE-mus styr gästen (sparade enheter ansluter automatiskt). Tangenter översätts till Linux-koder via en låst kö som körs i emulatorns egen task. Ej verifierat på hårdvara.

## 0.32.64

- x86-PC-sp?ret (m?tversion): `pc386.test` kan ha rad 2 och 3 med diskettfil i `/sdcard/img` (B:) och kommando som skrivs efter start, t.ex. `120`, `keen2.img`, `KEEN2`. Utan dem g?ller `b.img` och Landmark-skriptet. Ej verifierat p? h?rdvara.

## 0.32.63

- x86-PC-spåret (mätversion): VGA-uppdateringen (`pc_vga_step`) anropades aldrig, så bildminnet förblev svart i VGA-testet. Anropas nu var 10:e ms. Ej verifierat på hårdvara.

## 0.32.62

- x86-PC-spåret (mätversion): cache töms mot PSRAM innan PPA läser bilden, och loggen visar antal omritningar, visade bilder och icke-svarta ord i bildminnet för att hitta varför VGA-testet gav svart bild. Ej verifierat på hårdvara.

## 0.32.61

- **x86-PC-spåret, VGA-test:** med `/sdcard/otr/pc386.test` visas gästens bild (800×600 RGB565) nu på panelen i liggande läge, skalad 12/16 med PPA (ny skärm `main/ui_pc386.cpp`); bilden uppdateras högst var 50 ms när VGA-minnet ändrats. Testet loggar också internt och DMA-kapabelt minne före start och var 5:e sekund (ägarens logg visade DMA "min free 8" vid 0.32.60; orsaken är ännu inte utredd). Ej verifierat på hårdvara.

## 0.32.60

- **x86-PC-spåret:** FreeDOS 1.4 startar från diskettavbilden och når prompten `A:\>` (ägarens logg från 0.32.59; körning från PSRAM med JIT fungerar). Mätvärdet i testet räknar nu instruktioner direkt från kärnan (`cpui386_get_cycle`) i stället för en övre gräns; testloopen ger vilotid åt tomgångsuppgiften så att `task_wdt` inte längre varnar; textskärmen loggas bara när den ändrats. Bygget är provat endast i CI; ej verifierat på hårdvara.
- **x86-PC-spåret:** `/sdcard/img/b.img` kopplas som diskett B: om den finns. `tools/make_floppy_img.py <katalog> <b.img>` gör en FAT12-avbild (1,44 MB) av en katalogs filer, till exempel för Landmark.
- **CI:** ccache för P4-bygget (`build.yaml`); effekten på byggtiden är ännu inte mätt.

## 0.32.59

- **x86-PC-spåret:** JIT-koden körs nu från PSRAM utan krasch (0.32.58, ägarens logg). `freedos.img` är en diskettavbild (1,44 MB) som BIOS:en startade som hårddisk och därför inte kunde starta från. Avbilder på högst 2,88 MB kopplas nu som diskett A:, större som hårddisk. Bygget är provat endast i CI; ej verifierat på hårdvara.

## 0.32.58

- **x86-PC-spåret:** 0.32.57 kraschade i JIT-steget ("Instruction access fault" vid körning från PSRAM) eftersom chipversion v3 får PMP-skydd som gör PSRAM endast läs/skriv. `CONFIG_SPIRAM_PRE_CONFIGURE_MEMORY_PROTECTION` är nu avstängt för P4 så att JIT-kod kan köras från PSRAM. BIOS:en hann starta och läsa RAM-storleken i 0.32.57. Bygget är provat endast i CI; ej verifierat på hårdvara.

## 0.32.57

- **x86-PC-spår (förhandsversion, enbart mätning):** ny komponent `components/otr_pc386` med tiny386/ESPC386:s x86-kärna (föravkodade block + SLJIT-JIT för heta block), full VGA, SB16/AdLib och IDE. Tim (`otr_dos`) är oförändrad. Komponenten har ingen meny eller bildvisning än; den startar bara ett huvudlöst test. Lägg filen `/sdcard/otr/pc386.test` på SD-kortet (valfritt med antal sekunder, 10-600, standard 60); filen raderas vid start så en krasch inte ger omstartsloop. 20 s efter start bootar testet `/sdcard/bios/bios.bin`, `/sdcard/bios/vgabios.bin` och `/sdcard/img/freedos.img` och loggar på serieporten ungefärligt antal instruktioner per sekund samt gästens textskärm. BIOS- och diskavbildningsfilerna medföljer inte; ägaren lägger dit dem. Syftet är att visa om JIT (kod som körs från PSRAM) fungerar på kortets chipversion och hur snabb kärnan är. Källkoden är tiny386 (BSD-3-Clause) i commit 27d1ec2 av ESPC386:s gren, SLJIT (BSD-2-Clause); licenserna ligger i `components/otr_pc386/tiny386/`. Bygget är provat endast i CI; ej verifierat på hårdvara.

## 0.32.56

- **Bygget använder ESP-IDF v6.2-beta1 (tidigare v6.1):** P4-bygget i `build.yaml` och `release.yaml` samt README:s bygginstruktioner. Inga källkodsändringar krävdes; `main/idf_component.yml` kräver fortfarande `>=6.1`. ESP32-C6-värdfirmware ligger kvar på v6.1. Ägaren har rapporterat att bygget startar på enheten och att Lemmings fungerar (bygget 0.32.55 med IDF 6.2, 2027-01-01 12:00). Ägaren har även provkört Lemmings och Landmark på 0.32.56. Övrigt ej verifierat på hårdvara. v6.2 är en betaversion; gå tillbaka till v6.1 vid problem.

## 0.32.55

- **Intern flash (FFat) byter filsystem till LittleFS:** FAT p? flash skadades upprepade g?nger p? b?da P4-enheterna vid avbrutna skrivningar. LittleFS ?r str?mavbrottss?kert (copy-on-write). Partitionen `ffat` ?r of?r?ndrad, s? ingen ny partitionstabell kr?vs. Vid f?rsta start med denna version l?ses ett befintligt FAT-inneh?ll (upp till 256 poster / 4 MB) in i PSRAM, partitionen formateras som LittleFS och filerna skrivs tillbaka automatiskt. Ett tomt flash-minne formateras direkt som LittleFS. En skadad LittleFS-volym l?mnas or?rd (montering misslyckas) tills reparation g?rs uttryckligen. Mounten heter fortfarande `/ffat`. Under sj?lva migreringen (n?gra sekunder, en g?ng) f?rloras data vid str?mavbrott; ha g?rna en SD-backup f?rst. Objektnamn upp till 255 byte (`CONFIG_LITTLEFS_OBJ_NAME_LEN`). Ej verifierat p? h?rdvara.

## 0.32.54

- **Diagnostik: Info-loggnivån sparas över omstart:** tidigare återställdes Info till Varning vid varje omstart, så serieloggen missade händelser precis före en omstart (t.ex. när FFat blev korrupt). Nu sparas Fel/Varning/Info; Debug gäller fortfarande bara tills nästa omstart. SD-loggning är fortsatt en separat inställning (av som standard). Ej verifierat på hårdvara.
- **FFat härdas mot korruption:** (1) `writeAtomic` tar numera en `.bak` av gamla filen i stället för att radera den före `rename`, så en omstart mitt i skrivningen inte förlorar filen; vid montering återställs saknade filer från `.bak`. (2) En shutdown-hook (gäller alla `esp_restart()`, även spelläge-omstart) stänger händelseloggen och avmonterar FFat rent innan omstart. Orsaken till tidigare korruption är inte påvisad; nästa steg är att byta FFat till LittleFS. Ej verifierat på hårdvara.

## 0.32.53

- **DOS: fix `noblaster` (Lemmings-regression):** sedan 0.30.91 annonserar emulatorn ett Sound Blaster via `BLASTER=` i milj?n. Lemmings v?ljer d? sitt SB-sp?r och stannar med svart sk?rm efter "Starting?". Med `fix=noblaster` (t.ex. `fix=ega64,idle,noblaster`, ?ven i spelwebben) utel?mnas variabeln och Lemmings g?r p? AdLib som f?rut. Reproducerat och bisectat p? PC-v?rden (`BLASTER` ?r orsaken). Av som standard f?r ?vriga spel. Ej verifierat p? h?rdvara.

## 0.32.52

- **DOS: INT 21h/4Bh (starta program) stöds nu på riktigt:** föräldern ligger kvar i minnet medan barnet kör och återupptas när barnet avslutar (4Ch), och 4Dh returnerar barnets felkod. Behövs av startkedjor som Arkanoid II (`ARK2.COM` startar en resident startdel som i sin tur startar `REVOFDOH.DAT`). Tidigare gav 4Bh felkod 8 och spelet avslutades. På PC-värden når Arkanoid II nu EGA-titelbilden och spelet kör.
- **`.opt` mönstertyp `tick-wait-loop`:** BIOS-tickväntan (`mov ax,[0040:006C]` … `sub`, `cmp al`, `jb`) hoppar fram till nästa tick i emulerad tid. `docs/dos-ini/arkanoid/arkanoid.opt` gör att Arkanoid 1 kör ca 30 % färre instruktioner på PC-värden.
- **Exempelmappar** `docs/dos-ini/arkanoid` och `docs/dos-ini/arkanoid2` med `game.ini` (Arkanoid: E/M/K/Space, Arkanoid II: `args=EAM`, N/Y/Space). Ej verifierat på hårdvara.
- **dos_host:** nytt steg `type=<text>` och flaggan `--log3`.

## 0.32.51

- **Webbeditor:** när en pad finns visas fält för x, y, b, h (som Bilddefinition) för att justera den exakt.

## 0.32.50

- **Webbeditor för SCUMM-layout:** fliken Knappar stödjer nu pad= (rita, flytta, åndra storlek, på/av), godkånner SCUMM-knappsyntax utan varning och har knappen "Importera standardlayout" som fyller i spelets ursprungliga bild, knappar och pad utifrån engine=. Owner-verifierat på hårdvara: åndrad game.ini för Indiana Jones 3 (knappar och pad till vånster, bild till höger) fungerar. Webbeditorn ej testad i webblåsare utanför vårdtest.

## 0.32.49

- **Layout för SCUMM/AGI/SCI i `game.ini`:** spel med `type=scumm` kan nu styra bildyta och knappar med `aspect`, `margin`, `pad=` och `button=` (samma procentformat som DOS). Utan dessa nycklar ser spelet ut som förut. Ny knappsyntax för SCUMM: `@back @skip @pause @menu @lclick @rclick @type @draft+ @draft-`, `note:c`, tangentnamnen `up down left right stop bksp enter esc tab space` samt ett enskilt tecken. Dagens layout för alla 22 spel finns som mallar i `docs/scumm-ini/<spel>/game.ini`. Ej verifierat på härdvara.

## 0.32.48

- **Loggnivä sparas:** den generella loggnivän Fel/Varning (Info och Debug gäller bara tills nästa omstart, så att en loggöversvämning aldrig överlever en boot) och SD-loggningens på/av som ställs i webbens Diagnostik sparas nu över omstart (NVS `otrlog`). Ny standard: Varning och SD-loggning av (skånar SD-kortet). Slå på Info/SD i Diagnostik vid behov, t.ex. för felsökning. Debug-nivän häller dessutom SD-/SDIO-drivrutinerna (SD_HOST, eh_sdio, eh_rpc_ll, sdmmc_*) på Varning: deras loggar kom en burst per bussoverföring och, tillsammans med SD-loggskrivningen, drog ner enheten. Ej byggt/verifierat på härdvara.

## 0.32.47

- **Logg visar optimeringen:** loggens rubrik anger antal väntloopar och `optimize=`-fil, och varje rad har `skipped N kinstr/s` (instruktioner som hoppades över). `0` betyder att optimeringen inte slår in. Ej byggt/verifierat på hårdvara.

## 0.32.46

- **`.opt`-läsare:** DOS-spel läser nu `optimize=`-filen från spelmappen (mönstertyp `wait-flag-loop`).
  Första filen: `docs/opt/lemmings.opt` (samma optimering som `fix=idle`). Nyare `format` avvisas.
- **Musens känslighet per spel:** `sensitivity=25..400` (procent, standard 100) i `game.ini` och webbredigeraren.
- **Extern mus (BLE):** egen `extmouse=25..400` för Bluetooth-musens hastighet, skild från `sensitivity` (pekskärm).
- Tester: `tests/test_otr_opt.cpp`, utökat `test_game_ini`. Ej byggt/verifierat på hårdvara.

## 0.32.45

- DOS: ny fix `idle` (t.ex. `fix=ega64,idle`, även i spelwebben) för Lemmings och Oh No More Lemmings. Spelets väntloop (räknar ned tills timeravbrottet sätter en flagga) hoppas över i emulerad tid i stället för att köras instruktion för instruktion. På PC-värden körs ca 60 % färre instruktioner under spel, och CPU-tiden kan gå till spellogik och muspekare. Av som standard. Ej verifierat på hårdvara.

## 0.32.44

- DOS: ny nyckel `mips=off` döljer MIPS-räknaren i spelläget. Statusraden visas nu bara när det finns plats under spelbilden, så den täcker inte längre spelet. Ej verifierat på hårdvara.

## 0.32.43

- DOS: ny nyckel `log=off|basic|debug` i game.ini (standard `off`, även i webbredigeraren). `off` skriver inget till SD-kortet och hoppar över PC-sampling, värmekartor och dumpar. `basic` loggar fel/ej stödda funktioner och en MIPS-rad var 10:e sekund. `debug` är som tidigare (allt). Vid påslagen logg visar statusraden en påminnelse.
- DOS: opkodsprofileringen (`OTR_X86_PROFILE`) är avstängd som standard; den läste cykelräknaren två gånger per emulerad instruktion. Sätt `-DOTR_X86_PROFILE=1` för mätbyggen.
- Orsaken till låga MIPS i Oh No! More Lemmings (ca 1,3 MIPS i spelet, 4 MIPS krävs för full fart) är inte klarlagd; loggen visade mest REP-instruktioner och en väntloop. Ej verifierat på hårdvara.

## 0.32.42

- **Lemmings: panelens ikoner (trolig rotorsak).** INT 10h AH=00 med bit 7 satt
  (rensa inte skärmminnet) rensade ändå VRAM i EGA/VGA-planläge (mode 0Dh/10h/12h).
  Lemmings ritar panelens masterbild (VRAM F91F–FFFF) under "Please Wait" och
  byter sedan läge; masterbilden raderades och kopierades som nollor till panelen.
  Bit 7 respekteras nu även i planläge. Loggen visar rått AL vid lägesbyte.
- Diagnostik: skrivningar till master-området buffras (max 48 poster) och loggas
  i panel-dumpen i stället för en loggrad per skrivning; spelet går snabbare.
- Ägaren bekräftar på hårdvara (0.32.42): Lemmings visar nu panelens ikoner. `pointer=off` fungerar, och Oh No! More Lemmings fungerar med `fix=ega64` påslaget.
- Nytt: `tools/dos_host/` – värdkörare som kör emulatorn på PC med skriptad input och sparar skärmbilder (se README där).

## 0.32.41

- Diagnostik: 0.32.40 visade att Lemmings kopierar panelen (1760 byte) från VRAM-adress F91F till båda sidorna med spärrkopiering, men källan är tom hos oss. Loggen visar nu skrivningar till F91F–FFFF och hur mycket av källan som är icke-noll vid kopieringen. Inga funktionsändringar. Ej verifierat på hårdvara.

## 0.32.40

- Diagnostik: 0.32.39 visade att panelen är tom på båda sidorna. Loggen följer nu alla skrivningar, fyllningar och kopieringar till två fasta panelceller (`pw`/`watch`) för att se vad som raderar ikonerna. Inga funktionsändringar. Ej verifierat på hårdvara.

## 0.32.39

- Diagnostik: Lemmings växlar mellan två sidor (start 02C2 och 27E2, bekräftat i DOSBox-X, ingen delad skärm). Loggen visar nu panelraderna även för sidan som inte visas (`panel2`). Inga funktionsändringar. Ej verifierat på hårdvara.

## 0.32.38

- Diagnostik: start-adressloggen nollställs vid varje lägesbyte och loggar bara ändrade värden (0.32.37 fyllde loggen med sidväxlingen på titelbilden, 6D60/0000). Loggar även antal helvita bytes per 1 KB VRAM. Inga funktionsändringar. Ej verifierat på hårdvara.

## 0.32.37

- Diagnostik: loggar var de helvita räknarrutorna ligger i VRAM och de första 60 ändringarna av start-adressen (med anropsadress). 0.32.36-loggen visade ingen line compare-skrivning och att panelen inte finns på den visade adressen. Inga funktionsändringar. Ej verifierat på hårdvara.

## 0.32.36

- Diagnostik: loggar var i VRAM innehållet ligger (icke-nollbytes per 1 KB) och en bilddump från adress 0, samt alla CRTC-skrivningar (inte bara de tre första per register), för att avgöra om Lemmings panel är en delad skärm (line compare). Inga funktionsändringar. Ej verifierat på hårdvara.

## 0.32.35

- Diagnostik: loggar de första 150 skrivningarna till panelraderna (rad 160-199) i EGA-läge 0Dh med skrivläge, bitmask, set/reset och latchar, för att hitta varför Lemmings ikonfigurer saknas. Inga funktionsändringar. Ej verifierat på hårdvara.

## 0.32.34

- Diagnostik: panelraderna i perf-loggen läses nu med spelets verkliga radbredd och delad skärm, och DAC-skrivningar loggas per lägesbyte (upp till 400). Inga funktionsändringar. Ej verifierat på hårdvara.

## 0.32.33

- Diagnostik: perf-loggen innehåller nu EGA-palettens register med RGB samt färgindex för några rader vid nedre panelen (Lemmings färdighetsikoner saknar fortfarande symboler). Inga funktionsändringar. Ej verifierat på hårdvara.

## 0.32.32

- DOS/EGA: palettregister 0x18-0x37 (6-bit EGA-värden, t.ex. Lemmings 0x20/0x21/0x31) pekade på svarta DAC-poster, så Lemmings färdighetsikoner blev svarta. De fylls nu med EGA-färger vid lägesbyte. Ej verifierat på hårdvara.

## 0.32.31

- DOS: INT 25h/26h (absolut diskläsning/-skrivning) returnerar fel och lämnar flaggorna på stacken som riktiga DOS. Tidigare returnerade de via IRET-stubben så stacken kom ur balans; Lemmings 2 anropar INT 25h direkt efter laddningen och hamnade sedan i nollor (svart skärm). Ej verifierat på hårdvara.

## 0.32.30

- DOS: EGA-läge 10h (640x350, 16 färger) stöds; Lemmings titelbild/meny använder det.
- DOS: text från DOS/BIOS (INT 21h, INT 10h 09/0E) ritas nu även i grafikläge 0Dh/10h/12h (t.ex. "PC Lemmings Loading").
- game.ini `pointer=off` döljer vår egen pekare för spel som ritar egen (webbeditorn: fältet Pekare).
- Ej verifierat på hårdvara. Färgavvikelser i Lemmings är inte undersökta.

## 0.32.29

- DOS: INT 21h AH=1B/1C (allokeringsinfo för aktuell enhet) implementerad;
  Lemmings anropade den och fick ogiltiga register.
- DOS: de senaste 16 INT 21h-anropen (anropare, AX–DX, DS) loggas vid
  CPU-fel och vid odefinierat INT 00, för att hitta vad som föregick ett
  krasch-hopp till adress 0.
- Ej verifierat på hårdvara; Lemmings-kraschen är inte bekräftat löst.

## 0.32.28

- game.ini: ny nyckel `args=` ger startfilen kommandoradsparametrar (DOS-kommandosvans i PSP), t.ex. `execute=VGALEMMI.EXE` + `args=/e` för Lemmings EGA. Webbeditorn har fältet Parametrar. `.bat`-filer stöds fortfarande inte (ingen kommandotolk, ingen INT 21h/4Bh). Ej verifierat på hårdvara.

## 0.32.27

- Webbeditorn, joystick: avstängda diagonalfält tonas ner tydligt, och Typ-listan får samma höjd som positionsfälten. Ej verifierat på hårdvara.

## 0.32.26

- Webbeditorn, joystick: rad med Typ (digital; analog är avstängd tills den stöds) och Position x/y/b/h i procent. Diagonalfälten släcks när Diagonaler är av. Dödzonen visar standardvärdet 25 som vanlig text (det var en grå platshållare som såg ogiltig ut); 25 skrivs inte till ini-filen. Ej verifierat på hårdvara.

## 0.32.25

- Webbeditorn: joystickrutnätet fick riktig 3×3-layout (CSS saknades, så det blev en lång kolumn) med pilar ↖ ↑ ↗ / ← ø → / ↙ ↓ ↘ som etiketter. Ej verifierat på hårdvara.

## 0.32.24

- Joystick: ny nyckel `joy.center` – en tangent (eller >-makro) som gäller när fingret ligger kvar i dödzonen, t.ex. Defenders `|` (stoppa lodrätt). Utan rad händer inget i mitten (som förut). Webbeditorn har ett halvgrafiskt 3×3-rutnät (upp, diagonaler, vänster/höger och mitten) med en tangentruta per riktning, dödzon och diagonaler. Analog joystick (spelport 201h) ingår inte och väntar. Ej verifierat på hårdvara.
- Dokumentation: planer för Waveshare 7" P4 (EK79007, 1024×600, GT911) och BLE-handkontroll (8BitDo Pro 3) i `docs/MULTI_BOARD_TODO.md`.

## 0.32.23

- Omslagseditorn: nytt läge Placera – bilden behåller sin form och kan dras fritt i rutan (eller läggas Vänster/Mitten/Höger med knappar), t.ex. en smal 25×64-bild. Zoom kan nu även gå under 100 %. Endast webbsidan. Ej verifierat på hårdvara.

## 0.32.22

- Webbeditorn (Spel → Omslag): miniatyrer för `cover.png` och `cover2.png`…`cover6.png`, klicka för att välja plats; animeringsförhandsvisning; importera, klistra in (Ctrl+V) eller släpp en bild, med läge Beskär/Anpassa/Sträck, zoom, flytta beskärning, storlek 32/48/64 och förhandsvisning i verklig storlek; spara på vald plats eller ta bort den. Ändringen finns bara i webbsidan. Ej verifierat på hårdvara.

## 0.32.21

- Omslag: orsaken till att inga bilder syntes var att ikonrutans bredd lästes innan LVGL hade lagt ut kortet (bredd 0), så laddningen avbröts tyst. Layouten körs nu först. Ej verifierat på hårdvara.
- Skärmdump: 0.32.20 försökte ta bilden med `lv_snapshot` (1,5 MB), men LVGL:s minnespool är 256 KB, så det misslyckades (bara mappen skapades). Bilden läses nu direkt ur panelens framebuffer och sparas som 480×800 BMP i panelens egen orientering. Ej verifierat på hårdvara.

## 0.32.20

- Skärmdump: dubbelklicka på BOOT-knappen (GPIO35) så sparas aktuell skärm som `/sdcard/screenshots/shot_NNNN.bmp` (24-bitars BMP, skärmen blinkar till vid sparning). Gäller i menyer och i spelläge. Kräver SD-kort. Ej verifierat på hårdvara.
- Omslag loggar nu `cover <fil>: N frame(s)` när en bild används, så loggen visar om firmware hittar och läser den. Ej verifierat på hårdvara.

## 0.32.19

- Omslag är ikoner: webbeditorn skalar `cover.png` till högst 64×64, och firmware accepterar högst 128×128 och 64 KB (större bilder avvisas med logg). Ej verifierat på hårdvara.

## 0.32.18

- Omslag: gränserna höjda till 512×512 och 256 KB (större bilder skalas ned), och en omslagsfil som finns men inte kan användas loggas nu med orsak (`cover <fil>: <orsak>`). Ej verifierat på hårdvara.

## 0.32.17

- Spelmenyn: ett gruppkort animerar `cover.png` från varje medlem (upp till 6, 500 ms per bild). Medlemskorten visar sina egna omslag. Ej verifierat på hårdvara.

## 0.32.16

- Knappar och joystick: tangentfältet godtar nu ett enda tecken, t.ex. `<`, `>`, `!`, `,` (tidigare gav de ogiltig tangent, så knappen skapades inte). Skiftade tecken håller skift + tangenten. Ej verifierat på hårdvara.

## 0.32.15

- Spelmenyn visar omslag: `cover.png` i spel- och kategorimappen visas i kortets ikonruta (skalas ned, högst 256×256 och 64 KB). Extra bilder `cover2.png`…`cover6.png` växlas var 500 ms som en liten animation. Saknad/ogiltig fil ger den vanliga symbolen. Ej verifierat på hårdvara.
- Webbeditorn: grafisk joystick i knappfliken (knappen "Joystick på/av"; dra och ändra storlek som en knapp, sparas som `joystick=`-raden). `joy.*`-rader bevaras.

## 0.32.14

- DOS: `clock=` accepterar nu 0,1–8,0 MIPS (tidigare 0,5), eftersom Defender är för snabbt även vid 0,5. Defenders A/Z/mellanslag bekräftat fungerande på enheten i 0.32.13. Ej verifierat på hårdvara för de lägre hastigheterna.

## 0.32.13

- DOS: Defenders tangenter: loggen från 0.32.12 visade `irq1=1/1 in60=0`, dvs en levererad IRQ1 som aldrig lästes, varefter kön låste sig. Nu levereras IRQ1 på nytt om scancoden inte lästs inom 6000 instruktioner. Ej verifierat på hårdvara.

## 0.32.12

- DOS: diagnostik för Defender-tangenterna: tillståndsraden visar `irq1=<väckta>/<levererade> in60=<läsningar av port 60h>`. Ingen beteendeändring. Ej verifierat på hårdvara.

## 0.32.11

- DOS: IRQ1 efterliknar PIC:ens blockering: nästa köade tangent levereras först när spelets tangentbordshanterare skickat EOI (OUT 20h) eller efter 4000 instruktioner. Defenders INT 9-hanterare är inte återinträdesskyddad; tidigare avbröts den mitt i av nästa tangent (orsak ej bekräftad). Ej verifierat på hårdvara.

## 0.32.10

- DOS: BIOS-INT 9 läser nu tangentkoden från port 60h om spelet själv inte gjorde det. Spel som hakar INT 9 och kedjar till BIOS (Defender: tangenterna reagerade inte efter start) lät kön stanna. Diagnostiken visade kbdPend=1, kbdQ=32. Ej verifierat på hårdvara.

## 0.32.9

- DOS diagnostik (Defender reagerar inte på tangenter i spelet): state-raden i perf-loggen visar nu tangentkö (kbdPend/kbdQ) och CS:IP, och första ohanterade INT loggar anroparens adress och bytes. Ingen funktionsändring.

## 0.32.8

- DOS: INT 10h AH=09/0A/0E skriver tecken även i CGA-grafiklägena 4/5/6 (8x8-cell, 8x16-fonten med varannan rad) och AH=02 flyttar markören där. Pac-Mans startmeny visade ingen vanlig text. Ej verifierat på hårdvara.

## 0.32.7

- DOS: INT 10h AH=0C/0D (skriv/läs pixel) i CGA-lägena 4/5/6. Pac-Man och Defender anropade dem utan svar, vilket kan förklara saknade banlinjer och färger. `cgaports` hjälpte inte (loggarna visar inga 3D8/3D9-skrivningar). Ej verifierat på hårdvara.

## 0.32.6

- DOS: ny fix `fix=cgaports` i `game.ini`: CGA-portarna 3D8/3D9 styr palett och bakgrund (som riktigt CGA). Defender och Pac-Man (CGA-läge 4) väljer troligen palett via port 3D9, som annars ignoreras; ger svarta/fel färger. Ej verifierat på hårdvara.

## 0.32.5

- Webbsidan för spelhantering: kategorierna i trädet kan fällas ihop/ut med en pil (ihopfällda som start; grupper (`group=`) fälls ut/ihop på samma sätt; valt spel öppnar sin kategori/grupp (fix: ogrupperade spel och andra grupper försvann när en grupp fälldes ut)). Ej verifierat på hårdvara.
- Fix: spellistan kraschade (stack protection fault i lvgl-tasken) när en kategori innehöll flera spel; `Game` (~4 KB) låg på stacken vid inläsning och sortering och ligger nu på heapen.

## 0.32.4

- SCUMM-spel kan beskrivas helt i `game.ini` (`gameid`, `version`, `pattern`, `index`, `features`, `platform`, `music`, `files`, `variant`) utan ny firmware; gäller SCUMM v3-v6 (inte AGI/SCI). Ej verifierat på hårdvara.
- Game library: games can be grouped. group=<name> (and groupdescription=<text> in one of the group's games) in game.ini makes the games of a category with the same group appear as one row that expands and collapses in place, e.g. `group=Keen` for Keen 1-6 and Dreams. A group of one game is shown as a normal game. Fields added to the web editor. Not yet verified on hardware; built by CI only.

## 0.32.3

- Indiana Jones 3 and 4 move to the game library. A game folder with `type=scumm` and `engine=<game>` (`indy3`, `indy4`; the table in `UiLoom::showLibrary` also accepts `loom`, `tentacle`, `monkey`, `monkey2`, `zak`, `sq1`-`sq5`, `sq1vga`, `pq1`-`pq3`, `lb1`, `lb2`, `drbrain`, `mh1`, `mh2`, `goldrush`) starts the SCUMM/AGI/SCI front end with data and saves (`<folder>/saves`) in that folder instead of `/sdcard/otr/<game>`. The Indy cards are removed from the fixed Adventure menu, so move `/otr/indy3` and `/otr/indy4` to e.g. `/games/aventyr/indy3/` and add a `game.ini` (see `docs/GAME_LIBRARY.md`). Saves in the old folder must be moved along with it. Not yet verified on hardware; built by CI only.
## 0.32.2

- Chip's Challenge flyttat till spelbiblioteket: `/games/<kategori>/chips/game.ini` med `type=chips`; nivåseten och `tiles/` ligger i den mappen. Posten i Äventyr-menyn och `/otr/games/chips/` används inte längre (flytta mappen).
- `fix=ega64,nopageselect` i `game.ini` (DOS): valbara kompatibilitetsfixar. `ega64` fyller hela EGA-paletten (64 färger) för spel där färger saknas/är svarta (Keen 4-grafikfel); ej provat på enhet.
- Joystick för DOS-spel: `joystick=x|y|b|h` i `game.ini` ger en rund touchstyrspak (flerfingerstöd) vars riktningar håller sina tangenter (`joy.up=w`, `joy.upright=>[up]{&}[right]`, `joy.deadzone`, `joy.diag`); standard är piltangenter. Webbeditorn bevarar raderna men har ännu ingen grafisk joystick. Endast värdtestat (parser), ej provat på enhet.

## 0.32.1

- Commander Keen 1-3 moved to the game library: `/games/<category>/keenN/game.ini` with `type=keen` and `version=1..3`. The Keen entries in the Adventure list and the old `/otr/keen1..3` folders are gone; move the folders. Owner-confirmed on hardware: Keen 1-3 start from the library and the cheats work (the older `a+b+c` macros still work).

## 0.31.15

- Fix: starting a library game crashed (stack protection fault) in 0.31.14. The longer button key field made GameIni::Layout about 1.2 KB larger and GameLibrary::run held two copies on the boot stack; they now live on the heap, and the key-spec check no longer uses a stack buffer. Owner-reported on hardware: Jill starts again and the `>x{*3}` macro works.

## 0.31.14

- Games: new key sequence macros for touch buttons in `game.ini`. A `keys` field starting with `>` is a sequence: plain characters, `[name]` for control keys, `{d100}` extra delay, `{&}` simultaneous keys, `{+}` hold until the end, `{*3}` repeat, `{g50}`/`{h50}` pause after release/press, `\[` `\{` `\\` escapes (at most 64 key events). Every key gets its own press and release, so games that need separate presses (Jill's `X` three times: `>x{*3}`) work, unlike the old `x+x+x`. `a+b+c` is unchanged. The web editor validates the syntax. Automated host tests only; not yet verified on hardware.

## 0.31.13

- Web: the **Spel** link was missing in 0.31.12 because the menu is built by device-name.js, which overrides the links in the HTML; it is now in that list (between Diagnostik and Filer). Owner-reported: the touch buttons in Jill work as of 0.31.12.

## 0.31.12

- DOS: touch buttons (hold and tap) now send the key's ASCII code as well as its scancode (letters, digits, Enter, Esc, Space, Tab, Backspace). Games that read the BIOS keyboard (INT 16h), such as Jill's configuration menu, ignored letter buttons before; a BLE keyboard worked because it already sent ASCII. Not yet verified on hardware.
- Web: the **Spel** menu link now sits between Diagnostik and Filer on all pages.

## 0.31.11

- Web Spelhanterare: **Startfil** väljs i en lista över körbara filer i spelmappen. **Bilddefinition** (Bildförhållande, x, y, b, h) flyttad till Knappar-fliken under ytan; bildförhållande tas som 4:3/16:9 eller upplösning (640x480, 320x200), x/y/b/h i procent som knapparna. **Mallar:** inbyggda platformer/mouse (nu med fuskknapparna) och egna *.ini i /games/.template/ (spara som mall, använd mall, välj mall för nytt spel). Tomma bildfält visar firmwarens förinställning. Endast logiktestat (	ests/test_games_web.js), inte provat i webbläsare eller på enheten. Ingen firmware-logik ändrad.

## 0.31.10

- Web: new **Spelhanterare** page (/games) for editing category.ini, game.ini and .opt under /games on the SD card.
  Form with help texts, a visual touch-button editor (drag/resize on an 800x480 surface with the game picture computed
  from spect and margin, key picker, colours, grid snap, platformer template), .opt pattern editor, cover upload
  (cover.png, scaled to at most 160x160 in the browser), raw text view. Unknown ini lines and comments are preserved.
  Host-tested (logic only); not yet verified on the device.
- Crystal Caves 1-3 confirmed working on hardware (0.31.8+); Jill CGA palette matches DOSBox (0.31.9).

## 0.31.9

- DOS emulator: CGA ports 3D8/3D9 are ignored (as on VGA and in DOSBox); only INT 10h AH=0B changes the CGA palette. Jill writes 3D9 directly
  after setting the background; DOSBox shows palette 1 there, we showed palette 0. Host-tested; not yet verified on hardware.

## 0.31.8

- DOS emulator: the default INT 08h timer handler now chains to INT 1Ch like the real BIOS. Crystal Caves hooks only INT 1Ch for its
  frame timer and stalled after Game Start because that tick never arrived. Host-tested; not yet verified on hardware.

## 0.31.7

- Diagnostics: CGA colour-register writes (ports 3D8/3D9, INT 10h AH=0B) are logged to find why Jill's CGA colours look wrong.

## 0.31.6

- Diagnostics: the perf log gets a `state:` line (timer/keyboard vectors, PIT divisor, IF, pending IRQs, a game variable) to find why
  Crystal Caves 1 stalls after Game Start (its main loop waits for a tick counter that never advances).

## 0.31.5

- DOS emulator: Mode X (mode 13h with chain-4 switched off via sequencer register 04h; 256 colours in four planes,
  panning, split screen, 320x240-style timing) and CGA modes 04h/05h/06h (interlaced B8000, palettes, port 3D9 and
  INT 10h AH=0B) are rendered. Intended for Jill of the Jungle's VGA and CGA choices.
- Verified by host tests only; not yet tested on hardware.

## 0.31.4

- DOS text modes: the 16-colour text palette is now initialised at start. It was
  only set by a video mode call, so games that never issue one (Jill of the
  Jungle's startup menu) rendered an all-black screen in 0.31.1-0.31.3. Host
  test passes; not hardware-verified.

## 0.31.3

- DOS text modes: INT 10h AH=11 AL=00/10 loads a user font (renderText uses it).
  Jill of the Jungle's startup menu draws its logo with custom glyphs in codes
  1-31 (found with the 0.31.2 diagnostics: text in B8000, nothing in A0000).
  Host test passes; not hardware-verified.

## 0.31.2

- Diagnostic build: the DOS perf log records where a game puts its text
  (B8000/B0000/A0000 occupancy and the first text row) for the first text
  publishes. Used to find why Jill of the Jungle's startup menu stays black
  in 0.31.1 (Captain Comic's text screen works). No behavior change.

## 0.31.1

- Larger change: the new game library structure (`/sdcard/games/<category>/<game>/`, `category.ini`, `game.ini`, data-driven screen area and touch buttons; see 0.30.138 and `docs/GAME_LIBRARY.md`) is delivered in this version.
- DOS emulator: text modes 00-03 and 07 (80x25 and 40x25, 8x16 CP437 font, 16 colours) are drawn, including INT 10h cursor/scroll/write functions, INT 10h AH=11 AL=30 and DOS console output. Jill of the Jungle's start menu and Captain Comic's text screen were black before. Not verified on hardware yet. CGA, EGA 0Eh/10h and Mode X are still not supported (Jill in VGA shows eight miniatures); see `docs/DOS_EMULATOR.md`.

## 0.30.138

- Game library: games are read from `/sdcard/games/<category>/<game>/` (`category.ini`, `game.ini`, see `docs/GAME_LIBRARY.md`) and shown as category cards in the main menu with a game list per category. `type=dos` games start in the emulator with `clock=` (`.` or `,` decimals). Tim and Cosmo 1-3 are no longer in the fixed Adventure list: move them to e.g. `games/oldies/<game>/` (a folder with a single `.exe` works without `game.ini`, with default clock and mouse controls).
- Screen area and touch buttons are data-driven from `game.ini` (`controls`, `layout`, `aspect`, `margin`, `button`); the defaults reproduce the previous Tim and Cosmo layouts.
- `optimize=` (`.opt` JSON) is parsed but not used yet; covers are not shown yet. Not yet verified on hardware.
- Host test `tests/test_game_ini.cpp`.

## 0.30.137

- Cosmo 2 and 3: the frame-limiter spin skip from 0.30.136 now also recognises their counter addresses (the 0.30.136 logs show 54-81 % of samples in the same `cmp word [X],0Dh` / `jb` loop with 0 skips) and the `mov ax,[X] / cmp ax,[bp+6] / jb` delay loop used by Cosmo 3. The pattern is matched by bytes with the address read from the instruction. Not yet verified on hardware; the perf log's `idle skip` count shows whether it fires.

## 0.30.136

- Cosmo: the frame limiter (`cmp word [A44E],0Dh` / `jb` spin that waits for 13 timer ticks, 48-66 % of the time in the CC1 logs) is no longer executed instruction by instruction. When the interpreter stands in that loop with nothing pending, emulated time jumps to the next timer tick, so the host time goes to the game instead and the clock stays tied to real time. The perf log's `prof ops` line reports `idle skip N times, M instr`. Not yet verified on hardware; expect higher MIPS-independent game speed in CC1 and the `ips` setting to matter less.

## 0.30.135

- Tim/Cosmo: a change of the display start address (page flip, scrolling) no longer forces a full planar redraw. The 0.30.134 logs show start-address changes of about 5-7 per second in both Tim and CC1 and almost no palette, pan or mode changes. The frame is now compared group by group against the buffer's previous content and only changed groups are rewritten; palette, pan, line compare, height, mode and offset changes still force a full redraw.
- Not yet verified on hardware; expect fewer `full` frames and a lower `publish` ms/s in the perf log.

## 0.30.134

- Tim/Cosmo perf log: a `key changes` line after each second that had full planar redraws, counting how many publishes differed from the previous one in start address, line compare, height, mode, pan, CRTC offset and palette. Measurement only; rendering is unchanged. The planar redraw key is now built from these fields.
- Not yet verified on hardware.

## 0.30.133

- Tim/Cosmo: the emulated-clock override is now a file name instead of a file content: an empty `<value>.ips` in the game folder (e.g. `2700000.ips`, 500000-8000000) is used, and renaming the file changes the value. `ips.txt` from 0.30.132 is no longer read. Without an `.ips` file the clock stays at 4 000 000.
- 0.30.132 hardware logs (owner-reported): CC1 at 4 000 000 and 2 700 000 and Tim at 4 000 000 and 1 500 000 all ran; the perf logs show similar MIPS and published frame counts, and the effect on game speed and audio is not measurable from the logs.
- Not yet verified on hardware.

## 0.30.132

- Tim/Cosmo: optional `ips.txt` in the game folder (one number, 500000-8000000) replaces the emulated clock of 4 000 000 instructions/s. Game timers follow `instrCount / ips`, so a device that sustains fewer MIPS runs the game clock below real time; a lower value is an experiment to run closer to real time. The value is the first line of the perf log. Without the file nothing changes. Effect on audio timing is not yet checked.
- Build flag `OTR_X86_PROFILE` (default 1); `-DOTR_X86_PROFILE=0` removes the per-opcode cycle profiling from `fastRun` for release-speed measurements. Default builds are unchanged.
- Tim 0.30.131 hardware log (owner-reported): the unpacker hook fires (about 47 000 hits per 15 s, about 26 cycles/instruction) and gameplay median is 1.6 MIPS against 1.3; frames per second are unchanged at about 14.
- Not yet verified on hardware.

## 0.30.131

- Tim: fix the unpacker hook from 0.30.129, which never ran because Tim keeps the EGA planar mode on and the hook was disabled then. The hook now also runs in planar mode (all memory accesses still go through the VGA bus in instruction order). The 0.30.129 log confirmed it: the loop block stayed at 21-33 % of samples and ~250 cycles per instruction.
- The host differential test now covers planar mode and VGA-segment source/destination.
- The \prof ops\ log line reports how often the hook ran, how many instructions it replaced and its cycle cost. Not yet verified on hardware.

## 0.30.130 (not built)

- Diagnostics only; merged into 0.30.131.

## 0.30.129

- Tim: the hottest loop (4-bit to 8-bit sprite unpacker, 29-35 % of samples in earlier profiles) runs as native code. It is recognised by its machine-code bytes at the current CS:IP, bails out to the normal interpreter when VGA planar memory is active, and touches memory in the same order as the instructions (aliasing with its own stack locals is preserved).
- Host differential test (	ests/test_x86_fast.cpp) compares the hook with the plain interpreter on 3000 random cases. Not yet verified on hardware; compare MIPS and frames/s with 0.30.128.

## 0.30.128

- Tim: the MPU-401/General MIDI experiment (0.30.126/127) is removed again: through the SoundFont synth it cost about 10 % of a core in the mixer and about 1 frame/s, with no gain in the game (Tim's General Midi driver stayed silent). Tim stays on AdLib/Sound Blaster. The perf log's `prof ops` line now reports the mixer's OPL and PCM cost per block so those paths can be optimised. Not yet verified on hardware.

## 0.30.127

- Tim MIDI diagnostics: the first 48 MIDI messages are written to the perf log, and messages sent before the SoundFont has finished loading are now queued instead of dropped (they carry program changes). Not yet verified on hardware.

## 0.30.126

- The Incredible Machine: MPU-401 (General MIDI) is emulated in UART mode on ports 330/331. The program's reset/UART probe is acknowledged and MIDI bytes (running status, SysEx skipped) go to the SoundFont synth through a queue drained by the mixer task. The synth is loaded whole when Tim starts from the first SoundFont in `/sdcard/otr/sf2` (`default.sf2` or the Adventure font setting first), with at most 32 voices and reverb/chorus off. Without a SoundFont the MPU-401 answers but is silent. Choose *General Midi* in Tim's sound setup. The perf log's `prof ops` line shows MIDI messages, synth cycles per mixer block and peak voices, so the load can be compared with AdLib/Sound Blaster. Cosmo does not load the synth. Not yet verified on hardware.

## 0.30.125

- Diagnostic: the interpreter measures cycles per opcode byte; the log (and perf log) gets a `prof op` line every 15 s with the 14 most expensive opcodes as `opcode:share%/average cycles` (a segment prefix such as 26 includes the instruction after it). Measurement adds a little overhead, so absolute MIPS is slightly lower than 0.30.124. Not yet verified on hardware.

## 0.30.124

- Diagnostic: the `prof ops` line (also in the perf log) now shows CPU cycles spent in port IN/OUT per 15 s. Tim's `0x43000` blit loop does `out dx,al` per pixel row; the OUT path is already a direct switch, so this measures whether port I/O is worth a faster path before changing it. No behaviour change. Not yet verified on hardware.

## 0.30.123

- Tim/Cosmo CPU core: INC/DEC and carry-conditional jumps read the pending carry flag directly instead of computing all lazy flags (the hot decompression loop in Tim uses `inc [bp-n]` in every iteration). Same behaviour, covered by `tests/test_x86_fast.cpp`. Expected: a few percent more MIPS; compare with 0.30.122 (Tim 1.4 MIPS median). Not yet verified on hardware.

## 0.30.122

- The internal-RAM hot window for VGA planes from 0.30.121 is removed again: the window served only 14-37 % of Tim's VGA accesses (64-73 % in Cosmo) and gave no measurable MIPS or render-time gain.
- Diagnostic: the program-counter profile (`prof pc`, `prof blk`) and the raw bytes of every new hot 128-byte code block (up to 12 blocks) are now also written to the per-run perf log, to find which game loops cost the most. Not yet verified on hardware.

## 0.30.120

- The `heat vga` line from 0.30.119 is now also written to the per-run perf log (it only went to the serial console before). Not yet verified on hardware.

## 0.30.119

- Tim/Cosmo diagnostic: the log now has a `heat vga` line every ~15 s with the VGA read/write counts and the hottest 4 KB blocks of planar memory (share of all accesses, plus the share covered by the 12 hottest blocks = 48 KB). Used to size an internal-RAM hot window; no behaviour change. Not yet verified on hardware.

## 0.30.118

- Tim and Cosmo: more frames per second. The emulator may spend up to ~1/3 of its time publishing frames (was ~1/5) and the minimum frame gap is 50 ms (was 100 ms). Expect roughly 1.5x the frames/s at somewhat lower emulated MIPS. Compare frames/s and MIPS in the perf log against 0.30.117. Not yet verified on hardware.

## 0.30.117

- renderPlanar (EGA/VGA 16-colour, Tim mode 12h): one 32-bit load per 8-pixel group instead of four byte loads from PSRAM, compared against the snapshot before any pixel work. Output is identical (host test). Tim spends ~170 ms/s in renderPlanar at 0.30.116, so compare the perf-log render time. Not yet verified on hardware.

## 0.30.116

- Publish buffer swap again (no copy of changed rows), now correct: each buffer also processes the dirty chunks the other buffer already consumed (Dos::dirtyRead/dirtyMerge), which 0.30.114 missed. Host test checks that alternating buffers equal a full redraw. If glitches return, 0.30.115 is the copy-based fallback. Not yet verified on hardware.

## 0.30.115

- Reverts the 0.30.114 buffer swap: renderPlanar clears its dirty-chunk map after each render, so the second buffer missed changes and showed stale rows (glitches and short jumps back in Tim and Cosmo). Publishing copies the changed rows again, as in 0.30.113. Not yet verified on hardware.

## 0.30.114

- Tim and Cosmo: the emulator publishes by swapping its render and published buffers instead of copying the changed rows (the copy was ~8.7 s of ~21 s publish time in a 109 s Tim run). Each buffer keeps its own plane snapshot, so incremental redraw stays correct. Not yet verified on hardware.

## 0.30.113

- Perf log: the publish time is split into renderPlanar, copy to the UI frame, dirty rows and full redraws per second, to find what limits Tim (12h, ~12 frames/s, ~17 ms per frame). No behaviour change. Not yet verified on hardware.

## 0.30.112

- Tim and Cosmo: every run writes its own performance log to /sdcard/otr/perf/<game>_<firmware>_<date-time>.log (one flat folder, so downloads are self-describing) (download it from the web file manager): header with version and start time, one line per second (MIPS, publish ms/s, planar writes/reads, idle), the emulator log lines and the PPA blit time, and a summary footer with the median/p90 MIPS. Not yet verified on hardware.

## 0.30.111

- Tim and Cosmo: the picture is no longer scaled pixel by pixel on the CPU. The UI converts the palette frame to native-size RGB565 and the PPA scales it (steps of 1/16) and rotates it straight into the panel framebuffer; the pointer is painted into the native frame. The picture is slightly smaller than before (for example 680 instead of 685 px wide) because the scale is quantised. If the PPA refuses a scaled blit the old software path takes over (log line scaled PPA blit failed). The log shows `ppa blit N us avg` every 100 frames. Not yet verified on hardware.

## 0.30.110

- Tim: the tiny386 core bench is removed (about 25 KB internal RAM back). On the same device it was not faster than our interpreter: single pass NOP 23 / MOV AX,imm 28 / MOV AX,[BX] 91 / MOV [BX],AX 88 cycles per instruction against our 23 / 31 / 65 / 71; with FAST_PD pre-decoding and repeated loops 46 / 61 / 114 / 113. Our own CPU core stays.

## 0.30.109

- Tim: the tiny386 core bench is built with FAST_PD (pre-decoded blocks, 2 MB PSRAM arena) and also reports a repeated-loop run, to see whether pre-decoding beats our interpreter in loops. Diagnostic; remove if it does not.
- Tim/Cosmo: every key event reaching the emulated keyboard is logged (scancode, down/up, shift state, queue depth) so held-key combinations from a BT keyboard can be checked in the serial log; the input queue holds 64 events (was 32).

## 0.30.108

- Tim/Cosmo: the BIOS shift state (0040:0017 and INT 16h AH=02/12) now follows the Shift/Ctrl/Alt scancodes. It was always 0, so a game that tests the shift flag for the capital G (God mode, F10+Shift+G) never saw Shift held, whether from the touch button or a BT keyboard. Not hardware-verified.

## 0.30.107

- Tim/Cosmo: keyboard events that arrive before the game's INT 9 handler has run are queued and delivered one scancode per IRQ1/port 60h read. Previously only the latest survived, so a jump press pressed together with left/right was lost. Not hardware-verified.

## 0.30.106

- Cosmo: INT 10h AH=05 page select is honoured again, so Cosmo and the hints are always visible. It was disabled in 0.30.103 while the lag was unexplained; the lag turned out to be the emulation task starving lvgl (fixed in 0.30.105). Not hardware-verified.

## 0.30.105

- Tim/Cosmo: the emulation task runs at priority 1 instead of 3. Since 0.30.96 it shares core 1 with the lvgl task (priority 2) and, being CPU bound, starved it, so the picture lagged far behind the game (emulation speed itself was unchanged at ~3.5 MIPS). Not hardware-verified.

## 0.30.104

- Diagnostic build: the start-up CPU bench now also runs tiny386's x86 core (`components/tiny386_bench`, vendored from hchunhui/tiny386, BSD-3-Clause, fast path without pre-decoding) on the same instruction mixes as our interpreter and logs `bench tiny386 ...: N cyc/instr`. Compare with the `bench` lines above them. The core's static TLB costs roughly 25 KB of internal RAM; the bench is to be removed once the comparison is done. Not hardware-verified.

## 0.30.103

- DOS/Cosmo: INT 10h AH=05 page select is ignored again (flag `Dos::honorPageSelect`, default off), as before 0.30.97. Cosmo is then sometimes invisible for a moment and hints are not always shown, but the visible frames no longer lag; the owner found 0.30.97+ unplayable. The proper fix is a later task.

## 0.30.102

- DOS: VGA planes are stored interleaved (one 32-bit word per address), so latch loads, latch copies and the renderer touch one cache line instead of four 64 KB-apart ones. Behaviour is unchanged; host tests cover it. Not hardware-verified.

## 0.30.101

- Reverts the 256 KB L2 cache experiment from 0.30.100: in game mode only ~125 KB of internal RAM is free, so 128 KB more cache does not fit. The default 128 KB L2 cache stays.

## 0.30.99

- Tim/Cosmo: forward `REP MOVSB` between VRAM ranges in latch-copy mode and `REP STOSB` in plain write mode now run as per-plane `memmove`/`memset` instead of one bus call per byte. Other VGA states keep the byte path. Host-tested only; speed gain not hardware-verified.

## 0.30.98

- Tim/Cosmo: a page flip (INT 10h AH=05 / CRTC start) is published after at least 30 ms instead of 50 ms, and the publish sampling offset is skipped on flips, so more of the flips reach the display. Cosmo's own frame rate is CPU bound (about 3.3 MIPS measured); not hardware-verified.

## 0.30.97

- Cosmo's Cosmic Adventure: INT 10h AH=05 (select active display page) is now implemented for EGA modes 0Dh/0Eh/10h by setting the CRTC start address (page x 2000h/4000h/8000h bytes). Cosmo draws each frame on the hidden page and flips with this call; it was ignored before, so the emulator always showed page 0. This is the likely cause of the invisible Cosmo and the missing hints seen since the first Cosmo build. The CC1 log shows AL=0/1 alternating with no CRTC start writes. Not yet verified on hardware.

## 0.30.96

- The DOS emulation task (Tim, Cosmo) moved from core 0 to core 1. With sound on (0.30.91+) Tim cost 173-220 cycles/instruction (was ~130 in 0.30.92 without sound) because the audio mixer (priority 6, OPL synth and PCM) runs on core 0 and preempts the emulator and its cache. Expected effect, not measured: back to about 130 cycles/instruction with sound. Not yet verified on hardware.

## 0.30.95

- Frees 16 KB of internal RAM: the Sound Blaster PCM ring (16 KB, added in 0.30.91) moved from a static array in internal RAM to PSRAM. This explains the drop in total internal RAM from 404 859 to 388 459 B between 0.30.90 and 0.30.91. Not yet verified on hardware.

## 0.30.94

- OTA restart is quieter: before the restart the emulators (Tim/Keen/Sky) and audio are stopped, Wi-Fi is stopped and the device waits 1.5 s so DMA/SD traffic ends. Applies to both the web upload and the on-device update. Background: after an OTA restart the owner saw an early-boot Store access fault (in xTaskCreatePinnedToCore, before app_main) twice in a row; the rollback then restored the old version. The root cause is not confirmed; the quiesce is a mitigation, not verified on hardware.

## 0.30.93

- DOS engine speed: the fast CPU path now handles `imul` with immediate (69/6B), `enter` level 0/1 (C8) and indirect far `call`/`jmp` (FF /3, /5), which were the top bail-outs in the Cosmo and Tim profiles. The planar renderer tracks which 64-byte VRAM chunks were written and only rescans those, cutting the cost of each published frame (Tim spent ~25 ms per frame). Checked by the host tests and the fast-vs-step differential test; speed gains not yet measured on hardware.

## 0.30.92

- Tim/Cosmo: a retrace poll (port 3DA) or CRTC start flip now counts as a frame boundary for publishing, so games that redraw continuously (the Cosmo hint box) are no longer sampled mid-redraw only by the 250 ms timeout. The stat line gains `vr polls`. Hypothesis from the 0.30.91 log; not yet verified on hardware. No VRAM-path speed optimisation in this build.

## 0.30.91

- Tim/DOS: Sound Blaster 16 emulation (DSP at 220h, IRQ 5, DMA 1/5, `BLASTER=A220 I5 D1 H5 T6`) with an 8237 DMA controller. Supports 8/16-bit single-cycle and auto-init playback, direct DAC, time constant and sample-rate commands, DSP version 4.05 and a minimal mixer. PCM is resampled to 22050 Hz with a small buffer in the audio task. Playback is paced by emulated time. Not implemented: ADPCM, recording, stereo mixer modes, MPU-401.
- The first SB/DMA port accesses are logged (`SB in/out/cmd`, `DMA chN`) and the stat line ends with `sb irq N smp N`, to show what Tim probes. Unverified on hardware.
- Tim/Cosmo: the publish interval alternates by 45 ms so the sampled frame no longer aliases with the player blink (0.30.90 log: no page flips, `start 0000`, so the invisible Cosmo was sampling, not display start).
- Host test covers the reset handshake, version and DMA playback with IRQ.

## 0.30.90

- Tim/Cosmo diagnostik: statusraden visar CRTC-startadress, antal startadress-skrivningar per sekund och pel-pan, för att se hur Cosmo växlar sida när spelaren/hint-rutan inte syns.

## 0.30.89

- Tim/Cosmo: EGA-bilder publiceras nu när VRAM varit tyst några tidssteg (eller efter 250 ms) i stället för vid retrace-läsning, så sprites och hint-rutan inte fångas halvritade. Statusraden visar `pub quiet/timeout`. Ej verifierat på hårdvara.

## 0.30.88

- Tim: AdLib/OPL2 music. Writes to ports 0x388/0x389 now drive the DOSBox DBOPL core (shared with the ScummVM port via a small wrapper in otr_scumm) and are mixed into the audio output; before, only the PC speaker was audible. The status line in the serial log shows opl wr N. Built only by CI; sound quality, CPU cost and whether Cosmo detects AdLib are unverified on hardware. Sound Blaster (DSP/DMA) is still not emulated.

## 0.30.87

- Tim (Cosmo): God/Warp buttons now hold Shift (F10 + Shift + G/W); owner confirmed God mode needs the capital G on the keyboard. Warp with Shift is the same assumption and unverified.
- Tim: write-mode-1 latch copy (sprite/background blits) has a fast path in the VGA write, with a host test. Performance effect not measured on hardware yet.

## 0.30.86

- Tim (Cosmo): start-address flips, palette and attribute-register changes now count as a changed frame, so screens drawn without VRAM writes (title/story pages) are published at once instead of after up to 500 ms. Host test passes; not verified on hardware.

## 0.30.85

- Cosmo cheat buttons: the last key is repeated while the combination is held (typematic), like a held key on a real keyboard. The owner found by hand that the keys must be held together; unverified that this makes the buttons work.
- Diagnostics: ignored INT 10h AH=10/AH=02/05/06/07/0B calls are logged (first 12 each) to find what the Cosmo hint dialog needs; not a fix. The hint dialog is still not shown on the device.

## 0.30.84

- Cosmo: frames are published only after the game reaches vertical retrace or flips the display start (250 ms fallback), so sprites (Cosmo, hits) no longer vanish when a half-drawn frame was shown.
- Cosmo: the cheat buttons are unchanged; Life only works once per game (registered version rule).

## 0.30.83

- Cosmo: the MIPS/status line moved from over the game picture (it flickered, since the picture is blitted past LVGL) to a strip below it; the picture is 20 px lower in height.

- Cosmo's Cosmic Adventure: the game maps colours 8-15 to attribute palette registers 0x10-0x17 (seen in the 0.30.82 log), whose DAC entries were black. In EGA mode 0Dh they now hold the bright colours, which should fix the black sky and invisible menu text. Needs on-device verification.
- Cosmo cheat buttons: keys are now pressed 80 ms apart and held about 1 s. Debug worked in 0.30.82; God, Warp and Life did not. Life (C+0+F10) may only work in the registered version, and God/Warp need Debug first.

## 0.30.82

- Cosmo cheat buttons (Life, Debug, God, Warp) did nothing on 0.30.81: the three keys were queued back to back and the emulated keyboard keeps one scancode per IRQ, so only the last key reached the game. The keys are now pressed and released one at a time, 40 ms apart. Needs on-device verification.
- Diagnostics for the remaining Cosmo colour problem (black areas and invisible menu text with 0.30.81): the log now lists attribute-palette and DAC writes and each distinct VGA write mode combination the game uses. No rendering change.

## 0.30.81

- TIM/Cosmo emulator: the default VGA DAC entries 8-15 (dark grey and the bright colours) were black after a planar mode set. Programs that map attribute palette i to DAC i (Cosmo's Cosmic Adventure) therefore showed bright colours, such as white hint text, as black. They now hold the standard VGA colours. Needs on-device verification.
- Cosmo's Cosmic Adventure uses a Keen-style touch layout: mirrored columns (Menu/Esc, Up, Down, Bomb, Jump, Enter, Left/Right) read through two simultaneous contacts, with a cheat strip: Life (C+0+F10), Debug (Tab+F12+Del), God (F10+G) and Warp (F10+W). TIM keeps its touchpad layout. Not hardware-verified.

## 0.30.80

- Cosmos Cosmic Adventure 1-3 (experimentellt): menyposter för mapparna `/sdcard/otr/cc1`, `cc2`, `cc3` (COSMO1.EXE, COSMO2.EXE, COSMO3.EXE) som körs i DOS-emulatorn via samma skärm som Tim. Emulatorn stöder nu EGA-läge 0Dh (320x200, 16 färger, planar) med CRTC-offset och pel panning. Ingen touch-/tangentmappning än (BLE-tangentbord fungerar). Host-test OK; ej testat på hårdvara. Skicka loggen för att se vad som saknas (INT, portar, instruktioner).

## 0.30.79

- Tim: profilern loggar vilka 64 KB-block av gästminnet kod (CS:IP), stack (SS:SP) och data (DS:SI, ES:DI) pekar in i (`prof blk ...`), för att välja vad som ska ligga i intern SRAM. Minnessvepet i 0.30.78 visade 9 cyc/läsning upp till 64 KB men 82-178 över 256 KB i PSRAM. Ej hårdvaruverifierat.

## 0.30.78

- Tim: the 256 KB L2 cache setting from 0.30.77 is removed (it broke the boot, see below); the default cache is kept.
- Tim: the PC-profiler tables (16 KB since 0.30.76) moved from internal RAM to PSRAM, giving back the internal RAM the profiler had been using. Not yet verified on hardware.

## 0.30.77

- Tim: the start-up bench logs `bench sweep` cycles per read for 16 KB to 1 MB working sets. A 256 KB / 128-byte-line L2 cache setting was tried but made the boot fail (`Could not reserve internal/DMA pool`, rolled back to the previous firmware by the bootloader), so it was removed again in 0.30.78.

## 0.30.76

- Tim: the `prof pc` report now also shows the average CPU cycles per instruction of the slices that ended in each hot block, and a new `prof ops` line counts port accesses and far calls per report. The code byte dump is kept. Diagnostic build; not yet verified on hardware.

## 0.30.75

- Tim: the first three `prof pc` reports are followed by `code ADDR:` lines with the raw bytes of the three hottest code blocks (256 bytes each), for offline disassembly of the hot loops. Diagnostic build; not yet verified on hardware.

## 0.30.74

- Tim: program-counter profile. The CPU now runs in 2000-instruction slices and the code address is sampled after each slice. Every 15 s the log shows the eight hottest 128-byte code blocks (linear address and share of samples, `prof pc`), to find where the interpreted program spends its time before deciding between basic blocks and a code cache. Diagnostic build; not yet verified on hardware.

## 0.30.73

- Tim: the 0.30.72 log showed idle 0 ms/s (CPU-bound, not clock-limited), publishing costing 150-220 ms/s at a 50 ms frame gap, and INT 21h open (AH=3D) taking about 3.3 Mcyc per call (11 % of all cycles; the 4-file cache missed). The read-only file cache now holds 12 files (a failed open still flushes it and retries), and the minimum frame gap is back to 100 ms with the publish budget at about 1/6 of the time.

## 0.30.72

- Tim: planar write fast path for the plain case (write mode 0, no rotate/logic op, full bit mask). Emulated clock raised from 3.0 to 4.0 MIPS and minimum frame gap lowered from 100 to 50 ms now that publishing is incremental. The 1 s log line shows `idle` ms/s (time the CPU was throttled by the emulated clock), so spare capacity can be read directly. Not yet verified on hardware.

## 0.30.71

- Tim: incremental planar publishing, idea from tiny386. The renderer keeps the four plane bytes behind every 8-pixel group and redraws only changed groups; only changed rows are copied to the published frame. A full redraw happens on display start, line compare, height or colour map changes. Host test checks incremental output equals a full render. Not yet verified on hardware.

## 0.30.70

- Tim: the fast interpreter path now handles planar VGA operands (memory
  moves, ALU, STOS/MOVS/LODS/CMPS/SCAS in the A0000-BFFFF window) through the
  VGA bus instead of handing them to the slow interpreter. CMPS now reads the
  source before the destination in the slow path as well.
- Verification: automated host differential test only (now also with a
  planar bus model comparing read/write order); no hardware measurement yet.

## 0.30.69

- Tim (DOS emulator): the fast interpreter path now also handles string
  instructions with REP/REPE/REPNE (block copy/fill/compare), ADC/SBB, IN/OUT,
  INT/IRET/RETF/far call and jump, PUSHF/POPF/SAHF/LAHF, LES/LDS, group 3
  (NOT/NEG/MUL/IMUL/DIV/IDIV), PUSH imm, LEAVE, POP r/m, XCHG r/m, XLAT and
  LOOPE/LOOPNE. Unsupported cases (VGA planar ranges, wrapping offsets, divide
  errors) still fall back to the slow interpreter. The bail statistics now
  record the opcode after prefixes.
- Verification: automated host differential test only (fast vs slow path,
  identical registers/memory/flags); no hardware measurement yet.

## 0.30.68

- **Tim: fast interpreter path (tiny386-style).** New \Cpu::fastRun\ in front of the old \step()\: threaded dispatch (computed goto, one handler per opcode that dispatches the next one), instruction bytes read through a host pointer into the CS window, direct host pointers for memory operands, and lazy arithmetic flags (operands and result kept, flags computed only when read; Jcc after CMP/SUB/TEST decide straight from the operands). Covers ALU, group 80-83, TEST, INC/DEC, MOV forms, LEA, XCHG, PUSH/POP, segment push/pop, Jcc, JMP/CALL/RET, LOOP/JCXZ, shifts, FF /0-/6 and flag instructions. Everything else (INT, I/O, string ops, ADC/SBB, PUSHF/POPF, VGA memory, segment wrap-arounds, \F1\ host calls) is handed to the old interpreter before any state changes, so behaviour is identical.
- The emulated clock cap is raised from 1.5 to 3.0 MIPS so a faster interpreter shows up in game speed.
- New host test \	ests/test_x86_fast.cpp\ runs both paths on random code and compares registers, flags and memory (1.8 M instructions, identical).
- Log: the start-up \ench\ runs with the fast path off and on; \prof fast\ / \prof bail\ show the share of instructions that fall back and which opcodes. **Speed gain on hardware is not yet measured.**

## 0.30.67

- Tim: DOS file opens were the biggest single host cost in the 0.30.66 profile (INT 21h/3Dh about 3 Mcyc per call, 44-59 % of host-INT time, plus seek and read). Read-only files are now kept open after close and reused on the next open (max 4, flushed on any write/create/delete/rename/reset); `SEEK_CUR 0` and no-op seeks skip `fseek`.
- Tim: the interpreter is compiled with jump tables enabled (ESP-IDF default is compare chains for `switch`). Experiment; effect is measured by the MIPS line, not assumed. No hardware verification yet.

## 0.30.66

- Tim: removed the IRAM placement of the interpreter from 0.30.65. It gave no speed-up (1.12 MIPS versus 1.15) and cost about 22 KB of internal RAM (largest free block 122880 -> 102400 bytes), which also affected the non-game modes.
- Tim profiling: the 0.30.65 log showed about 300 cycles per instruction for even simple opcodes and 10-20 % of CPU time in host-handled INTs (opcode F1). New in the log: a start-up micro benchmark (cycles per NOP, MOV imm, MOV reg/mem, raw PSRAM versus internal reads, cost of the cycle counter) and cycles per host INT and per INT 21h function. Not hardware-verified.

## 0.30.65

- Tim: removed the 0.30.64 internal-RAM page mirror. The owner's log showed no gain (about 1.05 MIPS with the mirror on versus 1.15 off; scenes differed between samples), so the hot memory is already served by the cache.
- Tim: the CPU interpreter (`step()` and its helpers) now runs from internal IRAM instead of cache-mapped flash, to test whether instruction-cache misses limit speed. Compare MIPS against 0.30.64 (about 1.15).
- Tim: profiling log every 15 s: cycles per emulated instruction (overall and sampled), REP element operations per instruction and the 8 opcodes that cost the most CPU cycles (`prof` lines). Not hardware-verified.

## 0.30.64

- Tim: the CPU read path now goes through a 4 KB page table. The 24 hottest pages from the 0.30.63 heat map (stack, code and data, ~96 KB) are mirrored in internal RAM; writes go to both copies so host code stays coherent. The mirror is switched on/off every 30 s as an A/B test and each MIPS log line shows `[mirror on/off]`. Not hardware-verified; compare MIPS between the states in the log.

## 0.30.63

- Tim: profiling build. Every 15 s the log prints a heat map of the emulated 1 MB DOS memory (sampled every 64th instruction): the hottest 4 KB pages for code fetches, stack and data operands, and how many pages cover 90 % of the hits. This tells whether the hot parts fit in internal RAM. No behaviour change apart from a small sampling cost.

## 0.30.62

- Tim: faster frame conversion. The 0.30.61 log showed planar VGA access is only ~3 % of the instruction rate (about 33k writes and 30k reads per second at 1.1 MIPS), while publishing frames took about 230 ms/s (~33 ms per frame, 7 frames/s). `renderPlanar` now expands the four bit planes with a lookup table instead of per-pixel shifts (verified identical output in a host check). Expected effect: lower publish ms/s, more frames and more CPU time for the emulator; unmeasured on hardware.

## 0.30.61

- Tim: profiling build. The MIPS log line now also shows frames published per second and planar VGA writes/reads per second, to find where the emulator spends its time. No behaviour change.

## 0.30.60

- Tim: the game never calls the motion counters, and the CRTC height changes during play (e.g. 400 rows) while its Y range stays 0..1916, so scaling Y by the frame height made its pointer drift low. The game's Y position now uses the same units-per-pixel as X. 0.30.59's motion-counter change is reverted. Unverified on hardware.

## 0.30.59

- Tim: the 0.30.58 log showed the game sets its mouse range to 0..2556 x 0..1916 (4 units per pixel) and frame rows 471, so the Y range was not the problem. INT 33h function 0Bh (motion counters) reported Y at twice the X rate (8/1 vs 8/2 mickeys per pixel); in planar modes Y now uses the same rate as X. Unverified on hardware.

## 0.30.58

- Tim: diagnostic build. The emulator now logs the INT 33h mouse ranges (X/Y), set-position calls and frame rows, to find why the game's own pointer still sits lower than ours (0.30.57's 1:1 Y mapping did not fix it on hardware). No behaviour change.

## 0.30.57

- Tim: fixed the game's pointer sitting too low, growing toward the bottom. The mouse position was scaled
  to the default 480-row INT 33h range using the CRTC height (400/448), so Y was stretched. Planar modes with the
  default range now map Y 1:1. Owner-reported on 0.30.55; fix unverified.

## 0.30.56

- Tim (experiment): the emulator object (CPU registers/tables) and its 32 KB task stack are allocated in
  internal RAM (PSRAM fallback) instead of PSRAM, ~35 KB of the ~170 KB free. The 1 MB DOS memory, VGA
  planes and frame buffers stay in PSRAM. Logs `emulator object N bytes, internal RAM`. Compare MIPS with
  0.30.55; unverified on hardware.

## 0.30.55

- Tim: the picture is now scaled into a full-screen landscape buffer and blitted by the PPA straight
  into the display framebuffer (same path as Supernova video), bypassing LVGL. A touch/mouse pointer
  overlay is drawn at 8 ms intervals with only small rectangles re-blitted, independent of the emulator frame
  rate. The game still draws its own (slower) pointer. The emulator task is back on core 1 -> core 0
  (the 0.30.54 core-1 test showed no gain: 1.08 MIPS avg vs 0.96). Untested on hardware; check
  edge noise at the picture's right/bottom edge (Supernova crops 16/6 px there).

## 0.30.54

- Tim: the emulator task runs on core 1 (was core 0) to keep it away from the
  Bluetooth/SDIO tasks. Experimental; compare the MIPS log with 0.30.53
  (average 0.96). Unverified on hardware.

## 0.30.53

- BLE auto-reconnect scan (used while a game runs and a saved device is
  missing) now runs at 10 % duty instead of continuously, to reduce load on
  the C6 link; Tim measured 0.4-1.1 MIPS with BLE active versus ~1.7 before.
  Whether the scan was the cause is unverified.

## 0.30.52

- Tim: BLE mouse support (relative motion moves the game pointer, left and
  right buttons click; sensitivity is set under "Saved Bluetooth devices").
  Unverified on hardware.

## 0.30.51

- Mouse sensitivity slider (10-300 %) in "Saved Bluetooth devices"; it scales
  all BLE mouse motion and is kept in NVS. Unverified on hardware.

## 0.30.50

- Settings: "Saved Bluetooth devices" lists the remembered keyboard and mouse
  (name and address) with Forget buttons that disconnect, delete the bond and
  the saved entry. The device name is stored at pairing. Unverified on
  hardware.

## 0.30.49

- Fix: BLE mouse reports without a leading report ID (as BLE notifications
  normally are) were discarded in 0.30.48. Unverified on hardware.

## 0.30.48

- BLE mice now use report mode (with the HID Report Map) before the boot
  mouse characteristic, like keyboards; reports with another report ID are
  ignored. The MX Master 3 connected but sent nothing in boot mode.
  Unverified on hardware.

## 0.30.47

- BLE: the first 20 mouse reports are logged (`ble: report h=.. len=..`) to
  diagnose a mouse that connects but does not move the pointer.

## 0.30.46

- BLE: stale bonds from earlier pairing attempts are removed when the
  Bluetooth stack starts; only the saved keyboard and mouse are kept. The
  controller could not restore all bonds' IRKs
  (`failed to configure restored IRK`, `BLE_ERR_MEM_CAPACITY`).
- The pairing dialog texts say "device" instead of "keyboard", as they are
  also used for mice. Unverified on hardware.

## 0.30.45

- BLE pairing: Secure Connections always fails on the P4 with the C6 hosted
  controller (DHKey check, esp-hosted-mcu#241), so pairing is now legacy
  only and asks for the passkey once. The negotiated method is logged
  (`ble: pairing method: action=.. sc=..`).
- NimBLE bond store raised to 10 (`CONFIG_BT_NIMBLE_MAX_BONDS`); the earlier
  `ble_store_config_write_our_sec rc=27` means the store was full, since
  each pairing with a random address added a bond. Unverified on hardware.

## 0.30.44

- BLE keyboards: reports of 7 bytes (modifiers plus six keys, no reserved
  byte, as sent by the MX Keys) are now decoded. 0.30.43 received the keys but
  read them at the wrong offset. Unverified on hardware.

## 0.30.43

- BLE keyboards now subscribe to the HID report characteristics (report mode)
  and only fall back to the boot keyboard characteristic when none exists.
  The MX Keys paired but delivered no keys through the boot characteristic.
  Key reports are logged (`ble: key report ...`) to help diagnose this.
  Unverified on hardware.

## 0.30.42

- BLE mouse support: a mouse is paired from the same Bluetooth scan (shown with "(mouse)") and remembered separately from the keyboard; both can be connected at once. Boot-protocol mice and mice with a report descriptor (buttons, X/Y, wheel) are handled. In Loom, Monkey Island, Indy, Zak and Tentacle the mouse moves the pointer and its left/right buttons click. Unverified on hardware.
- BLE keyboard pairing: when Secure Connections pairing fails (MX Keys: peer reported DHKey check failed, rc=1291), pairing is retried once with legacy pairing. Unverified on hardware.

## 0.30.41

- BLE keyboard now also works in the directly created character-wheel dialogs: Wi-Fi password and the Yatzy/ColorSort/player-name entry (TextInput::adopt). Owner report on 0.30.39: Wi-Fi password did not accept the keyboard because that screen does not use TextInput::open.
- BLE keyboard in Loom/Monkey/Indy/Zak/Tentacle (SCUMM) as well as the AGI/SCI parser games; keys go to the game as typed. Unverified on hardware.

## 0.30.40

- Separate SoundFont for the adventure games (Loom/Tim/Sky): new "SoundFont för äventyrsspel" choice in the game settings (NVS `adv_sf2`; empty = `default.sf2` / first valid). It no longer follows the Karaoke font.
- SoundFont reverb/chorus delay lines (~30 kB) are now allocated in PSRAM first instead of internal RAM, to stop the ~33 kB internal-RAM drop seen after the first Karaoke SF2 load. Unverified on hardware; compare the `heap` log before/after the first Karaoke font load.
## 0.30.39

- A paired BLE keyboard now also types into every text field that uses the shared text input (Wi-Fi password, names, file and chip passwords, search and so on), both in the QWERTY and the scroll-wheel layout. The saved keyboard reconnects when a field opens and disconnects when it closes; Enter confirms, Esc cancels, Backspace deletes. The touch keyboard stays. Characters follow the US layout, so Swedish letters still need the touch keyboard. Starting BLE on first use costs internal RAM only when a keyboard has been paired. Not yet verified on hardware.

## 0.30.38

- BLE keyboard in the Sierra parser games (AGI and SCI: SQ1-5, PQ1-3 and the others on the parser path). A keyboard paired in Administration reconnects automatically when the game starts and types into the parser; arrows walk, Enter, Backspace and Esc work, keypad 5 stops. The touch keyboard stays available. Keys are paced about 120 ms apart and a held key does not repeat. Not yet verified on hardware.

## 0.30.37

- Diagnostics: the periodic `heap` log line is now quiet while memory is stable. It is written when internal free, the largest block or the largest DMA block changes by 4 KB or more, on a new minimum, and at least every 10 minutes. The `meminv` task list now shows which CPU core each task is pinned to (`any` = not pinned). Not yet verified on hardware.

## 0.30.36

- Color Sort: clearer, fully saturated colours (red, orange, yellow, white, green, cyan, blue, purple, pink, brown). Symbols and stripe patterns are unchanged and still selectable. Not yet verified on hardware.

## 0.30.35

- Navigation: Yatzy, Pig, Farkle and Ship Captain Crew now have a back button at the top left of the game screen. It asks the same confirmation as the menu button and, when confirmed, returns to the dice-game list (it used to return to the home menu). Sudoku, Hitori, Solitaire and Color Sort now go back to the pastimes list instead of the home menu. Not yet verified on hardware.

## 0.30.34

- Memory: the game state of Solitaire, Color Sort (score book) and Chip's Challenge (about 18.6 KB in total) now lives in PSRAM instead of static internal RAM (main/psram_static.h). Expected: internal free about 18 KB higher. Not yet verified on hardware: check meminv before/after, and that the three games start, save and load as before.

## 0.30.33

- Memory: the ~45 KB of internal RAM that used to appear unexplained during boot is the ESP-Hosted
  (Wi-Fi to the C6) SDIO transport starting by itself, including two 15.9 KB DMA staging buffers. It is
  now set to one staging buffer (`CONFIG_ESP_HOSTED_HOST_SDIO_RX_STAGING_SLOTS=1`), which frees about
  15.9 KB of internal DMA RAM. Trade-off: lower peak Wi-Fi receive rate (uploads to the device, OTA upload,
  SD file upload); compare speed with 0.30.32 before keeping it.
- Diagnostics: `memtrace` log lines (internal free / largest / DMA largest / PSRAM free) when the Yatzy player
  screen, game, mini games and results open, to see what each screen costs before changing it.

## 0.30.32

- Firmware update check is now scheduled instead of running at every start: Admin > "Automatic update
  check" = Manual only / Daily / Weekly (default) / Monthly. The time of the last answer is kept in NVS
  (`fw_last`, needs a valid clock); the check button still works at any time. Old installs with the startup
  check switched off map to "Manual only". After a scheduled check that finds no newer version the device
  restarts (only within 10 minutes of boot and while the screen has been untouched for 15 s), so the TLS/HTTP
  heap use never sticks for the rest of the session.
- Diagnostics: finer `memstep` marks around the boot UI, LVGL task, RTC and audio start, and heap lines inside
  the audio init, to see what really takes the internal RAM between touch and audio (the audio buffers
  themselves are small: I2S DMA about 8 KB and an 8 KB mixer stack).

## 0.30.31

- Removed the USB-C audio output (USB host stack, UAC driver, `GET /api/usbaudio`, hub
  config). The host port supplies no VBUS, so it was unusable; this frees the
  `usb_lib`, `usb_cli`, `USB UAC Host` and `usb_open` internal task stacks and the
  USB host heap. Compare the `meminv`/`memstep` logs against 0.30.29/0.30.30.

## 0.30.30

- Diagnostics: boot logs a `memstep` line after each init step (log, SD, config,
  display, touch, audio, USB audio, players, Wi-Fi, web, OTA UI) with internal
  free, largest internal block, largest DMA block and PSRAM free. Use it to
  see which step shrinks the largest block before reordering allocations.

## 0.30.29

- Memory: the `ws_poll` and `sd_trace` task stacks and the mDNS task
  (`CONFIG_MDNS_TASK_CREATE_FROM_SPIRAM`) move from internal RAM to PSRAM via
  `createPsramStackTask`, freeing about 10 KB of internal RAM. System, USB,
  audio, httpd and ESP-Hosted tasks are left unchanged.
- Verification: CI build only. Compare `meminv` (internal free and the
  `ws_poll`/`sd_trace`/`mdns` stack lines) against 0.30.28 on the device;
  not yet owner-verified.

## 0.30.28

- UI: back is now at the top-left of the header in all menus and sub-menus too (Dice games, Adventures, Pastimes, variant/player/picker lists, Sudoku/Hitori/Solitaire/Color Sort/Chips menus and level lists, player/stat lists, Keen/Loom/Sky/TIM notices, Multiplayer), via `Theme::screenBack` / `selectionHeader(..., backCb)`. No back button at the bottom of long lists any more; the freed space goes to the list/footer (Multiplayer Scorecard/Refresh are now full width).
- Layout is CI-built only, not hardware-verified.

## 0.30.27

- UI: unified back button (`Theme::backButton`) at the top-left of the header, 44 px at 100 % UI zoom and scaled with the zoom setting (85/100/115 %). Applied to Sudoku, Solitaire, Color Sort, Hitori, Chips, Touch test, Yatzy player centre, Supernova, Settings and Karaoke (moved from the top right). Header info text shifts right accordingly.
- Not yet changed: Loom, Sky, Multiplayer, Update/OTA; Keen/TIM side-column and Wi-Fi Cancel are documented exceptions. Layout is build-verified only (CI), not hardware-verified.
- Rules draft: `docs/UI_BUTTON_RULES.md`.

## 0.30.26

- BLE keyboard: fix key parsing for keyboards that send 11-byte input reports
  (modifier byte + 10 keys, no reserved byte, e.g. the owner's Lenovo "YB9 KB").
  Previously the first key landed in the reserved slot, so single presses were
  ignored and only overlapping sequences registered. Modifier position in that
  layout is assumed to be byte 0 and still needs an owner check (Shift/Ctrl).

## 0.30.25

- Admin: after a successful BLE pairing the connection stays open and a
  "keyboard test" dialog shows what you type (plus a key counter and the last
  HID usage code), so the keyboard can be verified without starting a game.
  Closing the dialog disconnects.
- Diagnostic: the BLE keyboard logs every received HID report and key event
  (`ble: report ...`, `ble: key ...`). 0.30.24 paired and connected in Keen
  but the owner saw no reaction to keys.

## 0.30.24

- BLE keyboard also drives Commander Keen: ui_keen connects the saved keyboard when the game starts (HID usage to SDL 1.2 key codes via `BleHidMap::sdlSym`). Not verified on hardware. TIM was found unsuitable for keyboard testing (no visible effect in 0.30.23); mouse support (step D) is the next step for TIM.

## 0.30.23

- BLE step C: BLE keyboard in The Incredible Machine. In the scan result (Settings > Administration > Bluetooth scan) each HID device has a 'Pair' button; the keyboard is paired with a passkey shown on screen (type it on the keyboard, then Enter). The bond is stored in NVS and the keyboard address under `otr_ble/kbd`. When TIM starts, the P4 reconnects to the saved keyboard automatically and maps HID keys to XT scancodes (US layout, `main/ble_hid_map.h`, host test `tests/test_ble_hid_map.cpp`). Modifier keys no longer fill the DOS keyboard buffer. Not verified on hardware; Keen and mouse (step D) are not included.

## 0.30.22

- BLE step B: the P4 now carries a NimBLE host stack over the ESP-Hosted C6 controller (HCI over SDIO). Settings > Administration has a 'Bluetooth scan (test)' button that starts the stack on first use, scans 8 s and lists devices (HID keyboards/mice marked), and logs free internal RAM before and after BT start-up on the serial log (tag ble). NimBLE memory is allocated in PSRAM. Compatibility: needs the BT-enabled C6 host_fw.bin (0.30.17 or later). Static internal RAM grows with the NimBLE host; check the build map. Not verified on hardware.

## 0.30.21

- The update-mode button moved from the Wi-Fi screens and the home screen to the Administration page (Settings > Administration, PIN-protected). Not verified on hardware.

## 0.30.20

- C6 (Host) radio update now receives the whole image into PSRAM first and only then writes it to the C6, so the Wi-Fi upload and the SDIO writes no longer run at the same time. Owner-verified on hardware: the C6 update of 1415600 bytes completed in about 12 s and the C6 reported host=3.1.0 coprocessor=3.1.0 (match) after restart. In 0.30.19 update mode (plenty of free RAM) the C6 OTA still failed at varying points with ESP-Hosted RPC timeouts (msg_id=273) while uploading. Not verified on hardware.

## 0.30.19

- New update mode: a button on the Wi-Fi screens and the home screen reboots into a lean boot with only Wi-Fi, the web server and OTA upload (no SD recount, update check, or game code running), showing Wi-Fi status, IP and a memory line; Exit reboots to normal. Same image, so static RAM is unchanged. The ESP-Hosted RPC failure (C6 OTA and update check time out) seen in 0.30.16/0.30.18 is not diagnosed; not verified on hardware.

## 0.30.18

- Internal-RAM relief: Keen's remaining large zero-initialised globals (LZ dictionary, string table, INI line buffer and path buffers, crash text; about 25 KB) now live in PSRAM. Map comparison of CI builds showed Keen had added about 71 KB of static internal RAM between 0.30.0 and 0.30.16, shrinking the heap and the DMA-capable block the C6 SDIO link needs.
- The automatic update check is skipped while the largest DMA-capable internal block is below 12 KB, and heap is logged after the check, to find what fragments DMA RAM. Not verified on hardware; whether DMA-largest recovers is to be confirmed from the owner's log.

## 0.30.17

- C6 radio firmware (`host_fw.bin`) is now built with the Bluetooth LE controller enabled (HCI over the SDIO/VHCI path, Wi-Fi unchanged), as step A of BLE keyboard/mouse support for game mode. The P4 firmware itself is unchanged apart from the version; no BT host stack yet.
- Compatibility/migration: the C6 must be updated with the new `host_fw.bin` for BLE to become available later; Wi-Fi, web upload and OTA must be re-verified after the C6 update. Not verified on hardware.

## 0.30.16

- Fix: 0.30.15 did not build (a mangled line in `ui_tim.cpp`); the TIM touchpad and clock change are otherwise as described in 0.30.15.
- OTA: when the upload size is known, the firmware image is received completely into PSRAM before anything is written to flash, so flash erase/program no longer overlaps radio reception (suspected cause of the starved DMA memory and C6 RPC timeouts during OTA). A non-app file is rejected on the first byte, and an interrupted upload leaves the flash untouched. Falls back to the previous streaming path if PSRAM or the size is unavailable. The C6 radio update is unchanged. Awaiting device verification (the staging path only runs when updating *from* 0.30.16 or later).
- Owner-confirmed on device: the TIM touchpad control works and the game speed feels OK. TIM sound is not yet reported.

## 0.30.15

- TIM: the picture is now a touchpad. Dragging moves the pointer relative to the finger with speed-dependent gain (a slow full-width drag moves it half the width). Tap to click; tap and touch again within 350 ms to hold the button while dragging.
- TIM: the emulated clock is set to 1.5 MIPS (the device sustains ~1.7) so animations run in real time instead of ~55 % speed. Awaiting device verification.

## 0.30.14

- TIM: touch-as-mouse now maps to the 640x480 range of planar mode (it only covered the top 200 rows), non-planar modes keep 640x200.
- TIM: the frame is only converted when video memory changed, with an adaptive frame interval, and the log prints MIPS and publish cost once a second. Awaiting device verification.

## 0.30.13

- Experimental DOS emulator (`components/otr_dos`): x86 real-mode interpreter, DOS/BIOS HLE, planar VGA mode 12h,
  mouse and PC speaker. First target is The Incredible Machine from `/sdcard/otr/tim` (launcher entry in game mode,
  touch acts as the mouse, "R" toggles the right button). Host tests `test_x86` and `test_dos` run in CI; speed on the
  P4 is unmeasured and nothing is hardware-verified yet. See [docs/DOS_EMULATOR.md](docs/DOS_EMULATOR.md).

## 0.30.12

- Keen layout: Left/Right are now 72 px high like the bottom row, the five side buttons shrink to about 67 px to fit,
  the picture is 400 px high, and an Enter button joins Items/God/Pass (menus could not be entered with Fire/Jump on 0.30.11).
  Not yet hardware-verified.

## 0.30.11

- Keen: Fire (Space) and Jump (Ctrl) now select entries in the game's menu (previously only Enter did, which the new
  layout has no button for). Not yet hardware-verified.

## 0.30.10

- Keen touch layout reworked: mirrored left/right columns (Exit/Menu 48 px; Up, Down, Pogo, Fire, Jump 72 px),
  Left/Right in the bottom corners beside the Items/God/Pass strip. Menu sends Esc (the game's menu);
  the separate Enter and Esc buttons are gone. Not yet hardware-verified.

## 0.30.9

- Web OTA upload no longer alternates between 4 kB socket reads and flash writes: the firmware
  is received into 64 kB PSRAM blocks and flashed by a separate task through a 4 x 32 kB PSRAM
  ring, so network and flash overlap. Falls back to inline writes if the buffers or task cannot
  be allocated. Build-checked only; owner to measure upload time on hardware.

## 0.30.8

- Keen: landscape layout with buttons on both sides of the picture; fire button now fires (2-button firing is off, so Space no longer opens the status screen like Enter).
- Keen: on-screen cheat buttons Items (C+T+Space), God (G+O+D) and Pass (held Tab no-clip); cheats are always enabled. Needs on-device verification.
- Owner-confirmed on 0.30.7: Keen sprites and sound work.

## 0.30.7

- Keen: sprites were decoded into a freshly reallocated buffer for each bit plane, losing the lower planes (black body
  parts on Keen and some monsters). The buffers are now allocated once per sprite. Needs on-device verification.

## 0.30.6

- Keen 2/3: EndGame() always loaded episode 1 files (stock demo mode), which crashed folders holding only episode 2 or 3.
  It now loads the folder's own episode. Keen 1 confirmed working by the owner on 0.30.5; Keen 2/3 not yet verified.

- Keen 2/3: added `tools/keen/extract_sounds.py`, which unpacks the sound data from the LZEXE-packed `KEEN2.EXE`/`KEEN3.EXE`
  into `SOUNDS.CK2`/`SOUNDS.CK3` (not shipped in the Steam collection). Sound is PC-speaker data, not MIDI.

## 0.30.5

- Keen: `strings.dat` with LF-only line endings (as in the repository) failed to parse ("1-Player is not a valid
  attribute"); a lone LF is now treated as a line end.
- Keen 2/3: the Steam editions ship no `SOUNDS.CK2`/`SOUNDS.CK3`; the game now starts silently instead of aborting
  when the sounds file is missing. Not hardware-verified.

## 0.30.4

- Fix: the 0.30.2 flash-addressing option had no effect (OTA into app1 still failed with `out of range for 24bit flash mapping` on 0.30.2 and 0.30.3) because `CONFIG_BOOTLOADER_CACHE_32BIT_ADDR_QUAD_FLASH` depends on `CONFIG_IDF_EXPERIMENTAL_FEATURES`, which was not enabled. Both are now set in `sdkconfig.defaults.esp32p4`. The option is documented by Espressif as experimental for quad flash. It grows the bootloader past the 24 KB limit before the partition table, so the bootloader log level is set to NONE (no second-stage bootloader messages on the serial console).
- Migration: needs a full USB flash of the merged image at address `0x0` (the bootloader changes; 0.30.2/0.30.3 did not contain the change). Back up settings to SD first. Not verified on hardware.

## 0.30.3

- Keen: fixed a double free in the episode loader when loading failed (Keen 1 crashed with `tlsf_free` after `Cannot load episode files`), and engine messages are now logged at info level so the reason for a failed load shows in the log. Keen 2 reported `Missing file: data/SOUNDS.CK2`: the original game files must be in the game folder. Not verified on hardware.

## 0.30.2

- Fix: OTA into slot app1 failed with "invalid app file" (flash_mmap: address out of range for 24bit flash mapping). app1 (0xC10000 + 12 MB) ends beyond 16 MB, so the bootloader/app need `CONFIG_BOOTLOADER_CACHE_32BIT_ADDR_QUAD_FLASH`. Owner log from 0.30.0/0.30.1 showed the failure; not yet verified on hardware with this fix.
- Migration: the bootloader changed, so this build needs one more full USB flash of the merged image at address `0x0` (OTA does not update the bootloader). Back up settings to SD first, as for 0.30.0. 0.30.1 (Keen) was never released; its content ships in 0.30.2.

## 0.30.1

Experimental: Commander Keen 1-3 (CloneKeen, GPL) as a game mode. Not yet verified on hardware.

- **Games:** `/sdcard/otr/keen1`, `keen2` and `keen3` appear in the Adventure list when the folder exists. The engine is CloneKeen 8.4 (`components/otr_keen`, GPL-3) on a small SDL 1.2 shim; each game runs after a reboot into the lean game mode.
- **Controls:** portrait screen with the 320x240 picture on top and touch buttons below (d-pad, Jump, Pogo, Fire, Enter, Esc). Two simultaneous touches are supported, so a direction and an action can be held together.
- **Data:** copy your original Keen files plus `tools/keen/clonekeen-data` into each folder; see `docs/KEEN.md`. No game data is included.
- **Unverified:** sound speed and pitch, touch latency, frame rate, saving, and the multi-touch button mapping.

## 0.30.0

**Partition table change - one-time USB flash required.** The P4 OTA slots grow from 7 MB to 12 MB each (the firmware had reached 7093 of 7168 kB); FFat shrinks from 17.875 MiB to 7.875 MiB. OTA cannot change the partition table.

1. Install v0.29.39 and run Settings > "Back up settings to SD" (settings, Wi-Fi passwords, FFat files).
2. Flash the merged image over USB with the ESP Tool web page at 115200 baud, address `0x0`.
3. The first boot restores everything from the SD card automatically. See `docs/BACKUP_RESTORE.md`.

Owner-confirmed: after the USB flash the device came up with the right Wi-Fi and the settings the owner checked unchanged. A device that is OTA-updated to 0.30.0 without the USB flash keeps the old table and runs as before.

## 0.29.39

Preparation for the larger partition table in 0.30.0. This build keeps the 7 MB OTA slots: install it by OTA, make the backup, then see the procedure in `docs/BACKUP_RESTORE.md`.

- **Settings backup:** Settings > "Back up settings to SD" copies all NVS settings (including Wi-Fi passwords, unencrypted) and the FFat files (player profiles; not `events.log`) to `/otr/backup/` on the SD card.
- **Automatic restore:** a store without its init marker (new partition table, erased NVS, reformatted FFat) is refilled from the SD backup at boot, before settings and players load; existing data is never overwritten. Without an SD card nothing is marked, so a later boot with the card can still restore. See `docs/BACKUP_RESTORE.md`. Not hardware-verified yet.

## 0.29.38

- Faster reboots: after a software restart (entering or leaving a game, saving settings, updating) the red/green/blue/white panel colour test is skipped and the final pause is shortened to 0.3 s. Power-on and crash reboots still run the full test. Not hardware-verified yet.

## 0.29.37

- Added Laura Bow 1 (SCI0, `/otr/lb1`), Laura Bow 2 (SCI1, `/otr/lb2`), The Castle of Dr. Brain (SCI1, `/otr/drbrain`), Manhunter: New York (AGI v3, `/otr/mh1`) and Manhunter 2: San Francisco (AGI v3, `/otr/mh2`). They reuse the existing SCI and AGI runners; none is hardware-verified yet. The AGI version codes for Manhunter (0x3107 / 0x3149) are taken from memory of ScummVM's tables and may need adjusting.

## 0.29.36

- SQ5 failed with "font resource 0 not found": its fonts and graphics live in patch files (`0.FON`, `*.V56`, ...) that were never listed. The game directory is now scanned for SQ5 patches. SQ4 confirmed working (sound and speech); not yet verified for SQ5.

## 0.29.35

- SQ4/SQ5 failed to start with "Failed to initialize sound driver": CD SCI1 games ship no PCjr patch (101). SCI1+ games without it now use the AdLib driver. Not hardware-verified.

## 0.29.34

- Gold Rush! (Sierra AGI v3, 1988) added as an experimental game from `/otr/goldrush` (`GRDIR`, `GRVOL.0`-`.2`, `OBJECT`, `WORDS.TOK`; the "Gold Rush! Classic" Steam release works). The AGI v3 loader uses the fixed `GR` file prefix because the port cannot list directories. The game asks a manual-based copy-protection question; not hardware-verified.

## 0.29.33

- Space Quest IV, Space Quest V and Police Quest III added as experimental SCI games (`/otr/sq4`, `/otr/sq5`, `/otr/pq3`). SQ6 and PQ4 need the SCI32 engine and are not supported. SQ4/SQ5 CD speech (`RESOURCE.AUD`) and sound use only the AdLib/PCjr drivers; none of this is hardware-verified.

## 0.29.32

- Space Quest I VGA remake (SCI1.1, 256 colours) added as an experimental game from `/otr/sq1vga`; the original AGI Space Quest I stays in `/otr/sq1`. Runs through the same SCI engine as PQ2/SQ3 with menu save/load. Not hardware-verified; sound uses the AdLib/PCjr drivers only.

## 0.29.31

- Police Quest II / Space Quest III: the menu Save/Load now works for the SCI games (slots 1-6, files `pq2.001` ...), using the engine's own save format; the games' own save screens use the same files. Not hardware-verified.

## 0.29.30

- Space Quest III (SCI0, experimental): new launcher card reading `/sdcard/otr/sq3` (same SCI runner as Police Quest II). Not hardware-verified; CI build only.

- Space Quest I/II and Police Quest I: the menu Save/Load now works (it was only wired to the SCUMM engines, so it always failed). It uses the engine's own save slots (`sq1.001` ...). Police Quest II/Space Quest III still have no save (the SCI save code is not ported yet). Not hardware-verified.

## 0.29.29

- Police Quest II: fixed the start failure "Music plugins must be loaded" (SCI sound setup queried the missing MIDI plugin list); it now selects the PCjr driver directly. Not hardware-verified.

## 0.29.28

- Police Quest II (SCI0, experimental): first runnable SCI game, started from a new launcher card reading `/sdcard/otr/pq2` (`RESOURCE.MAP`, `RESOURCE.00x`, `PATCH.*`). Parser keys, arrows and Stop as in the AGI games. Sound uses the PC speaker/PCjr class drivers. Game script patches and ScummVM save/load are not included (the game's own save screens are used). Not hardware-verified; CI build only.

## 0.29.27

- SCI engine groundwork (Police Quest 2, SQ3 and later SCI0/SCI1 games): the ScummVM SCI0/SCI1 sources are vendored into `otr_scumm` with shim headers. It is compiled but not yet referenced or runnable, so there is no behavior change; no game can start yet.

## 0.29.26

- AGI games (SQ1, SQ2, PQ1): new stop button on the key strip (sends keypad 5, "stationary") so the hero can be halted after an arrow press. Untested on hardware.

## 0.29.25

- Police Quest I (original EGA/AGI version, interpreter 2.917) added as a test build: same AGI engine and UI as SQ1/SQ2, data in `/otr/pq1/`. Use the files from the `EGA` subfolder of the Steam collection (it has `VOL.0-2`); the VGA remake in the parent folder (`RESOURCE.000`) is SCI and not supported yet. Untested on hardware.

## 0.29.24

- Space Quest II (AGI, interpreter 2.936) added as a test build next to SQ1: same engine and UI, data in `/otr/sq2/`. Untested on hardware; the game version is assumed to be 2.0F (Steam/GOG copy).

## 0.29.23

- Space Quest I: fixed the sound that came out as a repeated growl. The PCjr sound generator only mixed a voice into the output when a new 60 Hz note tick started inside the same buffer; with the port's 64-sample mixer reads most buffers were silent. Voices with remaining data are now always mixed.

## 0.29.22

- Space Quest I: fixed the black screen. The engine base returned a play time of 0, so the AGI game timer never advanced and the interpreter never ran a cycle. The base now counts real elapsed time.

## 0.29.21

- Space Quest I: diagnostic build for the black screen. Logs `agi: room N lit L screen WxH` every 3 s (current room variable and how many sampled pixels are non-black). No behavior change.

## 0.29.20

- Space Quest I: fixes the start-up error (`MidiDriver::getDeviceHandle`) by forcing the PCjr sound emulation. Still untested beyond start-up.

## 0.29.19

- Space Quest I (experimental, first compile): ScummVM AGI engine added to `otr_scumm` (v2 layout: LOGDIR, PICDIR, VIEWDIR, SNDDIR, OBJECT, WORDS.TOK, VOL.x in `/otr/sq1/`). PCjr-style sound, the game's own save/load screens, parser input through a keyboard button plus arrow/backspace/Enter keys. Not run on hardware yet; the launcher card is new. ScummVM dialogs, debugger and predictive input are stubbed out.

## 0.29.18

- Zak: diagnostic build. The Towns player logs every sound it starts (id and type: 0 PCM, 1 FM/Euphony, 2 CD) so we can see whether FM music is requested at all. No audio behavior change.

## 0.29.17

- Zak (experimental): the upstream FM Towns audio module (PCM sampler, YM2612-style FM synth, Euphony sequencer) is now part of the build and handles all Zak sound resources (CD, PCM effects, FM music/jingles) through ScummVM's Towns player, replacing the earlier hand-written PCM/CD path. If the player cannot start, the old path is used. Not hardware-verified; watch for memory/CPU load and stutter.

## 0.29.16

- Zak (experimental): a looping Towns PCM effect that is re-triggered while still playing is no longer restarted or stacked; non-looping effects restart cleanly instead of overlapping themselves. Per-effect log line removed. Unverified on hardware.

## 0.29.15

- Zak (experimental): FM Towns PCM sound effects (type 0 resources) are decoded and played through the mixer. Mono, no envelopes/pan/pitch shifts; Euphony/FM sounds are still silent. Unverified on hardware.

## 0.29.14

- Zak (experimental): CD music track is now read from the FM Towns sound header (track info at +22; the owner log showed track 5 for sound 93). Unverified on hardware.

## 0.29.13

- Zak (experimental): sound resources are read raw like the FM Towns version instead of through the PC small-header reader, which discarded them. Unverified on hardware.

## 0.29.12

- Zak (experimental): sound resources are now loaded on demand (the log showed every trigger found its resource missing), so the sound/CD-track routing can finally run. Still unverified on hardware.

## 0.29.11

- Zak (experimental): diagnostic logging of sound triggers and CD play requests; no behaviour change. v0.29.10 logged nothing, so the sound path is still unknown.

## 0.29.10

- Zak (experimental): CD music resources are routed to the CD layer and their header bytes are logged (the Towns music player is not ported, so v0.29.9 stayed silent). Diagnostic; layout unverified.

## 0.29.9

- SCUMM CD music can now be `TrackN.mp3` (used by the FM Towns Zak tracks); ogg/flac are still tried first. Not hardware-verified.

## 0.29.8

- Zak (experimental): accept the Towns resource-routine opcodes (fixes "engine error" when skipping the intro dialog). The intro itself ran on v0.29.7.

## 0.29.7

- Experimental Zak McKracken (FM Towns data, `/otr/zak/enhanced/`) running on the SCUMM v3 256-colour path with a non-Towns platform id. Not hardware-verified; no CD music yet (tracks are mp3).

## 0.29.6

- The Adventures menu now lists only games whose folder exists under `/sdcard/otr/` (`bass`, `loom`, `tentacle`, `monkey`, `monkey2`, `indy3`, `indy4`); Chips is always shown. New `docs/ADVENTURE_SD_FILES.md` lists the folders and files each game needs. The in-game settings dialog of the SCUMM games has a master volume slider (DAC volume, saved per game in `settings.cfg`), so the speaker level no longer needs a reboot to adjust. In-game Menu ? Hint shows room-based hints from `hints.txt` in the game folder, revealed one at a time (see `docs/ADVENTURE_HINTS.md`; no hint texts are shipped). Indy 3 AdLib now logs each started sound (`adlib: start sound ...`) to diagnose missing in-game sound. Not verified on hardware.

## 0.29.5

- Indiana Jones 3: number keys 1-9 are shown under the picture so the fist fights can be played by touch (the engine only reads digit keys; touching the picture does not work for fights). Which key is which punch/block follows the original game's keypad layout. Not verified on hardware.

## 0.29.4

- Indiana Jones 3 now has sound: the ScummVM AdLib player (`Player_AD`) and the DOSBox OPL2 emulator are vendored into `otr_scumm` (`audio/fmopl`, `audio/chip.cpp`, `audio/softsynth/opl`) and enabled for Indy3, including the Steam (Windows) data. Music and effects come from the game's own AdLib data, so no SoundFont is used. The OPL layer is reusable for other AdLib-only classics.
- Not verified on hardware: built by CI only; owner testing of Indy3 sound is pending.

## 0.29.3

- Last Crusade: the Steam folder has no `00.LFL` (the index lives in the exe), so only `01.LFL`...`99.LFL` and the exe are required. A stub `00.LFL` copied from elsewhere is ignored.

## 0.29.2

- Fate of Atlantis: saved games now show up in the load list (the UI looked for `indy4.sNN` while the engine writes `atlantis.sNN`).

## 0.29.1

- Fate of Atlantis: fixed a stack overflow crash (0.29.0 crashed in the first room). The MP3 decoder now runs in a short-lived task with a larger PSRAM stack.
- Last Crusade: the Steam data keeps its index inside `Indiana Jones and the Last Crusade.exe`, so that exe must now be copied to `/otr/indy3/` along with the LFL files (0.29.0 failed to start without it).

## 0.29.0

- Added Indiana Jones and the Last Crusade (VGA, `/otr/indy3/` with `00.LFL` ...) and Indiana Jones and the Fate of Atlantis (`/otr/indy4/` with `ATLANTIS.000/.001` and `monster.so3`) to the Adventure menu. Experimental; not hardware-verified.
- Fate of Atlantis speech is MP3 (`monster.so3`): new `scumm_mp3.cpp` decodes each line to PCM in PSRAM with dr_mp3 (MIT-0). Its music uses the same SoundFont synth as Monkey Island 2.
- Last Crusade has no music: the AdLib driver is not ported and the CD tracks are not used by this data set.

## 0.28.3

- **MI2:** sifferknapparna (0-9, backsteg, Enter) ligger nu som en permanent rad under bilden i stället fär i menyn.

## 0.28.2

- **MI2:** kodskärmen ("Mix dead cats...") accepterar vilka siffror som helst, men behöver tangenter. Nytt: menyvalet "123 + Enter" (sifferknappar, Enter, backsteg) skickar tangenter till spelet. MI1 härdvaruverifierad av ägaren; MI2 ej härdvaruverifierad.

## 0.28.0

- **Monkey Island 1 och 2 (SCUMM v5):** nya kort under Spel. MI1 (CD-versionen, /otr/monkey/) spelar CD-musiken från Track*.fla (nytt FLAC-strömmande via dr_flac, bredvid .ogg). MI2 (/otr/monkey2/) spelar iMUSE-musik via SoundFont-synten, samma väg som DOTT. Sparfiler i respektive mapp. Ej härdvaruverifierad.

## 0.27.5

- **DOTT-ljud, MIDI-kanaler:** i 0.27.4 saknade MIDI-drivrutinen kanalobjekt (llocateChannel gav null), vilket gav tyst musik och en krasch (heap-assert) vid inlsning av sparat spel. Drivrutinen rver nu MidiDriver_MPU401 och har 16 riktiga kanaler. Ej hrdvaruverifierad.

## 0.27.4

- **Day of the Tentacle med ljud:** musiken (iMUSE, General MIDI) spelas via SoundFont-synten, talet läses ur monster.sof (FLAC, avkodas till PCM i PSRAM med dr_flac) och ljudeffekterna ur TENTACLE.001. Kräver en SF2 i /otr/sf2/ (samma val som karaoke: vald font, annars default.sf2, annars första fungerande); Yamaha eller GeneralUser-GS rekommenderas.
- Begränsningar: mono-utgång; iMUSE:s 100 Hz-timer drivs från motortråden och kan därför hacka under tunga laddningar; SF2 laddas i bakgrunden så de allra första musikkommandona kan gå förlorade. Ej hårdvaruverifierad.

## 0.27.3

- **Day of the Tentacle (första steget):** nytt kort i Äventyr-hubben. Spelet körs i samma motorspår som Loom (ScummVM-motorn, v6-skript, 320×200) i spelläge med `TENTACLE.000` och `TENTACLE.001` från `/otr/tentacle/` på SD-kortet; sparfiler ligger i `/otr/tentacle/saves/`. Peksteg: tryck = vänsterklick, håll = högerklick, plattan för finmotorik, som i Loom. Distaff och anteckningsbok visas bara i Loom.
- Inget ljud och inget tal ännu (text visas som undertext): musiken (iMUSE via GM-synten) och `monster.sof` kommer senare. `.sof` är FLAC i ScummVM (inte Ogg), så talet kräver en FLAC-avkodare; `docs/SCUMM_FEASIBILITY.md` rättad.
- Ej hårdvaruverifierad: bygget har inte körts på kortet, och v6-koden har inte körts ens på host. Det är okänt om OTA-partitionen och minnet räcker.

## 0.27.2

- Tidsfördriv-menyn: korten och Tillbaka-knappen ligger nu i en flex-kolumn (som startmenyn) i stället för handräknade positioner, så Tillbaka hamnar alltid sist och inte över Sudoku-kortet.
- Uppladdning: TCP-fönstret höjt 32 → 48 KB (`CONFIG_LWIP_TCP_WND_DEFAULT=49152`, mottagarbrevlåda 32 → 48) för att testa om Wi-Fi-mottagningen (~0,88 MB/s) kan snabbas upp nu när internt RAM räcker. Återställ till 32768/32 om hastigheten inte ökar eller något blir instabilt.
- Ej hårdvaruverifierad; mät uppladdning av Track1.ogg (förut 43,7 s) och kontrollera `meminv`.

## 0.27.1

Mer internt RAM i normalläget. Kartläggning av `.map` visade ~370 KB statiskt internt RAM (IRAM 167 KB, `.bss` 157 KB, `.data` 45 KB).

- Stora globala buffertar flyttade till PSRAM med `EXT_RAM_BSS_ATTR` (~42 KB): Sudoku-SD-block, multiplayer-WebSocket-ram, `kara_web`-JSON, Chips banbuffrar och bildtabell samt språktabellen. Ljudkedjan (Supernova-ljudring, karaoke-synt, USB-audio) lämnas internt.
- Programvaru-H.264-avkodaren (`CONFIG_VIDEO_DECODER_SW_H264_SUPPORT`) avstängd; all lokal video är MJPEG i AVI via hårdvaruavkodaren (~21 KB IRAM).
- Ej hårdvaruverifierad; jämför `meminv` (normalläge: internt ledigt/min free och DMA min free) mot 0.27.0 och testa Sudoku, Chips, karaoke-webb, multiplayer och Supernova-video.

## 0.27.0

Ny generation: Äventyrsläge (omstart till ett nätverkslöst spelläge) och ScummVM-stöd (Loom, Beneath a Steel Sky) tillsammans med Chip's Challenge, plus snabbare filöverföring (nedladdning ~1 MB/s, uppladdning ~0,9 MB/s på Track1.ogg).

- Ny engångslogg `meminv` ca 45 s efter boot: internt RAM, DMA och PSRAM (total/ledigt/största block/min) samt varje task med stackplacering (internt eller PSRAM) och högsta stackanvändning. Ändrar inget beteende.
- Ej hårdvaruverifierad; skicka loggraderna med `meminv` för inventeringen.

## 0.26.168

- Uppladdning: mottagningen fyller nu varje 64 KB-buffert helt innan SD-skrivaren får den (förut skickades varje mottaget TCP-segment som en egen liten bit), och ringen är 6 × 64 KB i PSRAM i stället för 2 × 32 KB. Mottagning och SD-skrivning ska därmed överlappa i stället för att turas om.
- Ägarmätt: 38,5 MB på 43,7 s (~880 KB/s, förut 51,6 s); mottagningen från Wi-Fi är nu flaskhalsen.

## 0.26.167

- SD-burst vid nedladdning höjd från 64 KB till 128 KB (PSRAM).
- Varje nedladdning loggar tid fördelad på SD-läsning, sändning och paus, för att visa var begränsningen ligger.
- Ägarmätt: ~1,05 MB/s på Track1.ogg (SD-läsning 26 %, sändning 66 %, paus 8 %).

## 0.26.166

- Nedladdning från SD skickar nu `Content-Length`, så webbläsaren visar total storlek och förlopp i stället för "återupptar". Svaret skickas rått (httpd:s chunk-kodning kan inte ha Content-Length) och anslutningen stängs efteråt.
- SD-burst höjd från 32 KB till 64 KB och lwIP `TCP_SND_BUF` sänkt från 32 KB till 24 KB (internt RAM frigörs).
- Ägarmätt: ~950 KB/s på Track1.ogg.

## 0.26.165

- Filnedladdning från SD läser nu 32 KB i en burst till PSRAM och skickar sedan 8 KB-bitar utan SD-åtkomst, med 10 ms paus per burst i stället för per 6 KB. Syftet är att SDMMC-kontrollern ska vara ledig för C6-länken under sändningen.
- Ägarmätt: ~640 KB/s på Track1.ogg.

## 0.26.164

- Releasebygget kräver inte längre ett `-sdcard.zip`: SD-paketet bestod bara av de borttagna rutnätsäventyren och var nu tomt, vilket fick första releaseförsöket att avbryta ("SD bundle is empty"). Releasen innehåller därför inte längre den tillgången. Samma version, ingen ny firmware.
- Webbnedladdning: 6 KB per 10 ms (tidigare 4 KB; 8 KB gav tidigare frysning). Diagnostikbygge för att mäta hastighet/stabilitet; max en nedladdning åt gången gäller redan.
- Ägarmätt: ~356 KB/s på Track1.ogg.

## 0.26.163

- Det gamla rutnätsäventyret är borttaget: motorn (`otr_engine`, `otr_story`), `.adv`-formatet, webbeditorn,
  `/adventure` och `/api/adventure`, SD-paketen `sdcard_bundle/otr/adventure/`, verktyg, tester och dokument.
  Chip's Challenge, Beneath a Steel Sky och Loom påverkas inte; `otr_joystick.h` ligger nu i `main/`.
- Inställningen/NVS-nyckeln `adv_mode` finns kvar (oanvänd av äventyren, ofarlig).
- Ägartestad: grön.

## v0.26.162

- Fix (suspected cause of the web download link loss): background Wi-Fi roaming scans and the firmware-update manifest
  check (TLS) no longer start while a web file transfer is running; they were seen retrying mid-download. Bisect shows the
  loss is intermittent (0.26.126 failed once and passed once). Not hardware-verified.

## v0.26.161

- Fix: Chip's Challenge in game mode could not be left. Back from a level returned to the level list, where the display
  froze (task watchdog inside label drawing, cause not yet found). In game mode Back from a level now leaves the game
  (reboot to normal mode); the list is still shown on entry. Normal mode is unchanged. Not hardware-verified.

## v0.26.160

- New: **Adventure** hub on the main menu with Chip's Challenge, Beneath a Steel Sky and Loom. All three run in game mode
  (reboot without network, more internal/DMA RAM); the games are no longer under Pastimes. Chip's Challenge gets game mode.
- Removed: Arcade (touch test), Z-machine text adventures (`otr_zcode`, `ui_zcode`) and the menu background music
  (the dice theme no longer loops in menus). Pastimes now holds Sudoku, Hitori, Solitaire and Color Sort.
- Migration: Z-machine story files in `/otr/zcode/` are ignored. The tile adventure engine is still present in this build
  but has no menu entry; it is removed in a later version. Not hardware-verified.

## v0.26.159

- Web file download: pace the transfer (4 KB chunks, 10 ms pause) and pause the SD log writer while it runs.
  v0.26.158 logs showed small files download fine but a long transfer (`DISK01.LEC`) kills the C6 RPC link
  after ~7 s while internal memory is still healthy. Hypothesis (unconfirmed): sustained SD reads starve the
  C6 on the shared SDMMC controller. Not hardware-verified.

## v0.26.158

### Fixed
- Normal mode: static internal RAM had grown by about 10 kB since v0.26.135 (map comparison: ScummVM string-encoding tables 4.7 kB, Loom UI 2.9 kB, plus smaller Loom pieces), which fits the drop of the largest DMA block from about 26 kB to 16 kB. The two largest are now placed in PSRAM. Whether this fixes the stalled web file download is unconfirmed. Not hardware-verified.

## v0.26.157

### Added
- Diagnostics for the web file download failure (the C6 link stops answering when the Files tab/download is used, even though the update check now passes): internal/DMA heap is logged every 30 s and at file list and download start/end. No behaviour change. Not hardware-verified.

## v0.26.156

### Fixed
- Normal mode: the update check's TLS handshake drained internal DMA RAM, after which every ESP-Hosted RPC failed (	x_bytes failed, 700+ log lines), the web UI stalled and log downloads were interrupted (v0.26.155 log). During the manifest check and firmware download small allocations now go to PSRAM (same mechanism as BASS). Not hardware-verified.

## v0.26.155

### Changed
- Switching into or out of game mode no longer starts the background SD free-space recount (it needed DMA memory and held the volume lock right after boot). The displayed free space can be slightly stale until the next normal boot. Not hardware-verified.

## v0.26.154

### Fixed
- Loom: the per-frame full redraw added against actor trails (v0.26.142) also erased text printed once onto the screen, such as the level choice labels. It now only runs while an actor is visible in the room. Not hardware-verified.

## v0.26.153

### Fixed
- Game mode: the Loom CD-music decoder task overflowed its 6 KB stack (stb_vorbis needs more) and panicked right after the first scene loaded, rebooting the device. The stack is now 16 KB; game mode frees enough internal RAM for this (hardware log: internal free 112 KB, DMA largest 69 KB versus about 69 KB / 25 KB in normal mode). Not hardware-verified.

## v0.26.152

### Added
- Game mode: starting Loom or Beneath a Steel Sky stores a one-shot boot flag in NVS and reboots. That boot skips Wi-Fi, the C6 host radio, the web server and the update check, so the engine gets the internal RAM and DMA memory the network stack normally uses; the clock comes from the RTC. Leaving the game (any path to the main menu) reboots back into normal mode, and a crash also returns to normal mode because the flag is consumed at boot. The serial log prints game mode '<id>': internal free ..., DMA largest ... for measuring the gain. Not hardware-verified.

## v0.26.151

### Fixed
- Loom CD music used too much internal RAM (12 KB task stack, internal stdio buffer) and left it allocated after leaving the game, which starved SD DMA buffers. The decoder task stack is now 6 KB, the stdio buffer lives in PSRAM and the task, stream and buffers are freed when Loom exits. Not hardware-verified.

## v0.26.150

### Fixed
- Loom CD music played too fast: the persistent stream reported the sample rate before the Ogg file was opened. The first track is now opened before the stream joins the mixer. Not hardware-verified.

## v0.26.149

### Fixed
- Loom CD music: one decoder task and one mixer stream now stay alive for the whole game; each note/track change is a seek instead of reopening the file, so quick distaff note sequences are no longer reduced to the last note. Not hardware-verified.

## v0.26.148

### Added
- Loom: CD music. The ripped CD track (Track1.ogg, any TrackN.ogg) in the game folder is decoded with stb_vorbis (new components/otr_scumm/port/stb_vorbis.c, public domain) by a background task into a ring buffer (about 64 KB plus 1.5 MB working memory, both in PSRAM) and mixed through the Sky mixer; the settings volume now controls it. Sound effects and speech are not handled yet. Not hardware-verified.

## v0.26.147

### Added
- Loom: save and load (six slots, SaveFileManager backed by files in `/sdcard/otr/loom/saves`, performed by the engine's own save code), a notebook for four-note drafts (starts empty because draft sequences may differ per game; "save last 4 notes" names the latest played notes; tap plays forwards, `<<` backwards) and a volume setting. Saves, notebook and volume are kept per player (guest or chosen player), like Beneath a Steel Sky. The volume is stored but has no audible effect until Loom gets sound. Not hardware-verified.

## v0.26.145

### Fixed
- Loom: timer callbacks now run, so the CD music timer advances. Scripts that wait for it (for example after picking up the distaff) no longer hang. Not hardware-verified.

## v0.26.144

### Changed
- Loom: diagnostic log of room, input lock, cursor state and running scripts (when it changes) and of note key presses, to find why the game locks up. Not hardware-verified.

## v0.26.143

### Added
- Loom: note keys c d e f g a b C under the picture, plus buttons that replay the last four notes played (the draft) forwards or backwards. Not hardware-verified.

## v0.26.142

### Fixed
- Loom: force a full redraw every frame so moving actors no longer leave ghost trails. Not hardware-verified.

## v0.26.141

### Changed
- Loom: log every mouse click and the current room, to find why the Practice menu entry does not react.
- Not hardware-verified.

## v0.26.140

### Changed
- Web server is stopped while Loom or Sky runs (frees internal RAM; no file transfer during a game) and restarted when the game is left. It is kept running if an upload, download or OTA is in progress.
- Not hardware-verified.

## v0.26.139

### Fixed
- Loom: the engine's file lookup (SearchMan) now serves the game directory, so `000.LFL` and the other room files are found.
- Not hardware-verified.

## v0.26.138

### Fixed
- Loom: game files are opened case-insensitively (ScummVM asks for `000.lfl`, the files are `000.LFL`); failed opens are logged with path and errno.
- Not hardware-verified.

## v0.26.137

### Fixed
- Loom: link-time stand-in data for unused engine variants no longer takes about 60 kB of internal RAM (v0.26.136 left too little
  DMA memory, causing SD remount loops).
- Web file upload to SD writes in 8 kB slices so large files do not fail when the internal DMA heap is fragmented.
- Not hardware-verified.

## v0.26.136

### Added
- Loom (experimental, first stage of the SCUMM port): new `otr_scumm` component with the ScummVM SCUMM engine, run in the
  existing Steel Sky engine task. Menu card "Loom"; game files (CD version: `000.LFL`, `901.LFL`..`904.LFL`, `DISK01.LEC`)
  go in `/sdcard/otr/loom/`. Touch/pointer pad, skip (ESC), pause and back. No sound, saves or settings yet.
- `otr_sky` gained a generic `startEngine` hook so other ScummVM engines can reuse its task, frame, input and audio plumbing.

### Verification
- Not hardware-verified. Host compile and symbol-closure checks only; the app size and heap use on the P4 are unmeasured.

## v0.26.135

### Added
- Beneath a Steel Sky: Inventory button in the side column moves the pointer to the top edge (where the
  inventory bar opens); a second press moves it back. Touches within 3 rows of the top edge snap to it.
  Not hardware-verified.

## v0.26.134

### Added
- Beneath a Steel Sky: General MIDI music through the SoundFont synth of the karaoke player. The game's
  own music driver data is played by a port of ScummVM's GM channel player (50 Hz poll inside the audio
  callback). The SoundFont is chosen like the karaoke default (`Config` default font, `default.sf2`, else the
  first valid `.sf2` in `/sdcard/otr/sf2`) and loaded whole when the game starts; without one the game stays
  silent in the music channel. New music volume slider in Settings (0 = off); `settings.cfg` gets a fourth
  value (older files still load). Digital music replacements and AdLib/MT-32 are not supported.
  Not hardware-verified.

## v0.26.133

### Added
- Beneath a Steel Sky: Settings button with effects volume, speech volume (0 = off) and subtitles
  on/off. Stored per player next to the save games (`settings.cfg`) and applied immediately.
  Subtitles stay on when the data has no speech. Not hardware-verified.

## v0.26.132

### Fixed
- Beneath a Steel Sky: speech was never enabled, so the CD version stayed silent. The engine now
  allows speech when the data is the CD version (subtitles stay on). Not hardware-verified.

## v0.26.131

### Added
- Beneath a Steel Sky: sound effects. The null mixer is replaced by a small PCM mixer (8 channels,
  8/16-bit raw streams, looping, volume, pause) that feeds the board mixer as its external source
  while the game runs (this pauses the background music meanwhile). Speech exists only in the CD
  version; the floppy data has effects only. Game music is not implemented yet. Not hardware-verified.

## v0.26.130

- BASS: the save buffer is allocated before the engine takes the internal RAM (it was missing at save time, so nothing was written), and save/load failures are now logged with errno. Not hardware-verified.

## v0.26.129

- BASS: save and load. The player is chosen first (guest included); saves live in /sdcard/otr/bass/saves/<guest|p<id>>/ as six slots (slot1.sav..slot6.sav) plus uto.sav. Buttons \Spara\/\Ladda\ below the picture open a slot list; Load also offers the autosave and a new game. Autosave every 5 minutes and when leaving the game, and the autosave is loaded at the next start. Saving is refused while choosing dialogue, in terminals and in the last rooms (as in the original). Format is ScummVM's revision 6 (older revisions are not imported). Not hardware-verified.

## v0.26.128

- BASS: fine-aim trackpad in the lower right corner (drag moves the pointer at a third of finger speed) with separate L (left click) and R (right click) buttons. Not hardware-verified.

## v0.26.127

- BASS: picture is now a crisp 2x (640x400) in the top-left corner of the landscape screen, with a button column on the right (back, skip line, fast mode, pause) and room below for status. Skip line = the engine's space-bar action (advances speech/text), fast = Ctrl-F, pause = P. Escape (skip intro) is not needed because the intro is always skipped; the F5 control panel (save/load/restart) is not part of this port yet. Not hardware-verified.

## v0.26.126

- BASS now runs in landscape (same mode as Karaoke, honours the flip setting): the picture is about 716x447 instead of 480x300, with the back button in a strip on the right. Not hardware-verified.

## v0.26.125

- BASS: the engine's mouse cursor is now drawn on the picture at the last touch position (the headless OSystem had no cursor, so it was impossible to see what was being pointed at). Touch controls themselves are unchanged: tap = left click (walk/use), hold 0.5 s = right click (look). Removed the ScummVM `Adding \0 to String` warning that filled the log. Not hardware-verified.

## v0.26.124

- BASS: the v0.26.123 log still showed `allocate_dma_buf: not enough mem` and `sky: no DMA read buffer` at engine start, and the Wi-Fi coprocessor link (`tx_bytes failed`) dropped. The engine's many small `malloc`/`new` calls (up to 4 KB, `SPIRAM_MALLOC_ALWAYSINTERNAL`) were draining internal DMA-capable RAM. While BASS runs, `malloc` now prefers PSRAM (`heap_caps_malloc_extmem_enable(0)`) and the normal threshold is restored when the engine stops or fails. This applies to every task during a BASS run. Not hardware-verified.

## v0.26.123

- BASS: root cause found from the v0.26.122 log: `sdmmc_cmd: allocate_dma_buf: not enough mem` / `sdmmc_read_blocks failed (0x101)` made the first large `sky.cpt` read return 482 of 310992 bytes. The SD driver needs a bounce buffer from scarce internal RAM when the destination is not DMA-capable/aligned. The engine's file stream now reads aligned 4 KB blocks (unbuffered stdio) into one 64-byte-aligned internal DMA buffer and copies out, so no bounce buffer is needed. The earlier chunk buffer (v0.26.121) was not DMA-aligned. Not hardware-verified. The system hang/Wi-Fi coprocessor RPC loss after the failed start is not yet explained; internal-RAM exhaustion is the suspect.

## v0.26.122

- BASS: diagnostic. The v0.26.121 dump crashed in ROM `strlen` called from `SkyCompact` (null pointer) right after a `sky: short read` was logged, so a `sky.cpt` read still comes back short on the device. `sky.cpt` allocations and reads are now checked and the name-table parsing is bounded, so a failure ends the BASS run with a log line (`sky.cpt: short read of <part>: X of Y bytes` / `out of memory`) instead of a crash. This does not fix the short read itself; not hardware-verified.

## v0.26.121

- BASS: the new core dump from v0.26.120 shows an assert in `SkyCompact` (`_cptNames` already set) - consistent with the large `sky.cpt` reads into PSRAM returning no data (zeroed buffers; earlier uninitialised ones caused the v0.26.118 PSRAM abort). File reads over 4 KB now go through a 4 KB internal-RAM chunk buffer, and short reads are logged (`sky: short read`). The cause is inferred from the dump, not hardware-verified.

## v0.26.120

- BASS: `sky.cpt` load buffers are now 64-byte aligned, zero-padded PSRAM blocks. v0.26.118 aborted from the PSRAM MSPI error ISR (invalid read address) while the sky task was inside `SkyCompact::SkyCompact`, on a buffer ending exactly at the end of PSRAM. The exact faulting access was not identified, so this is a defensive fix and is **not hardware-verified**.

## v0.26.119

- Filhanteraren laddar nu upp flera valda filer en i taget (kö utan parallella överföringar) för att undvika httpd-/ESP-Hosted-fel vid batch-kopiering. Värdtest uppdaterat; inte verifierat på enheten.

## v0.26.118

- **Beneath a Steel Sky, first slice (experimental).** New component `components/otr_sky`
  (vendored ScummVM `engines/sky` subset, GPL-2+, plus a platform shim) and a Pastimes
  menu card. Reads `sky.dsk`, `sky.dnr`, `sky.cpt` from `/sdcard/otr/bass/` (user-supplied).
  Touch acts as the mouse (tap = left click, hold 500 ms = right click). No audio, intro,
  control panel or save/load yet. **UNVERIFIED on hardware**: CI-compiled only; host test
  covers only the touch mapping. See [docs/SKY_FEASIBILITY.md](docs/SKY_FEASIBILITY.md).

## v0.26.117

- **Removed ESP32-S3 support; the project is ESP32-P4 only (`P4_43`).** Deleted the
  ES3C35P and Waveshare S3_35B profiles, their display/touch/power/RTC drivers
  (`board_power`, `board_display*`, `board_touch_axs15231b`, PCF85063, `otr_i2c`
  implementation), the S3 sdkconfig/partition/dependency-lock files, the SPI bus-lock
  patch, factory touch-capture tooling, S3-only host tests and docs. The build and
  release workflows now produce only the P4_43 firmware.
- **Migration:** existing S3 devices no longer receive updates (the release
  `update.json` lists P4_43 only). Their last release remains usable.
- Verification: host tests only; the firmware compile is checked by CI and no
  hardware verification has been made for this change.
## v0.26.116

### Chips: lösenord för bana

- Banlistan har en ny knapp **Lösenord**: skriv in en banas lösenord för att låsa upp den (och de tidigare) och starta den direkt. Okänt lösenord visar ett meddelande. Versaler/gemener spelar ingen roll.
- Poäng per spelare ingår inte; framsteg sparas fortfarande per nivåset. Värdtestat, inte provat på hårdvara.

## v0.26.115

### Textäventyr (Z-machine) i Fritidsmenyn

- Nytt kort **Textäventyr** under Fritid: välj en spelfil (.z3/.z4/.z5/.z8) från `/sdcard/otr/zcode/`. Rullande textvy, knappar för N/S/E/W/Up/Dn/Look/Inv, Undo, Save/Load (en sparplats per spel i `/otr/zcode/saves/`), Enter och `Skriv` med tangentbord.
- Ordkomplettering, kompassgrafik och bundlade spel är inte med än.
- Inte provat på hårdvara; byggt men ej verifierat på S3/P4.

## v0.26.114

### Z-machine interpreter core (not yet reachable from the UI)

- New component `components/otr_zcode` based on Frotz 2.44 (GPL-2+): runs Z-code story files (.z3/.z5/.z8) as text, with input and output supplied by callbacks. Saves use one fixed slot per story.
- Host test `tests/test_zcode.cpp` runs a story with scripted input twice in a row (Lost Pig was used; it is not bundled because it has no clear redistribution licence).
- No UI yet; this delivery changes no behaviour on the device. Not tested on hardware.

## v0.26.113

- Fix: Chip's Challenge, bana 9: ett block som skjuts på en bomb spränger nu både blocket och bomben i stället för att fastna. Ej enhetsprovad.

## v0.26.112

- Ny: Chip's Challenge har ett fuskläge (knapp i setlistan, gäller bara under sessionen): Chip dör inte av monster, vatten, eld, bomb eller tidsslut. Varje räddad död visas som röd text "Här hade du dött!" och ett ljud. Avsett för banprovning. Ej enhetsprovad.

## v0.26.111

- Fix: Chip's Challenge, bana 9: på tvångsgolv (rullande trottoarer) går Chip nu åt det håll du håller (joystick eller tryck-för-att-gå) vid nästa glidsteg, i stället för att glida förbi. Ej enhetsprovad.

## v0.26.110

- Fix: Chip's Challenge, bana 5: ett monster (t.ex. glidern) som går in på en bomb sprängs nu tillsammans med bomben i stället för att vända. Ej enhetsprovad.

## v0.26.109

- Fix: Chip's Challenge, bana 5 (Lesson 5): eldklot som går ut i vatten släcks nu och försvinner, så de klonade eldbollarna samlas inte längre. Regeln är hämtad från originalets beteende (ej verifierad mot Tile World-källkoden). Ej enhetsprovad.

## v0.26.108

- Fix: Chip's Challenge startade om enheten (panic i "lvgl"-tasken) när ett set öppnades, troligen stackspill från en 8 KB-buffert i framstegsladdningen. Bufferten ligger nu på heapen. Orsaken är utläst ur kod och core dump-uppgifter (task "lvgl", 12 KB stack), inte avkodad med backtrace. Ej enhetsprovad.

## v0.26.107

- Chip's Challenge: framsteg sparas per nivåset (<fil>.dat.progress på SD): upplåsta banor, bästa tid och poäng. Setet startar på högsta upplåsta bana och en banlista (knapp i spelhuvudet) visar upplåsta banor med lösenord och bästa poäng. Poängformeln är förenklad. Inmatning av lösenord och poäng per spelare återstår. Ej enhetsprovad.

## v0.26.106

- Chip's Challenge: av/på för bakgrundsmusiken (knapp i set-listan, sparas i NVS "chips"/"music"). Ej enhetsprovad.

## v0.26.105

- Diagnostik för misslyckad uppdateringsnedladdning på P4: SD-loggningen pausas under uppdateringskontrollen och nedladdningen (SD-kortet delar SDMMC-styrenhet med C6-länken), heap loggas före varje nedladdningsförsök och pausen mellan försöken är 5 s. Orsaken är inte bevisad; ej verifierad på enhet.

## v0.26.104

- Stacks of `power_history`, `battery_adc` and `log_sd` (13 KB) moved to PSRAM (all never exit and do no flash/NVS writes). `log_sse` is left internal because it exits via vTaskDelete. Host-test stubs updated. Unverified on device.

## v0.26.103

- The stacks of two never-exiting background tasks (`kara_web` and `rgb`) now live in PSRAM, freeing internal RAM. lwIP, httpd and the Wi-Fi buffers are unchanged (still internal) so network performance is unaffected. Unverified on device; compare `fwupd: heap` DMA/internal values with v0.26.102.

## v0.26.102

- P4: TLS now uses software AES/SHA so the update check no longer needs internal DMA memory shared with the C6 link (diagnostic; unverified on device).
- Chip's Challenge level-set list (8.6 KB) moved from internal RAM to PSRAM. The update check regressed in v0.26.96, which added it.

## v0.26.101

- Administration: button "Sök uppdatering nu" runs the firmware update check on demand (also with the startup check off) and shows the result (up to date / new version / failed); a new version raises the usual install prompt. Failed startup checks now retry every 30 s (3 tries) instead of giving up for the boot, and heap figures are logged around the manifest request for diagnosing the P4 SDIO and S3 low-RAM failures (cause still unproven).
- Opening Pastimes first shows what the device is busy with ("Vänta… Jag kontrollerar SD-kortet…" during the SD free-space recount, "…uppdatering…" during an update check, else a generic wait) so a stalled panel gives feedback. Not verified on device.

## v0.26.100

- Chips terräng. Is (med hörn) och kraftfält glider Chip tills underlaget tar slut (skridskor/sugstövlar upphäver det); på is är egna steg låsta, på kraftfält går det att styra. Tjuven tar alla stövlar, engångsplattor blir vägg när Chip lämnat dem, grus går att gå på, och ett knuffat block krossar monster. Gles regelåtergivning: hörnens in-/utriktning och tidtagning (ett glidsteg per 2 ticks) är en tolkning, ej provad mot originalet eller på enhet. Värdtestat (test_cc_game, 78 kontroller).

## v0.26.99

- Chips bakgrundsmusik. Lägg originalets CHIP01.MID och CHIP02.MID i setets sounds-mapp; de spelas växelvis (udda/jämna banor) med karaoke-synten och SoundFonten Yamaha_XG_Sound_Set.sf2 från /otr/sf2 (saknas den används karaokemotorns vanliga reservordning). Musiken startar när bankens laddning är klar, loopar och stoppas (bank avlastas) när man lämnar spelet. Saknas MID-filerna blir det tyst. Nytt Karaoke::openWithFont (utan att komma ihåg låten i registret). Värdtestat endast som syntaxkontroll; ej provat på enhet (laddtid och minne med stor XG-bank okända).

## v0.26.98

- Chips äventyr, ljud och BMP-tileset. Ljudeffekter: lägg originalspelets WAV-filer med originalnamn i setets sounds-mapp (<set>/sounds/, för lösa .dat-filer <rot>/sounds/): BLIP2 (chip), CLICK3 (nyckel/stövlar), POP2 (knapp), DOOR, CLICK1 (uttag), HIT3 (stöter emot), BOUNCE (knuffar block), WATER2 (drunknar), EXPLOSON (bomb), TELEPORT, BUMMER (död), BELL (tiden slut), WINLEVEL (klarad bana). Saknas en fil används ett inbyggt ljud (eller /otr/sounds/chip_*.wav). Kopplingen filnamn→händelse är en gissning. Valfritt BMP-tileset: 	iles/tiles.bmp (en bild, 4/8/24/32 bitar, okomprimerad, magenta FF00FF = genomskinlig; ruta = DAT-kod, rad för rad, 16 kolumner som standard) plus valfri 	iles/tileset.txt med size= (ruta i pixlar) och columns=. PNG-rutor har företräde. Layouten är ej provad mot originalets bild. MIDI återstår. Värdtestat (	est_cc_bmp, 	est_cc_game, 	est_audio), ej provat på enhet.

## v0.26.97

- Chips äventyr, etapp 3: monstren rör sig nu (var 0,2 s). Insekt följer vänster vägg, parameci höger, glidare och eldklot går rakt fram och svänger, boll studsar, stridsvagn går rakt (vänder vid blå knapp), tänder jagar Chip, vandrare och klibbe slumpar. Gröna knappar växlar växlingsväggar, röda knappar klonar från kloningsmaskiner, bruna knappar öppnar fällor (Chip och monster sitter fast tills knappen hålls nedtryckt, t.ex. av ett block) och teleportar flyttar Chip och monster. Monster som står i kloningsmaskiner är stilla. Is, kraftfält, tjuv, grus och engångsrutor återstår. Endast värdtestat (spelkärnan), ej provat på enhet.

## v0.26.96
- Chips äventyr: egna detaljerade sprites (Chip i fyra riktningar, monster, nycklar, stövlar, is, kraftfält, knappar, teleport, bomb m.fl.) i stället för enkla färgade rutor; dolda väggar syns inte längre som väggar. Valfritt tileset: lägg 32×32 PNG (max 16 KiB) som `tiles/XX.png` (XX = rutkod i hex, t.ex. `02.png` chip, `6C.png`–`6F.png` Chip N/V/S/Ö, `40.png`–`63.png` monster, `0A.png` block) i setets mapp eller i `/otr/games/chips/tiles/`; filer som saknas använder de inbyggda spritesen.
- Flera nivåset: `/otr/games/chips/` listas i en väljare. En mapp per set (valfri `pack.txt`, första raden eller `name: ...` är namnet; `level.dat` föredras annars första `.dat`) eller lösa `.dat`-filer. Befintlig `level.dat` visas som setet "level". Endast build- och värdtestat (sökning av set), ej provat på enhet.

## v0.26.95

- Chips �ventyr: tickloop (20 tick/s) och tidsgr�ns. Niv�er med tid visar nedr�kning uppe till h�ger p� banan (r�d de sista 15 sekunderna) och f�rloras n�r tiden tar slut; niv�er utan tid p�verkas inte. Endast byggverifierat och v�rdtestat (klockan i spelk�rnan), ej provat p� enhet.

## v0.26.94

- Chips �ventyr: nya kontroller. Samma joystick som i �ventyret ligger nu under banan (tryck eller h�ll f�r att g�, ytterzonen g�r snabbare), och ett tryck p� en ruta p� banan g�r att Chip g�r dit l�ngs kortaste s�kra v�g (undviker v�ggar, block, monster, vatten, eld, bomber och l�sta d�rrar; ritar om v�gen efter varje steg). Ett nytt tryck p� joysticken avbryter. Banan blir n�got mindre f�r att f� plats. Endast byggverifierat och v�rdtestat (v�gplaneringen), ej provat p� enhet.

## v0.26.93

- Chips �ventyr: �tg�rdat att spelbilden inte reagerade p� tryck (sk�rmens st�dning nollst�llde br�det vid f�rsta ritningen). Endast byggverifierat, ej provat p� enhet.

## v0.26.92

- Tidsfördriv: ny post "Chips äventyr" (första versionen av en Chip's Challenge-kompatibel modul). Läser en DAT-nivåfil från `/sdcard/otr/games/chips/level.dat` och spelar första nivån (sedan nästa) i en 9×9-vy; tryck eller håll på skärmen i den riktning Chip ska gå. Stöder väggar, tunna väggar, dörrar och nycklar, stövlar, chips och uttag, block, vatten, eld, bomb, dolda väggar, hint och exit. Ännu inte med tid, monsterrörelse, is, kraftfält, knappar eller sparning; de rutorna ritas som golv. Inga nivåfiler följer med; CCLP-set måste läggas på SD-kortet av användaren. Tidsfördriv-sidan kan nu rullas. Endast byggverifierat och värdtestat (DAT-läsare och spelkärna), ej provat på enhet.

## v0.26.91

- Spelarinställningar: Patiens (sida, kortstil, antal kort) och Färgsortering (märken) sparas nu per spelare. Gäst är standard för alla: en spelare som inte ändrat ett värde ärver gästens, och en ändring som görs som gäst ändrar standarden. En spelares egna val sparas i NVS (namnrymd plprefs). Spelinställningarna visar raden "Gäller: Gäst (standard för alla)" eller "Gäller: <namn>". Det finns ännu ingen knapp för att återgå till standard för en spelare. Byggverifierat, ej provat på enhet.

## v0.26.90

- Spelinställningar öppnade från ett spel (knappen Spelinställningar på startsidan för Sudoku, Patiens och Färgsortering) visar bara det spelets inställningar, och Spara/Avbryt/Tillbaka går tillbaka till spelets startsida i stället för huvudmenyn. Från huvudmenyn visas alla spels inställningar som förut. Byggverifierat, ej provat på enhet.
- Planerat härnäst: spelarinställningar med gäst som standard (egen PR).

## v0.26.89

- Färgsortering: nytt färgmärkesläge "ränder" (av / symboler / ränder). Färg 6-10 ritas med 1 px svarta linjer var 4:e pixel (liggande, stående, diagonalt), färg 1-5 är släta. Symboler finns kvar som alternativ. Byggverifierat, ej provat på enhet.

## v0.26.88

- Färgsortering: två nya nivåer med dimma (dolda lager; bara översta färgen
  syns, resten visas som ?). Gemensam kassa per spelare (intjänade poäng minus
  köp) där en extra tom flaska kan köpas (max 2 per pussel, pris 50 x (nivå+1),
  dubbelt för nummer två). Träningsläge (spelare) ger gratis hjälp men ingen
  poäng. Poängfilen konverteras automatiskt från den gamla; sparat spel från
  v0.26.87 och äldre läses fortfarande. Värdtest för motorn; ej provat på enhet.

## v0.26.87

- Patiens: när alla kort är uppvända erbjuds automatisk lösning av resten
  (dialog en gång per giv; upload-knappen startar den också). Spelet flyttar
  kort till färdighögarna och drar ur högen tills det är klart eller kör fast.
  Räknas inte som hjälp i statistiken. Värdtest för motorn; ej provat på enhet.

## v0.26.86

### Changed

- Colour Sort: palette rebuilt on the Okabe-Ito colour-blind-safe set (light grey kept apart from light blue), and every colour except the first now has its own pattern mark; patterns can be switched off under Game settings > Colour Sort. Game logic and saves are unchanged.
- Only build-verified; the look on the displays has not been checked.

## v0.26.85

### Added

- Solitaire: choose foundation side (left/right) so the hand does not cover the waste.

### Changed

- Solitaire card style, draw count and foundation side moved from the game menu to Settings > Game settings. Saved preferences keep working.
- Only build-verified; not tested on a device.

## v0.26.84

### Added
- Player profiles and statistics for Sudoku, Hitori and Solitaire. Each game asks for a player (guest, new, or one from the shared registry) and has a "Statistics" screen per level: won/played, wins without help, best and average time, best and average moves. Runs where a hint (Sudoku: the solution check) was used count as wins but never as records or in the averages. All levels stay open; guest saves nothing. Shared code: `main/game_stats.h` (host-tested) and `main/game_players.*`; see [docs/PLAYER_STATS.md](docs/PLAYER_STATS.md).
- Solitaire now keeps play time (only while the game screen is open).

### Migration notes
- Saved games are unchanged, but a game restored after a reboot is not credited to any player (the saved game has no player). Stats files: `/sudoku_stats.bin`, `/hitori_stats.bin`, `/solitaire_stats.bin` on FFat.
- Verified by host tests and build only; not tried on a device.

## v0.26.83

### Changed
- Colour Sort: colour palette with better contrast; light green is replaced by light grey and the green is brighter, so yellow, green and the former light green are no longer easy to confuse in strong ambient light.

### Verification
- CI build only; not checked on a device.

## v0.26.82

### Added
- Colour Sort: points per win, level unlocking by points, and players (guest, new, or from the shared player registry). Per-player points are stored in `/ffat/colorsort_scores.bin`; the saved game (NVS) is now version 3 and an older saved game is discarded.
- Colour Sort: a "locked up" prompt (New level / Undo) when an exhaustive search proves the position unwinnable.

### Changed
- Colour Sort: a finished tube may be poured into a receiver of the same colour, so an accidental fill no longer locks the receiver.
- Colour Sort: tube-lock dots are drawn above the tubes and are visible from the start.

### Verification
- Host engine test (`tests/test_colorsort.cpp`) and CI build only; not tested on a device.

## v0.26.81

### Added

- Färgsortering: två nivåer med mottagarrör. Ett rör med färgad topp kan bara tömmas; det tar bara emot toppens färg och först när inget annat ligger kvar i det. Nivå 8 kombinerar mottagare med färg- och rörlås. Byggverifierad och värdtestad; ej provad på enhet.

## v0.26.80

### Added

- Färgsortering: två nya nivåer med låsta rör. Färglås (ramfärg, hänglås, dolt innehåll) öppnas när ett rör i den färgen blivit färdigt; rörlås (vita prickar) öppnas när röret med lika många prickar blivit färdigt. Ett färdigt rör kan inte längre väljas. Sparat spel från tidigare version avvisas (nytt format). Byggverifierad och värdtestad; ej provad på enhet.

## v0.26.79

### Fixed

- Uppdatering över Wi-Fi: om nedladdningen avbryts (svag länk, t.ex. -72 dBm på S3) kopplar enheten upp igen och fortsätter med en Range-förfrågan, upp till 6 gånger, i stället för att avbryta. Tidsgränsen för "ingen data" är 45 s (tidigare 20 s). Framsteg loggas var 512 KB. Byggverifierad; ej provad på enhet.

## v0.26.78

### Added

- Nytt tidsfördriv **Färgsortering**: häll färgerna mellan rören tills varje rör har en färg. Fyra nivåer (4/6/8/10 färger), ångra, ledtråd, sparat spel. Alla givar kontrolleras som lösbara. Se [docs/COLORSORT.md](docs/COLORSORT.md).
- Verifiering: motorn har värdtest (givar, regler, ångra, ledtrådar leder till vinst). UI:t är byggverifierat men inte provat på enhet.

## v0.26.77

### Fixed

- **Update download on ES3C35P:** the v0.26.76 log showed the download aborting at about 24% with `esp-aes: Failed to allocate memory` (hardware AES needs internal DMA buffers for the PSRAM TLS records). ES3C35P now uses software AES for TLS (`CONFIG_MBEDTLS_HARDWARE_AES=n`). Expect a slower but complete download; build-verified only, to be confirmed on the S3 device. P4 is unchanged.
- **Solitaire classic cards:** pips and court figures are now laid out below the corner index, so they no longer overlap it (the index suit was hiding the top pip). Pips are sized to the free area.
- **Solitaire foundations:** fixed order hearts, spades, diamonds, clubs (was spades, hearts, diamonds, clubs). A free choice of order is not implemented.

## v0.26.76

### Added

- **Patiens (Klondike):** new pastime under Fritid with draw 1 or 3, tap-select and finger drag, undo, hint (second press executes), auto-fill to the foundations and a saved game. Classic card faces (pips, J/Q/K figures) are the default; a simple big-rank style can be chosen. See [docs/SOLITAIRE.md](docs/SOLITAIRE.md). Engine host-tested (`tests/test_solitaire.cpp`); the UI is build-verified only and not yet checked on hardware.

## v0.26.75

### Fixed

- **Update check on ES3C35P:** the v0.26.74 log showed 26 KB free internal RAM (largest block 13 KB) after boot, too little for TLS. On ES3C35P mbedTLS now allocates in PSRAM (`CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC`) and the check needs only 12 KB internal RAM (the diagnostics page leaves about 20 KB free, largest block 9 KB). P4 is unchanged. Build-verified only; the TLS handshake with PSRAM buffers must be confirmed on the S3 device.

## v0.26.74

### Fixed

- **Update check on ES3C35P:** the check was silently skipped when less than 70 KB of internal RAM was free, and the S3 log showed no `fwupd` line at all. The threshold is now 52 KB and a skipped attempt logs the free/largest internal RAM. Build-verified only; whether the S3 now finds the update must be confirmed on the device (the log line shows the actual free RAM if it still skips).

## v0.26.73

### Changed

- **Hitori:** duplicate highlighting is no longer automatic; a toggle button shows/hides repeated numbers (off by default). New Hint button: first tap outlines a cell that differs from the solution, a second tap within 5 s (board untouched) fixes it. Host-tested logic only; not verified on hardware.

## v0.26.72

### Changed

- **Board hold swapped:** the owner mixed up the two ESP32-S3 boards. **S3_35B is now on hold** (removed from the CI build matrix and from releases; source and host tests kept) and **ES3C35P is built and released again**. Release boards are now ES3C35P and P4_43; the startup update check offers images for those two. Boards on hold: S3_35B.
- Compatibility: an installed S3_35B firmware (v0.26.69-0.26.71 releases/CI builds) will not find an update asset for its board (`S3_35B` entry absent in `update.json`) and stays on its current version.

## v0.26.71

### Fixed

- Update check: GitHub answers the manifest and asset URLs with HTTP 302 and the client did not follow it ("no manifest (HTTP 302)"). Redirects are now followed manually (max 5). Verified by build only; the install path is untested on hardware until a release newer than the running firmware is published.

## v0.26.70

- Added **Hitori** to Pastimes: generated 5x5, 7x7 and 9x9 puzzles with a unique solution,
  shade/circle/open marks, undo, checking, pause and a saved game (docs/HITORI.md).
- Host test 	ests/test_hitori.cpp runs in CI. Not yet verified on hardware.
- Also the first version a device on v0.26.69 can offer through the startup update check,
  once this release is published.

## v0.26.69

- **Releases:** the release workflow now builds **S3_35B and P4_43** and creates one draft release with both boards' assets plus `update.json` (version, SHA and per-board OTA URL/size/SHA256). `tools/firmware_release.py` is multi-board (chip-id and profile checks, merged manifests/checksums); host tests cover both boards.
- **Automatic update check:** after Wi-Fi connects the device reads `update.json` from the latest published release and, if a newer version exists for its board, asks before installing (streamed through `MyOta`, restart afterwards). New Settings switch *Check for updates at startup* (NVS `fw_chk`, default on). Adds the TLS certificate bundle (`CONFIG_MBEDTLS_CERTIFICATE_BUNDLE`). Needs a published release containing `update.json`; not hardware verified, and the HTTPS/bundle configuration is only validated by CI and a real device.
- **Keyboard:** the on-screen QWERTY keyboard is capped to a sensible key height and bottom-aligned instead of stretching over the full screen (Supernova search on P4). Not hardware verified.
- **Supernova:** Back is the first control in the header (top left) and the web-remote button follows it; the title moves right.
- **ES3C35P on hold:** removed from the CI build matrix (touch not satisfactory); source retained. Host tests now run in the S3_35B job.
## v0.26.68

- Sudoku variants: **X** (diagonals), **Hyper** (four extra 3×3 regions) and **Anti-Knight** (no repeated digit a knight move apart), selected with a Variant button on the Sudoku list. Each has four difficulties, 100 bundled puzzles per level (+98 KB flash) and SD banks under `otr/sudoku/{x,hyper,antiknight}/`. Variant progress is stored in a new NVS blob `prog`; existing saves and classic progress are unchanged. `tools/generate_sudoku_variants.py` generates the banks (own puzzles, unique solutions). Host tests verify uniqueness of every bundled variant puzzle; the on-device UI is not hardware verified.

## v0.26.67

- Sing in the browser: the source list now starts with **All songs**, and a sort selector (Artist, Title, Year, Random) replaces the Shuffle checkbox, as on the device. Start plays the shown selection in that order; Random shuffles it. Playlists keep their own order unless Random is chosen. Not hardware verified.

## v0.26.66

- Sing in the browser: the source dropdown now also controls **Pick a song**: choosing a playlist, folder, genre, language or decade lists exactly those songs (search works within them), and Start plays that selection. Not hardware verified.

## v0.26.65

- Supernova web: the playlist manager (/supernova) works again; a damaged line in the playlist rendering was a syntax error that stopped the whole page script (introduced with Sing in the browser).
- Sing in the browser (/supernova/play): the source dropdown now also lists filters (folder, genre, language, decade) next to the playlists and all songs, like Filter on the device. New **Party mode**: full screen without lyrics text, playing with vocals (not instrumental). The songs API accepts `kind`/`value` and `facets=1`.
- Supernova device: the filter sheet listed the Folder section twice; fixed. Not hardware verified.

## v0.26.64

- Supernova: going back to the song list after playing a song no longer starts a new library scan (once per boot; the Rescan button still forces one). Folders without playable media (e.g. the SingStar parent folders) are remembered per boot with their folder time, so they are not re-read, and they no longer make every scan report a change and rewrite the cache. Not hardware verified.

## v0.26.63

- Supernova: the new filter section is labelled **Folder** (Mapp) instead of Collection, so it can also be used to pick one specific folder. Not hardware verified.

## v0.26.62

- Supernova: new **Collection** filter (Samling) in the filter sheet. Songs found in sub-folders (e.g. `SingStar '80s>Wham - ...`) are grouped by their parent folder, so one tap lists only that collection. Derived from the folder name, so no re-scan or index change is needed. Not hardware verified.

## v0.26.61

- SD fast free-space recount: if the 64 KB internal DMA buffer cannot be allocated (seen on a v0.26.60 boot: 'failed after 0 ms' three times), it now retries with smaller chunks and logs the largest free DMA block. Not hardware verified.

## v0.26.60

- Supernova scan: re-scans no longer open cached song folders with an unchanged folder time to look for sub-folders, which took ~190 s for 1173 folders. A forced recount still lists everything. The v0.26.58 log shows the SingStar sub-folders were found all along (359 song folders under 16 parents). Not hardware verified.

## v0.26.59

- Diagnostics page: fixes a script error from v0.26.58 (the playback-busy branch used undefined `live-dot`/`live-text` instead of `getElementById` lookups), which stopped the page from showing any values. Not hardware verified.

## v0.26.58

- Supernova scan: crash fix. The v0.26.56 core dump shows scanTask -> findMedia -> vfs_fat_open crashing after the SD card was unmounted and remounted during recovery. The scan now takes an SD transfer around each folder read (refused while the card is unmounted or recovering), waits up to 60 s for recovery and otherwise aborts without replacing the library. Not hardware verified.
- Diagnostics page (/api/info?diag=1): while an SD transfer such as Supernova playback is open, the endpoint answers {"busy":true} and the page stops refreshing everything except the live log text. The v0.26.56 log showed internal heap and DMA memory dropping to ~36 KB and ~2 KB during playback with the page open, followed by SD DMA failures. Not hardware verified.

## v0.26.57

- Supernova scan diagnostics: logs `cannot open '<path>'` when a sub-folder listing fails and the sub-folder count of every `SingStar*` folder. In the v0.26.56 log the scan found 1173 folders (16 SingStar parents skipped, 1157 songs) and no SingStar song folders, so the cause is still unknown. Not hardware verified.

## v0.26.56

- Supernova (P4): Wi-Fi is no longer stopped during playback. In the v0.26.53 log the radio was restarted when playback ended, but every ESP-Hosted RPC then failed (`tx_bytes failed`, scan hung, settings scan crashed) until reboot. Whether the earlier stutter returns is unconfirmed; `kSuspendWifi` in `supernova_player.cpp` re-enables the old behaviour. Not hardware verified.
- Supernova scan: sub-folders are now searched three levels deep (`Parent>Child>Song`), so collections such as SingStar with one folder per song are found. Not hardware verified.
- Supernova scan: the folder list is kept in one PSRAM pool instead of ~1200 small `std::string` entries, which all landed in internal RAM. In the v0.26.53 log the internal heap fell to ~36 KB during a scan, followed by SD DMA allocation failures (`allocate_dma_buf: not enough mem`), Wi-Fi RPC timeouts, `scan task failed to start` and a hung UI. Not hardware verified.

## v0.26.55

- Supernova scan: the folder listing no longer calls stat per folder (each call walked the parent directory, quadratic over 1000+ folders). It reads folder times straight from the FAT directory records, shows progress while listing (the counter used to stay at 0/0) and logs `listed N folders in X ms`. Folder times are converted like the VFS does, but if they differ on your card the first scan after this update re-reads all folders once. Not hardware verified.

## v0.26.54

- Supernova: the library scan now pauses while a song or web stream is playing (it competed for SD bandwidth and internal RAM, making video stutter ~5 fps). v0.26.53 playback showed a stable internal heap (~50 KB free, min 41 KB), and its core dump crashed in closedir inside the scan task when leaving the player. Not hardware verified; the crash cause is not fully confirmed.
- Supernova: pressing Recount while a scan was already running did nothing; it is now queued and runs as a full rescan when the current scan ends.

## v0.26.53

- Diagnostic build: Supernova playback logs free internal heap (`heap before start/players ready/playing/tick`, every 5 s while playing). Core dumps from v0.26.52 (decoded from `/api/diag/coredump`) show two crashes with internal memory exhausted: one in the GMF sample-rate converter when starting a song, and one as `assert` in `lock_init_generic` under `fopen` in the SD log writer after web playback. Cause of the memory use is not yet identified; no fix in this build. Not hardware tested.

## v0.26.52

- Entering Supernova no longer freezes the UI: the library scan held the SD lock around the whole folder walk (all 814 folders and their sub-folders, with a `stat` on every file), so the UI and web server waited for many seconds. The walk now takes the lock per directory entry and skips `stat` for plain files. Not hardware tested.
- New `GET /api/diag/coredump` (admin PIN if set) downloads the stored ELF core dump, so a crash can be decoded without USB (`idf.py coredump-info --core otr-coredump.elf` with the build's ELF). The scan checkpoint log now includes free internal heap. Owner log from v0.26.51 showed `sdmmc_cmd: allocate_dma_buf: not enough mem` right before a panic during a scan; the cause is not yet identified.

## v0.26.51

- Fixes the cause of the very slow first library scan and the unreachable web page: when the fast free-space count failed (probably contention with the scan), the fallback was FatFs' own sector-by-sector count, which holds the SD volume lock for minutes (1549 s seen) and stalls the scan, web server and SD log. The fallback is removed; the fast count is retried up to 6 times (30 s apart) and the FSInfo value is kept if it never succeeds (a warning is logged). Not hardware tested.

## v0.26.50

- Web handlers for Supernova (frames, audio, video, lyrics, playlists) wait at most 3 s for the SD card and then answer `503 SD card busy`, instead of blocking the whole HTTP server behind a long library scan. New `BoardSd::tryLock`/`TryGuard`.
- The library scan saves a checkpoint of the index every 100 newly scanned folders, so a reboot during a long first scan does not start from zero. The index is built in RAM and written to the SD card only at these checkpoints and at the end. Not hardware tested.

## v0.26.49

- Diagnostics: the library scan logs a warning for any folder that takes over 1 s (`slow folder '...': findMedia N ms, tags N ms`) to find why a first scan of 1173 folders took ~10 s per folder. Not hardware tested.

## v0.26.48

- Supernova library scan is gentler: lower task priority and a 10 ms pause after every folder, so the web server and UI are not starved during a large first scan (web was unreachable at 844/1173 folders). Not hardware tested; the scan itself may take longer.

## v0.26.47

- Free-space recount: reads are retried up to 3 times, and the log says whether the fast path succeeded (`fast recount ok after N ms`) or why it fell back to FatFs (72 s was logged in v0.26.45 on a fuller card). Not hardware tested.

## v0.26.46

- Supernova library scan also finds songs one level down in sub-folders (e.g. a collection folder holding song folders). They are indexed as `Parent>Child` (`>` cannot occur in FAT names) and mapped back to `/` in `folderPath`. Folders without media are skipped. Not hardware tested.

## v0.26.45

- Fix the logged free-space recount time: the timer started after the fast count, so v0.26.44 logged ~0 ms. It now covers the whole recount. Not hardware tested.

## v0.26.44

- Free-space recount is much faster: the FAT32 table is read in 64 KB chunks and free clusters are counted directly instead of FatFs's sector-by-sector `f_getfree` (77 s measured on the 119 GB card in v0.26.43). Falls back to `f_getfree` if the card isn't FAT32/512-byte sectors or a read fails. The log still shows `free space recounted in N ms`. Not hardware tested.

## v0.26.43

- SD free-space recount (v0.26.42) moved out of the boot path: it took ~43 s on a 119 GB card and delayed the whole start (boot done in 50 s). It now runs once in a background task 20 s after the mount. FatFs locks the volume while counting, so SD access (e.g. starting a song right after boot) can wait until it finishes; the log shows `free space recounted in N ms`. Until then the previous (possibly stale) value is shown. Not hardware tested.

## v0.26.42

- SD card free space: after mounting, the FAT free-cluster count is recounted instead of trusting the FAT32 FSInfo value, which can be stale on cards filled from a PC (showed 118 GB free with ~12 GB used). The recount adds some time to mounting a large card. Not hardware tested.

## v0.26.41

- Supernova: when the audio is the video's own (AVI audio, or #MP3:video.mp4), a positive `#VIDEOGAP` now skips that much intro on web and device (audio and video seek to `START + VIDEOGAP`, lyrics count from there) instead of offsetting the video against its own audio. A separate audio file keeps the USDX meaning (video runs ahead of the audio). The web player serves a `.mp4` audio file as `audio/mp4`; `/api/supernova/media` adds `shared`. Not hardware tested.

## v0.26.40

- Supernova device player: `#START` and `#VIDEOGAP` are now applied. With a separate mp3 the audio seeks to `START` and the video to `START + VIDEOGAP` (also after +/-5 s seeks), so long video intros are skipped. Negative `VIDEOGAP` is clamped to 0 on the device; `END` is not used by the device. Not hardware tested.
- Supernova web player: the AVI frame fallback now honours `VIDEOGAP`, and a negative `VIDEOGAP` holds the MP4 at its first frame until the audio reaches it.

## v0.26.39

- Supernova lyrics parser (`supernova_lyrics.cpp`): reads more UltraStar tags - `START`, `END`, `VIDEOGAP`, `PREVIEWSTART`, `AUDIO`/`MP3`, `INSTRUMENTAL`, `VOCALS`, `COVER`, `BACKGROUND`, `GENRE`, `LANGUAGE`, `YEAR`, `EDITION`, `TAGS`, `CREATOR`, `P1`/`P2`. Fixes: BPM-change lines (`B beat bpm`) no longer reject the song, duets (`P1`/`P2` lines) are separated per singer instead of merged, and relative-mode phrase lines use the second number as the next offset (as USDX does). `#VIDEO` stays unused.
- `/api/supernova/lyrics` adds `start`, `end`, `vgap`, `p1`/`p2` and a per-phrase singer `p`.
- Browser player: seeks to `#START`, stops at `#END`, offsets the original MP4 by `#VIDEOGAP`, colours duet lines per singer, keeps the screen blank during a long intro/break and only counts in over the last 5 s (it previously showed the next line and spread the dots over the whole intro), and prebuffers 8 s of video (max 15 s) before the audio starts. The device player does not use START/END/VIDEOGAP yet. Host tested only; not hardware verified.

- Tools: `supernova_convert.ps1 -WebMp4`/`-Mp4Only` write the web MP4 with AAC audio (self-contained). The web player still uses the mp3/AVI audio as clock; using the MP4's own audio is not implemented yet.

## v0.26.38

- ESP32-P4: larger lwIP TCP buffers (send buffer and receive window 32 kB, bigger TCP/tcpip mailboxes, SACK) in `sdkconfig.defaults.esp32p4` to raise WiFi throughput for Supernova web playback (v0.26.37 diagnostics showed ~2-3 Mbit/s send speed with SD reads at ~23 Mbit/s). Takes effect only in a fresh build (CI artifact or after deleting `sdkconfig`). Compare with the `D` overlay; not hardware verified.

## v0.26.37

- Supernova browser player: diagnostics for the start-up stutter. Press D in the player (or open `/supernova/play?diag`) to overlay time to metadata/canplay/first frame, waiting/stalled/rebuffer counts, dropped frames and per-request TTFB/throughput from the browser, plus the device's own counters from the new `GET /api/supernova/diag` (per route: SD read vs. WiFi send time avg/max, kB served, failures; RSSI, channel, WiFi uptime, SD clock). Measurement only, no playback behavior change. Not hardware verified.

## v0.26.36

- Supernova browser player: with MP4 video the audio waits until about 4 s of video is buffered (max 10 s) and pauses again to rebuffer if the video stalls, instead of stuttering at the start. Not tested on hardware.

## v0.26.35

- Supernova browser player: when the song folder has the original .mp4, the browser plays it (muted, following the audio clock so lyrics stay in sync) instead of the AVI frames, giving smooth, full-quality video; otherwise it falls back to the AVI frames. New route `GET /api/supernova/video` (range requests); `/api/supernova/media` reports `mp4`. Local playback on the device always uses the AVI. Not tested on hardware.

## v0.26.34

- Supernova browser player: the picture keeps its aspect ratio in full screen and in the page (4:3 videos were stretched wide). Not tested on hardware.

## v0.26.33

- Supernova on ESP32-P4: the device is a remote control for the browser player.
  A new "Web player" screen (WiFi button in the song browser header) shows the
  song playing in the browser with a position bar (no video) and offers
  pause/resume, stop, next, random all, a playlist (with a shuffle toggle) and
  choosing a specific song. The browser page reports its state about once a
  second (`POST /api/supernova/web/state`) and receives the queued commands in
  the reply, so `/supernova/play` must be open and clicked once (browser
  autoplay rules). Not tested on hardware.

## v0.26.32

- Supernova browser player (`/supernova/play`): "Play automatically" runs a
  playlist (optionally shuffled) or random songs from the whole library; the
  next song starts when one ends. Pause/resume, stop and next buttons sit on
  the picture so they also work in full screen (keys: space, N, S). Songs that
  fail to load are skipped. The device is not yet a remote for the browser
  player. Not tested on hardware.

## v0.26.31

- ESP32-P4 USB-C audio: hub support enabled (`CONFIG_USB_HOST_HUBS_SUPPORTED`,
  multi-level), so USB sound cards behind a powered hub/dock are enumerated.
  Several speakers can be listed; `GET /api/usbaudio?select=N` picks one
  (`select=-1` = internal speaker, PIN required when set). The choice is saved
  in NVS and matched by VID:PID:interface; without a choice the first device is
  used. Not verified on hardware.

## v0.26.30

- ESP32-P4: first test of USB-C headphones/speakers. The USB host port runs a
  UAC 1.0 driver (`espressif/usb_host_uac`); all mixer audio (games,
  karaoke, Supernova) is resampled to 44.1/48 kHz stereo and sent to the
  headset while the internal speaker is muted. `GET /api/usbaudio` shows the
  state. Mixer audio is still 22.05 kHz mono. Not verified on hardware: VBUS
  power on the port, enumeration and sound quality. New dependency, so the P4
  lock file changes.

## v0.26.29

- Supernova: new page `/supernova/play` plays a song in the browser so several
  people can sing along. The device serves the audio (MP3, with Range
  requests), the lyrics as JSON and the video as single JPEG frames taken from
  the converted MJPEG AVI; the page keeps picture and highlighted lyrics in
  step with the audio clock. Without-vocals variant and full screen are
  supported; songs without an AVI give audio and lyrics only. Web lyrics do
  not apply the sync offsets stored on the device.
- New routes `/api/supernova/media`, `/frame`, `/audio`, `/lyrics`; URI reserve
  raised. Not verified on hardware; the video may stutter with several viewers.
- Not changed: the remote panel on `/supernova` still needs a usability pass.

## v0.26.28

- Supernova: the web page `/supernova` now has a remote control. It shows the
  current song, the current and next lyric line and the position, and offers
  play (▶ next to a song, optionally without vocals), pause/resume, ±10 s seek,
  stop and volume. Songs can only be started while the Supernova song list is
  open on the device. The page polls `/api/supernova/now` once a second and sends
  commands to `/api/supernova/control`; there is no video or audio in the browser.
- Verified by CI build and the host test `tests/test_supernova_live.cpp` only;
  not yet tested on hardware.

## v0.26.27

- Supernova (P4): the lyrics box now uses the full video area width instead of being limited to
  the video width, so narrow (e.g. 1:1) videos get full-width lyrics over the black side bars.
- Supernova (P4): Sync mode has `<5s`, play/pause and `5s>` buttons for jumping within the song
  (`esp_player_seek`); Reset and Bad-sync are now icon buttons to make room.
- Automated checks only (CI builds); not verified on hardware. Seek behavior (audio/video
  alignment after a jump, blocking time) in particular is untested.

## v0.26.26

- Supernova (P4): new web page `/supernova` (linked from the home page) with a searchable,
  sortable song list and a playlist editor (create, rename, delete, add, remove, reorder).
  Playlists are stored in `/sdcard/otr/supernova/supernova.pl` (folder names; songs missing
  from the library are kept and flagged).
- Supernova (P4): the on-device Filter sheet lists the playlists; picking one shows its songs
  in playlist order. Web edits appear on the device after the next filter change or rescan.
- Automated checks only (host playlist model test, CI builds); not verified on hardware.
  The web remote/player and USDX `.upl` import/export are still open.

## v0.26.25

- Supernova (P4): the header buttons use a dark style so they no longer glare over the video.
- Supernova (P4): new **Sync** mode in the player header. Nudge the lyrics −5/−1/−0.1 s or
  +0.1/+1/+5 s; the change applies from the current position onwards, so drift that starts
  mid-song is fixed without touching the beginning. Corrections and a "bad sync" mark are stored per
  song folder in `supernova.sync` (written when the player closes); marked songs show `(!)` in the
  list. Not hardware-verified.

## v0.26.24

- Supernova (P4): typographic apostrophes, quotes and dashes in artist/title
  (e.g. `Nobody’s Home`) are shown as ASCII in the song list instead of a box.
  Existing indexes are fixed on load; no rescan is needed.

## v0.26.23

- Supernova (P4): when file names have no `[Kar]`/`[Voc]` marker, the `.txt`
  tags `#AUDIO` (or `#MP3`), `#INSTRUMENTAL` and `#VOCALS` of UltraStar format
  1.1.0 name the audio files (same folder only). Name patterns still win.
  Not yet run on hardware; host test covers the tag parsing.

## v0.26.22

- Supernova (P4): player gets a narrow master-volume slider at the right
  edge (saved like the MIDI karaoke master volume), a 3 px progress bar at the
  bottom (length from `esp_player_get_duration`, falling back to the last
  lyric phrase) and countdown dots in pauses of 3 s or more (same rules as the
  MIDI karaoke, drawn into the lyrics overlay). The video area shrinks by the
  rail and bar. Not yet run on hardware; host test covers the dot logic.

## v0.26.21

- Supernova (P4): fixed the vocals chooser leaving its modal backdrop behind,
  which blocked the player controls (back, text size, placement, pause).
  Not yet run on hardware.

## v0.26.20

- Supernova (P4): song folders with several audio files (converted SingStar:
  `Name.mp3` full mix, `Name [Kar].mp3` instrumental, `Name [Voc].mp3` vocals
  only) now ask "With vocals / Without vocals" before playback. `[Voc]` is used
  only when no plain file exists. Not yet run on hardware; the `#INSTRUMENTAL`
  / `#VOCALS` tags of UltraStar format 1.1.0 are not read yet (file names only).

## v0.26.19

- Supernova (P4): song library for large collections. The song list is now
  backed by an index (`/sdcard/otr/supernova/supernova.idx`, up to 2000 songs)
  built on the device in the background: new or changed folders are read, the
  rest is reused, so reopening Supernova is fast. The list has search (artist
  and title), sort (artist/title/year), filter (genre/language/decade from the
  `#GENRE`, `#LANGUAGE` and `#YEAR` tags), A-Ö jump and pages, and a Rescan
  button. Delete `supernova.idx` or press Rescan after editing files in place.
  Playlists and the web editor/remote are still planned.
  Verification: host test `tests/test_supernova_index.cpp`; not yet run on
  hardware.

## v0.26.18

- Supernova (P4): the on-device MP4 -> AVI converter (v0.26.14-v0.26.17) is
  removed again. The owner's MP4 files were not H.264 (downloaded with yt-dlp,
  which prefers VP9/AV1), which the P4 cannot decode in software, so the
  converter could not be used. Playback of AVI (MJPEG) is unchanged; convert
  other formats on a PC (`tools/konvert_mjpeg.bat`) or download H.264 (avc1).
  The esp_muxer dependency and the encoder/muxer sdkconfig defaults are gone.

## v0.26.17

- Supernova (P4): diagnostic. The MP4 converter now reports the video format
  code and size when the MP4 reader does not identify the video as H.264
  (owner log: "Video is not H.264"). Unverified on hardware.

## v0.26.16

- Supernova (P4): the "MP4 -> AVI" button now opens a list where one song can be
  chosen for conversion, or all MP4-only songs at once. Unverified on hardware.

## v0.26.15

- Supernova (P4): MP4 conversion fix attempt after the owner's log showed
  `H264_DEC.SW: failed to activate param sets` for every sample after the first
  song. SPS/PPS are now inserted before every IDR sample lacking them, the avcC
  NAL length size is honoured, the decoder gives up after 60 consecutive errors
  instead of looping, and the first bytes of the codec config/sample are logged
  (`sn_conv`). Unverified on hardware.

## v0.26.14

- Supernova (P4): new "MP4 -> AVI" button in the song list converts every song
  that only has an MP4 to `video.avi` on the device (H.264 software decode,
  hardware MJPEG encode at 15 fps, max 800x480, quality 75). The original AAC/MP3
  audio is copied into the AVI without re-encoding. Wi-Fi is paused and the
  conversion can be cancelled; the result is written as `video.avi.tmp` and
  renamed when complete. New dependency `espressif/esp_muxer` (already pulled in
  by esp_player) and encoder/muxer sdkconfig defaults.
- Unverified on hardware: conversion speed, H.264 profile support and whether
  the player's AVI reader plays AAC audio inside AVI. MP3 audio is expected to work.

## v0.26.13

- Supernova (P4): right-edge crop raised from 6 to 16 px (bottom stays 6 px)
  after the owner reported the 6 px crop removed about half of the noise.
  Not hardware-verified.

## v0.26.12

- Supernova (P4): the right and bottom 6 px of the scaled video are no longer
  blitted, hiding the noise pixels seen along those edges with AVI. The cause
  of the noise is not identified; this is a crop workaround. Not hardware-verified.

## v0.26.11

- Supernova (P4): the video now uses the whole screen below a thin header.
  Lyrics float over the picture: current line (sung syllables in gold) and a
  smaller next line, centred on a translucent grey band. They are rendered with
  LVGL off-screen (`CONFIG_LV_USE_SNAPSHOT`) and alpha-blended by the player into
  the video canvas before the PPA rotation, so LVGL still never draws over the
  video.
- Header buttons choose text size (S/M/L) and position (top/middle/bottom);
  both persist in NVS namespace `supernova`.
- The overlay is only refreshed when a frame is rendered, so it does not update
  while paused.
- Not built or verified on hardware: colour order, blend cost/frame rate and the
  cache handling of the overlay are untested.

## v0.26.10

- Supernova (P4): the current lyric line stays in place and sung syllables turn
  gold over it as their timestamps are reached, instead of showing only the
  current syllable. Long lines step down to a smaller font to fit.
- Lyric clock now subtracts the audio still queued in the PCM ring (decoder time
  ran up to ~370 ms ahead of what is heard, assuming mono at 22.05 kHz) and the
  UI updates every 33 ms instead of 100 ms.
- Smaller opaque header (button height + 8 px) and lyrics panel (80 px) give the
  video a larger area. The picture still cannot fill the whole screen because
  LVGL cannot draw over the PPA direct framebuffer.
- Not built or verified on hardware; ring latency and mono assumption are
  unconfirmed. v0.26.9 changes (Wi-Fi suspended during playback, audio underrun
  counters) remain.

## v0.26.9

- Supernova (P4): Wi-Fi is suspended while a song plays and restored on stop, to
  test whether C6 SDIO traffic shares the SDMMC host with the card and causes
  the stutter the owner saw in v0.26.8 (picture and sound together; frame rate
  15.4 fps, blit max 4.2 ms, max gap 70 ms in the log). The 5 s video log now
  also reports audio ring underruns and minimum fill. Not built or verified on
  hardware. If playback is smooth, the cause is radio/SD contention; if not,
  the new counters show whether SD reads starve the audio ring.

## v0.26.8

- Supernova (P4): video now bypasses LVGL. Decoded frames are rotated by the PPA
  straight into the DPI framebuffer (no LVGL mutex, image copy or software
  rotation), to free CPU for later microphone scoring. The video is letterboxed
  between an opaque header and an opaque lyrics panel; the pause button moved
  into the header. `tools\konvert_mjpeg.bat` now makes 15 fps, `-q:v 10` files.
  Not built or verified on hardware: PPA rotation direction/colour order and
  tearing with the single framebuffer are unconfirmed.

## v0.26.7

- Add **Supernova**, an ESP32-P4-only UltraStar-inspired test player. It scans
  `/otr/supernova/<Artist - Title>/` for MP4 video and UltraStar v1 TXT lyrics,
  with optional separate MP3 audio; without an MP3 it uses audio embedded in
  the MP4. Timed lyrics are presented over the video. This first step does not
  score microphone input. The P4 partition table now has 7 MiB OTA slots and
  17.875 MiB FFat; existing P4 devices need a one-time full USB flash.
  Firmware build and device playback verification are pending.

## v0.26.6

- Slim the visible Arcade side rails to one quarter of their former width,
  while preserving the original full-width touch hit zones. Expand the
  playfield to use the reclaimed space.

## v0.26.5

- Replace direct-on-ship Arcade steering with two separate thumb strips:
  left selects target height, right commands horizontal speed (up moves
  right, down moves left, central 20% zone stops). Acceleration and braking
  are gradual; the ship glides toward its selected height without jumping.
  Course scrolling stays constant and automatic fire remains enabled.
- Add opt-in cached two-contact input for all three touch drivers, preserving
  the normal menu pointer path and S3_35B's shared touch/power sampler.
  Stale/failed input releases the throttle; sleep/wake input guards apply
  to game contacts too. Two-finger hardware verification is pending.

## v0.26.4

- Add an **Arcade** main-menu category and the first playable control-test
  course: a side-scrolling space-flight lane with direct finger-follow
  steering, auto-fire, moving gates, target-hit/impact counters and reset.
  Uses original simple shapes and no tilt sensor. Hardware touch evaluation
  is pending; this is a steering prototype, not a finished arcade game.

## v0.26.3

- Correct karaoke diagnostics: the old `underruns` counter is now labelled
  `late-runs`. It counts runs of 12 same-tick I2S writes, not confirmed audio
  dropouts. Add `DMA-q-overflows`, measured by the driver's TX refill-queue
  overflow callback; this is also not a direct count of audible dropouts.
- Timing counters no longer stop karaoke. The existing stop at >=100 %
  average render load over a 5 s period remains. Owner S3 logs from v0.26.2
  still triggered the old rule at 91/87 % load and +5/+7 late runs.
- Web diagnostics show both counters. The JSON `underruns` field and the
  power-history CSV `audio_underruns` column remain legacy names for late
  runs for compatibility. Owner verified on S3 that instrument changes work
  in v0.26.3; they had previously stuck at "loading SoundFont" in v0.26.2.
  Hardware verification of the new counters is pending.

## v0.26.2

- Karaoke overload guard: a single 5 s period with 5–14 late mixer blocks no
  longer stops playback; it takes two such periods in a row, or ≥15 late
  blocks or ≥100 % average render load in one period. Owner S3 test (v0.26.1,
  4 MB SoundFont, 48 voices) was stopped at +7 late blocks with no audible
  dropout. The earlier watchdog case (v0.23.18) still stops.

## v0.26.1

- Per-song karaoke settings in `.kcfg` sidecar files: relative melody/vocal
  track volume and per-channel instrument remapping with audition through the
  selected SoundFont. Changing an instrument re-prepares the song's samples.
- Reverb/chorus delay lines (~28 kB) only use internal RAM when there is ample
  headroom; on the S3 they move to PSRAM. Owner-reported on S3: free internal
  RAM during playback rose from ~17 kB (min 204 bytes, SD DMA failures) to
  ~47 kB (min ~16 kB).
- New voice option 48. The S3 voice cap drops from 96 to 48 (options 32/48)
  after owner-reported overload stops at 64 voices with a 4 MB SoundFont.

## v0.26.0

- Karaoke settings sheet gets global reverb and chorus controls (on/off and
  level in steps of 10), applied live and saved to NVS. They are not per song.
- The 5 s karaoke diagnostic log line now also reports reverb/chorus state,
  free internal RAM (current and minimum) and free PSRAM. Changing an effect
  logs an `effects:` line and starts a new load window so CPU load before and
  after can be compared. Not yet measured on hardware.

## v0.25.19

- AXS15231B single-point reports that do not end in six 0xFF bytes (shifted or
  merged reads) are dropped without changing press state or cancelling the tap.
  This removes bogus y=0 positions seen at release.

## v0.25.18

- The full-screen touch test uses approximately 32x32 pixel cells and tests
  the outer three rows and columns first, including all corners. Its targets
  and result grid use the actual screen dimensions in either orientation.
- Touch CSV records the selected text size and screen zoom for each attempt
  and uptime timestamps for correlation. On S3 3.5B, test passes capture up to
  8192 recent raw I2C reads in PSRAM, including idle reads and transport errors.
  Saving results appends the raw capture as CSV comments and reports overwritten
  reads; capture pauses between passes. This does not change touch filtering.

## v0.25.17

- Adds an isolated touch diagnostic from the Sudoku menu with separate 9x9 and
  number-key target passes, highlighted whole-cell targets, tap undo, discard/retry
  prompts for wrong targets, and an on-screen per-target heatmap. Explicit
  export writes raw CSV samples and board/profile metadata to the SD card.
- Done and the test's Back button open results immediately, keeping partial
  samples available for export without completing all 81 cells or 9 keys.
- A circle/cross pointer and movement trail show registered touch coordinates
  while pressed and for 300 ms after release. CSV includes maximum displacement
  from the initial press and duration; the cell centre is only a reference,
  not a precision target. Dead-zone simulation and edge coverage use measured
  release positions, matching Sudoku's click handling.
- No touch records a manually reported unregistered attempt for the current
  target without advancing it or inventing coordinates. Results separate these
  reports from registered taps, CSV marks them as unregistered with blank touch
  fields, and undo/discard also applies to these reports.
- Results overlay actual release positions as a point cloud on the target
  grid, with brightening overlaps across repeated passes in the same RAM
  session. Registered misses/cancellations are red; manually unregistered
  attempts have no invented point. Number-key coordinates are mapped from
  the real 5x3 input layout into the result's 3x3 digit layout.
- Adds a separate full-screen rectangular 9x9 test covering all pixel coordinates
  including screen edges and corners, without a header or fixed controls.
  Holding in the centre third opens Continue/No touch/Undo/Done/Discard;
  this menu gesture is not recorded as a sample. CSV uses a separate screen
  mode, and its measurements are excluded from Sudoku dead-zone analysis.
- Allocate touch sample buffers lazily in 8-bit PSRAM instead of reserving
  their full capacity in internal DRAM at boot, preserving internal heap for
  Wi-Fi and other drivers. Report a visible error if PSRAM allocation fails.
- Simulates Sudoku dead zones 0-8 px against the raw board samples and reports
  correct/rejected/misassigned counts. A candidate is shown only with at least
  81 samples, 20 edge samples, zero misassignments and at least 90% accepted.
  Samples remain in RAM; no compensation or normal Sudoku progress is changed.
- Automated math and all-board firmware checks are required; physical 3.5-inch
  suitability and touch accuracy still require owner testing.

## v0.25.15

- Adds cancellation for browser file/folder upload batches: stop scheduling,
  abort active requests, preserve already completed files and explicitly
  report unconfirmed in-flight outcomes. Temporary upload files retain the
  existing cleanup/original-preservation rules.
- Adds cancellable background directory deletion, with admin-protected
  start/status/cancel routes and per-entry cancellation checks. Already
  deleted entries cannot be restored; partial results are reported explicitly.
  Active deletion blocks formatting, flash repair and controlled restart.
- File-manager failures and partial/cancelled batch results remain in an
  acknowledgement dialog. Upload diagnostics distinguish requested, received,
  staged (accepted by stdio) and installed bytes, not just declared file size.
- Corrects RTC synchronization checks and second-boundary write alignment;
  no game logic, network modes, RTC retention policy or SD clock changes.

## v0.25.14

- Applies drag-is-not-click protection to every board through the shared LVGL
  pointer layer, including ES3C35P and P4_43, not only S3_35B. Movement over
  20 physical pixels cancels all click variants until the next press, including
  release-only movement and dragging back to the starting point. Release,
  scrolling and normal taps remain available. S3_35B retains its additional
  sampled movement/read-error protection.

## v0.25.13

- Ends the owner-accepted S3_35B touch investigation: disables raw capture by
  default and silently discards uniform idle reports, including `0x37`.
  Real I2C/parser failures still have counters and rate-limited warnings.
- Restores movement/read-error click suppression: drags exceeding 20 px
  cannot become clicks on release; ordinary taps and release events remain.
  Opt-in raw diagnostics now preserve this protection and print all 14 bytes.
- Retains the shared task (touch each 20 ms, PWR after every fifth sample),
  cached LVGL state, 14-byte/two-point report and locked STOP-separated I2C.

## v0.25.12

- Updates P4's exact ESP-Hosted dependency and the pinned C6 OTA example to
  release 3.1.0. Upstream changes include SDIO receive-buffer preallocation
  and capacity handling, packet-mode support, task-stack sizing corrections
  and a detached-task PSRAM heap fix. No board-level speed improvement has
  been measured; the shared SD/C6 clock remains 40 MHz.
- C6 CI checks the Wi-Fi coprocessor configuration and OTA slot size and
  includes its generated configuration in the radio artifact.

## v0.25.11

- Pins the P4 ESP-Hosted dependency exactly to the already locked 3.0.10.
  This avoids older dependency managers collecting USB Kconfig requirements
  from an unselected newer release. SDIO transport and C6 firmware are unchanged.
- Firmware CI stops immediately on a failed configure/build rather than
  continuing to image validation and merge commands without an application.

## v0.25.10

- Taller Sudoku keypad and tool buttons on both S3 profiles (minimum 36 px
  in portrait, previously 30) and P4 (minimum 50 px, previously 40).
  Landscape controls grow from 42 to 48 px; larger fonts can increase these
  heights further. The board remains fitted to the available space.
- Removes Sudoku's brief control-hint overlays and their settings switch.
  Save failures instead show a dismissible modal popup; failed saves still
  keep the game open for retry. Touch sampling is unchanged.

## v0.25.9 (diagnostic)

- S3_35B samples touch and the PWR expander in one task: touch every 20 ms,
  then TCA9554 EXIO6 on every fifth pass (nominally 100 ms). PMIC refresh stays
  nominally at ten seconds. LVGL consumes cached touch state.
- Restores the 14-byte, two-point touch report so deliberate two-finger
  gestures remain representable. Raw capture records 512 consecutive reports
  without suppressing expander reads. Physical comparison pending.

## v0.25.8 (diagnostic)

- During the 512-read raw touch capture, skip TCA9554 input-register reads;
  automatically resume after the last sample. The power button is unavailable
  for the capture window (typically about 20-25 seconds); its held timer and
  pressed status reset at capture start. PMIC refresh and all other behavior
  continue normally. Touch protocol/timing and TCA's 109 ms task delay are
  unchanged. Physical comparison pending.

## v0.25.7 (diagnostic)

- S3_35B changes only the TCA9554/PWR polling delay from 100 to 109 ms to
  compare touch-error periodicity. The 1 kHz RTOS tick preserves this value;
  actual intervals also include bus work and scheduling. The 2000 ms hold
  threshold remains (19 nominal samples instead of 20); nominal PMIC refresh
  is 92 samples, 10.028 s. Touch retains the 8-byte STOP-separated request,
  shared lock/100 us gaps, 30 ms poll limit and existing diagnostic capture.
  Physical comparison pending; this does not guarantee fewer coincidences.

## v0.25.6 (diagnostic)

- S3_35B keeps the 8-byte single-point touch request but sends the command
  and reads the response as separate I2C transfers with STOP between,
  following Espressif's transfer structure. One shared mutex covers both;
  the existing minimum 100 us bus gap also applies after the command.
  Clock, poll intervals, parser, dropout bound and diagnostic capture/bypass
  remain unchanged. Physical comparison pending.

## v0.25.5 (diagnostic)

- S3_35B requests and reads an 8-byte single-point touch report instead of
  14 bytes, matching Espressif AXS15231B 2.1.1's report size. Raw capture and
  invalid-report logs contain all 8 bytes. The combined command/read (no STOP
  between), 400 kHz clock, 30/100 ms touch/PWR polling, shared mutex/100 us gap,
  60 ms dropout bound and diagnostic click bypass are unchanged.
  Physical comparison pending; this is not a switch to Espressif's driver.

## v0.25.4 (diagnostic)

- S3_35B shared I2C users now take an explicit mutex and leave at least 100 us
  between transaction completions and the next start, including failed calls
  and probes. Applies to touch, TCA9554, AXP2101, PCF85063 and ES8311.
  The touch command/read remains one combined transaction; 400 kHz, touch
  polling at 30 ms, PWR polling at 100 ms and parser behavior are unchanged.
  Other board profiles retain their direct I2C calls. Physical comparison pending.
- Raw touch `dt_us` includes waiting for the new mutex/gap, not just the
  driver's transfer time; it is not an on-wire bus-occupancy measurement.

## v0.25.3 (diagnostic)

- S3_35B limits touch I2C polling to one read per 30 ms instead of 15 ms,
  for comparison with the factory example's observed cadence. Actual intervals
  still depend on LVGL scheduling and display transfers. PWR polling remains
  100 ms; protocol, 60 ms gap bound and raw capture are unchanged.
  Physical comparison pending.

## v0.25.2 (diagnostic)

- S3_35B polls the PWR-button expander every 100 ms instead of 20 ms,
  reducing its nominal I2C polling rate from 50 to 10 reads/second.
  The two-second shutdown hold and ten-second PMIC sampling period remain
  unchanged. Touch polling and the buffered capture are unchanged to isolate
  the effect of reduced expander traffic. Hardware comparison pending.

## v0.25.1 (diagnostic)

- S3_35B captures 512 raw touch reads in RAM after the first valid contact and
  prints them only after recording, with timestamps, transfer duration, transport
  status and all 14 bytes. Live touch diagnostic output is disabled during this
  comparison. Reset to rearm; dumping temporarily pauses the UI.
- Retains the disabled extra click veto and existing startup/gap handling.
  No touch protocol, IDF or LVGL version changes. Physical comparison pending.

## v0.25.0 (unreleased)

- Added the separate `S3_35B` Waveshare ESP32-S3-Touch-LCD-3.5B build:
  AXS15231B QSPI display/touch, TCA9554 shared reset, AXP2101 power monitoring,
  1-bit SDMMC, ES8311 audio and PCF85063 RTC. Hardware verification remains
  required; the owner's PCB revision is not confirmed.
- A completely erased (all logical bytes 0xFF) FFat volume is formatted on
  first boot, including after an earlier failed mount initialized wear-levelling
  metadata. Volumes containing any data are never formatted automatically;
  failed-mount wear-levelling handles are released before retry or explicit repair.
- S3_35B touch follows Waveshare's board-specific factory BSP: a combined
  command/read transaction and 14-byte report. Contact event 3 is accepted;
  corrupt/out-of-bounds reports are rejected rather than clamped into edge taps.
  Logs distinguish I2C failures from invalid reports and include the report bytes.
- S3_35B's exact all-`0x37` touch report is treated as no point, with the existing
  release debounce. The owner confirmed it occurs without contact and stops during
  contact. Other malformed reports and I2C failures remain errors.
- Battery voltage, USB presence, charging/completion and valid fuel-gauge
  percentage are read from the PMIC without ADC-divider calibration. Existing
  ADC-based boards retain their calibration and voltage-derived estimates.
  AXP2101 voltage is read directly in millivolts (the earlier 1.1 multiplier
  overstated it by 10%). Charger settings and supply voltages are not blindly
  overwritten.
- Independent screen zoom (85/100/115%) and text size in device/web settings,
  using P4's existing physical Normal typography and spacing as the reference.
  Missing zoom settings migrate to Normal. Menus/settings/results reflow or
  scroll; Sudoku, adventure HUD and karaoke text follow physical font roles
  while game boards remain fitted. Nominal panel dimensions still need
  measurement; integer font steps prevent exact equality.
- OTA images now carry a board identity and reject cross-board uploads,
  including the two incompatible ESP32-S3 boards. Once installed, this
  firmware also rejects old untagged images: reverting to them requires USB
  flashing. Initial upgrade from older firmware must use the correct board image.

## v0.24.7 (unreleased)

- Web song picker defaults to folder browsing (immediate subfolders and direct
  songs only) and has a separate all-songs view; playlist selection and creation
  stay above the song list. A dedicated playlist page manages contents, ordering,
  rename and delete without pop-up windows. Songs are started individually, not
  automatically queued.
  Choose and explicitly save a SoundFont per song without changing the global bank.
- Song tempo, key, melody channel/mute, MIDI gain and SoundFont are now previews:
  save/revert from the device song menu, or decide when leaving/changing songs.
  The web picker also exposes Save/Discard for the open song. Hardware master
  volume remains global and is still saved immediately.
- Registry writes are serialized and installed atomically; failed writes keep the
  previous saved state and leave the draft available for retry. Existing entries,
  playlists and favorites remain readable; optional playlist paths help the web
  picker resolve songs without hashing the entire library. Legacy playlists above
  the new creation/insertion limits are preserved through load/save. Discard
  restores the saved SoundFont and key together, and stale device confirmation
  dialogs cannot act on a song opened remotely.
- Device **All songs** now lists songs only, instead of prepending every
  subfolder (145 folders could fill several pages before the first song).
  Folder navigation stays available in the root browser. Letter jumps select
  the closest matching initial rank instead of the first matching item, tolerating
  an out-of-order cached list such as the S3 diagnostic where an Ö entry captured
  A–V jumps.
  Jumps reuse the current view instead of allocating another full song-index
  vector. Log lines identify the selected sort key, entry and page. Host coverage
  includes a deliberately misplaced Ö entry, 1,521 songs across 145 folders,
  visible targets, S3/P4, both landscape rotations and SV/EN. Physical retesting
  is still required.

## v0.24.6 (unreleased)

- Keep the host's thrown dice rotating and changing faces while waiting for
  the throwing ESP to acknowledge its displayed result. Held dice stay still;
  final faces are revealed only when the existing acknowledgement/disconnect/
  timeout gate releases. Previously the host paused on temporary faces.
- Owner confirms the editor improvements and the result-first principle work
  in v0.24.5; this animation follow-up still needs physical verification.

## v0.24.5 (unreleased)

- Native remote Yatzy rolls reveal their completed dice on the throwing
  client's display before the host, spectators or public HTTP state.
  Session-/seat-bound acknowledgements release the result after rendering;
  disconnect or a five-second timeout releases a stalled reveal with a warning.
  Browser-initiated rolls retain their existing behavior. Update both ESPs.
- Compact coordinate-layer rows include inline Show/Delete controls for
  treasures, with undo. Ending placement hides its list unless hidden layers
  were independently enabled.
- The adventure editor automatically restores per-tab drafts after refresh,
  including unsaved source, map/view/tool selections, treasure settings and
  bounded undo. Recovery does not fetch or overwrite the draft from SD;
  unavailable browser storage is reported visibly.
- Owner reports the initial native Yatzy/editor version looks good, but
  observed the host revealing a remote roll early. Physical verification
  of these follow-up changes remains pending.

## v0.24.4 (unreleased)

- ESP players joining a hosted Yatzy game now use the native Yatzy screen,
  dice/cup and score table. The host remains authoritative; other players'
  turns and connection loss block input. Periodic snapshots preserve local
  category selection. Browser play remains compatible and unchanged.
- Place `@treasures` directly in the adventure map editor: select an item
  and amount/level, enable placement and click multiple cells. Placements
  support undo, reveal hidden layers, retain comments/map scope and reject
  duplicate coordinates, mechanism cells and the 48-treasure limit.
- Includes v0.24.3 daily power logs. Physical S3/P4 mixed-device/browser
  play, reconnect and editor save/reload verification remain pending.

## v0.24.3 (unreleased)

- Deliver daily UTC power-history files (`power-YYYYMMDD.csv`) instead of the
  16-slot ring. Append across restarts; use boot-specific files until time is
  certain. Keep at most 150 matching log files when creating a file, removing
  the oldest by modification time. Legacy `power-NN.csv` files are retained
  until normal pruning; there is no per-file or total byte limit.
- Preserve the existing CSV schema and five-minute sampling. Physical
  verification of midnight rollover and restart behavior on S3/P4 is pending.

## v0.24.2 (unreleased)

- Record estimated active panel dimensions in the typed hardware profile and
  derive pixel pitch and axis PPI from the profile's logical resolution.
  Values are based on owner-reported pixel pitch, not independent
  measurements; the UI still scales from logical resolution.
- Document the reusable profile/evidence convention, physical display metrics,
  button/audio modeling thresholds and future cross-project hardware inventory.

## v0.24.1 (unreleased)

- Center the web Karaoke connection button beneath the lyric panel and let
  the song picker use the same responsive content width as the other pages.
  Mobile padding now shares the header gutter, avoiding horizontal overflow.
- Reuse the last known device name within the browser tab before painting
  page headers and titles. Live status still refreshes the name; failed
  requests show a connection warning rather than leaving the brand hidden.
- The owner reports that Sudoku works well (2026-11-03); specific board and
  restart/SD scenarios were not identified, so those checks remain open.

## v0.24.0 (unreleased)

- Native Sudoku under Pastimes, with digit-first entry, positional pencil
  notes, undo/redo, erase, pause, elapsed time and saved progress. Checking
  marks entered digits that differ from the solution with red crosses and
  ignores notes; rule conflicts are crossed immediately. Fixed clues ignore
  taps, and the per-cell inactive border is adjustable from 0 to 8 px
  (default 2) in Sudoku's Game settings, with a red live illustration.
  The model separately detects row, column and box conflicts.
  Completed keypad digits gray
  out, replacing an entered digit requires confirmation, pause includes the
  pending elapsed interval, and a failed save keeps the game open for retry.
  Tapping the selected digit in a filled cell toggles it off; a randomized
  animated cheer appears for 3.7 seconds when the puzzle is solved, followed by
  Back/Next choices in that order. Undo/redo use curved arrows. Notes matching a
  newly placed digit are removed from peer cells; larger puzzle status appears
  above the board.
- Bundle 100 puzzles per difficulty from the public-domain Sudoku Exchange
  bank, then load additional puzzles from matching files under
  `/sdcard/otr/sudoku/`. The selector shows the total available count and
  accepts `extreme.txt` or `diabolical.txt` for Extreme. Valid counts and block
  offsets are cached by file size and modification time, so unchanged files
  avoid rescanning; changed large files may take several minutes to index. A
  popup appears for new or changed files and stays until acknowledged, while
  the first-100 solved count remains visible.
  No scan task is started if no SD puzzle files are present. A confirmation-
  gated action in Sudoku's Game settings clears only its saved puzzle and solved
  counts from NVS; it leaves SD puzzle files and `.sidx` caches untouched.
- Make the Sudoku board use the full available portrait width, move Back to a
  header icon and alternate the header title with compact puzzle/time details.
  Brief contextual control hints can be disabled in Sudoku game settings.
- Add an animated mini-Sudoku home icon, controlled by the existing menu
  animation setting. Yatzy multiplayer behaviour is unchanged.
- Make the app/C6 OTA file pickers larger, with a highlighted drop area and
  larger native file-selection button.
- Log the first valid battery-voltage reading after boot immediately, then
  retain the five-minute cadence. SD power-history intervals are unchanged.
- Physical S3/P4 touch-layout verification remains pending.

## v0.23.24 (unreleased)

- Home-screen artwork animates a rolling die, village walker and musical
  notes at five frames per second, using built-in frames rather than GIF
  decoding or SD reads. Administration can disable animations (also available
  through the PIN-protected web setting); the choice persists across restarts.
- Animation updates stop while the screen is off or the home screen is
  inactive; disabling restores the original static icons. Menu structure is
  unchanged. S3/P4 hardware appearance and power measurements remain pending.

## v0.23.23 (unreleased)

- On-device Settings now groups game options, Players, user controls, and
  Administration; the configured admin PIN gates administrative settings.
  User screen-timeout and eco controls remain separate from technical power
  actions.
- Home, dice-game, and adventure pickers use compact image-left cards with
  bounded descriptions. Adventure cards display optional `@about cover` /
  `cover.image` PNGs; missing or invalid declared images use the fallback icon
  and log a warning.
- Static illustrations distinguish the home game families and dice-game
  variants. Settings can choose Yatzy, Maxi, or Midi in-order variants; existing
  saved variant selections retain their meanings.
- Settings-toggle, Adventure UI, and source-level menu checks pass.
  LVGL-dependent layout builds cannot configure here because
  `managed_components/lvgl__lvgl` is absent. ESP32-S3/P4 hardware verification
  remains pending.

## v0.23.22 (unreleased)

- Review fixes keep Wi-Fi/multiplayer screens from navigating away before
  their cleanup, synchronize Settings toggles with status-bar changes, accept
  4–8 digit admin PINs locally, add authenticated saved-network loading, and
  prevent the shared web navigation from overflowing beside desktop scrollbars.
- Settings-toggle and web-shell host checks pass; the production keypad/layout
  host test could not run here because `managed_components/lvgl__lvgl` is absent.
  S3/P4 hardware checks remain pending.
- Memory-aware SD uploads: extra parallel uploads are admitted only while
  internal RAM keeps a 40 KiB floor (HTTP 429 otherwise; the browser waits
  and retries). The file list reports `upload_slots`; the internal DMA
  write cache is used only when the floor survives. HTTP 429/503 now
  have correct status lines (503 was sent as 500).
- File manager mkdir no longer restarts background music; only changes
  under `/otr/music` restart it and only `/otr/sounds` reloads clips.
- Background music pauses while an OTA update runs (owner report on S3)
  and resumes at the same position if the update fails or is aborted.
  Effects and karaoke are unaffected. Owner confirmed on S3 (v0.23.22):
  the music went silent during OTA.
- OTA image/rollback state is read once at boot, so status polling no
  longer maps otadata (owner S3 log: `mmap otadata failed 0x101`).
- Owner S3 hardware test (v0.23.22): uploads ran one file at a time and a
  batch of more than 500 files completed without problems.

## v0.23.21 (unreleased)

- Karaoke overload guard: when a 5 s diagnostics period averages ≥100 %
  render load or has ≥5 late mixer blocks, playback is paused, notes are
  released and the device shows that the SF2 or voice count is too
  demanding for this hardware. Prompted by an owner S3 test with a
  ~55 MB SF2 at 96 voices (stutter + task-watchdog warnings, no reboot).
  Documented as unsupported in the karaoke reference. Owner confirmed on
  S3 (v0.23.21): the warning appeared when the watchdog triggered.

## v0.23.20 (unreleased)

- P4 panel sleep now runs on every screen-off (timeout or manual), not
  only in eco idle. Owner log from v0.23.19 showed plain screen-off
  only turned the backlight off. A failed plain panel sleep is logged
  and keeps the backlight off; touch wake is unchanged. Hardware check
  pending. S3 is unchanged.

## v0.23.19 (unreleased)

- P4 eco idle also sends ST7701 display-off/sleep-in, suppresses LVGL
  framebuffer updates during panel sleep, and wakes the panel before
  restoring backlight. Failed transitions are logged and wake retries
  are rate-limited. CPU/touch stay awake; DSI stream and panel power
  remain enabled. Hardware power savings and wake behavior are pending.
- Local Settings adds a confirmed software restart through the shared
  web restart task. Transfers/OTA block restart; task creation failures
  are reported. FFat event logging is quiesced before restart. Owner
  confirmed that restart from local Settings works.
- S3 panel behavior is unchanged; it can remain on v0.23.18 during the
  separate SPI-crash observation. No C6 firmware update is needed.

## v0.23.18 (unreleased)

- S3 only: backport Espressif's `a16c003` SPI bus-lock TOCTOU fix,
  matching the repeated null-pointer crashes in `bg_exit_core`.
  Generate a fingerprint-checked patched source in the build directory;
  never modify the installed SDK. Unknown SDK source fails configuration
  rather than applying an unchecked patch. P4 and C6 are unchanged.
- Raw S3 FFat evidence confirms two erased root-directory sectors with
  valid, matching wear-levelling state. This confirms filesystem damage,
  not physical flash failure or the precise interruption that caused it.
- Owner hardware confirmation of crash prevention remains pending.

## v0.23.17 (unreleased)

- Readable city/UTC timezone dropdowns on-device and in web settings,
  sharing one catalogue with automatic daylight saving. Existing custom
  timezone values remain selectable without exposing syntax to users.
- A compact, sticky common header/navigation on every web page refreshes
  device name and connection status. Settings saves update the name
  immediately; other open visible pages refresh within ten seconds.
- Boot/main-menu display branding uses the configured device name; the
  main menu refreshes it while open. Existing DHCP/mDNS hostname updates
  remain connected to the same setting.
- Web assets are regenerated during CMake configuration so source changes
  (including upload progress, history and idle controls) reach firmware.
- Fix chained volatile assignments rejected by the ESP-IDF compiler in
  the v0.23.16 idle Wi-Fi path; that build did not complete.

## v0.23.16 (unreleased)

- Optional five-minute SD CSV history records battery voltage, boot/time,
  per-game session time, display/Wi-Fi/audio usage, storage IO and health
  counters. Bounded rotation and visible dropped rows; no internal-flash fallback.
- Optional idle screen-off stops Wi-Fi and pauses I2S/mixer/amplifier,
  preserves settings and resumes on touch. Protected during games,
  karaoke, transfers and OTA. CPU remains awake; this is not light/deep sleep.
- Both settings are persisted and exposed on-device, in web settings and
  diagnostics; disabled by default. Hardware discharge/power-saving
  measurements remain pending.

## v0.23.15 (unreleased)

- File uploads show stable batch progress (completed/active files and total
  bytes sent) instead of alternating filenames with a misleading file index.
- P4 automatically selects a DS3231 responding at 0x68 on the shared I2C
  bus. If absent, the internal RTC remains the fallback. A detected DS3231
  with invalid time or failed register reads remains selected and reports
  its error instead of silently falling back.
- RTC time, temperature, diagnostics and NTP/manual synchronization use the
  selected backend. S3 retains its existing DS3231 backend.
- Host tests cover absence, valid time, oscillator-stop recovery and I2C
  register errors. The owner reports that RTC works perfectly with the
  installed DS3231 on P4; individual test scenarios were not specified.

## v0.23.14 (unreleased)

- P4: log the reset reason, the `RTC_NOINIT` anchor's validity, and both the
  stored and current RTC counters before applying the reset policy.
- P4: also trust the RTC anchor after panic, interrupt-watchdog and
  task-watchdog resets. Power-on, brownout, external/pin and other watchdog
  resets (ESP_RST_WDT) still fall back to NTP, manual time or uncertain time.
- Both boards: write a checksummed "last alive" time to `RTC_NOINIT` memory
  each second and log the previous run's value at boot. Without a trusted
  clock, use the newer of that value and NVS as uncertain time.
- Save the NVS fallback time every minute instead of every 10 minutes.
- Diagnostics: a PIN-protected "Testkrasch" section (`POST /api/diag/crash`)
  triggers a deliberate panic or interrupt-watchdog reset. It tests reset
  handling, RTC retention and core dumps.
- The owner reports that P4 web restarts keep RTC time valid. Physical RESET
  and power removal fall back to uncertain NVS time (`?`). With v0.23.14,
  owner logs show that P4 RESET and power removal both cause a power-on
  reset with the RTC counter restarting near 0, so neither can retain internal
  RTC time. Web restarts on both boards logged the previous run's last-alive
  time.

## v0.23.13 (unreleased)

- Consume skipped upload bodies before returning success, without holding
  the SD lock or transfer lease. Async requests also drain remaining data on
  early rejection; interrupted bodies shut down the connection before async
  completion rather than leaving binary file data for the HTTP parser.
- The owner's v0.23.12 log shows 199 completed uploads (9,199,403 bytes),
  including seven new Hit_Trax files, without new SD errors or watchdogs.
  Existing-file attempts in Hit_Trax produced 25 HTTP parser errors, matching
  the unread-body bug. Hardware retesting of the fix remains pending.

## v0.23.12 (unreleased)

- Restored up to four concurrent SD upload sessions in browser batches and
  the server. Card operations remain serialized; internal-flash batches remain
  sequential. Recovery blocks new transfers, aborts peers and waits for every
  tracked upload, download and SD log-export file to close before remounting.
- Normal logging is Info with SD command tracing off. Diagnostics offers
  admin-protected Error/Warning/Info/Debug levels and independent SD tracing
  that expires after ten minutes. Runtime choices reset at restart.
  Debug statements are compiled in; changing verbosity affects new ESP-IDF
  log messages, not historical entries, direct events or bootloader output.
- Preserve available RAM log backlog through SD outages and failed appends;
  check close errors and stop failed ZIP reads instead of zero-padding them.
- Kept 40 MHz for both P4 slots. The owner confirmed actual 50 MHz on both
  slots and three successful uploads without SD errors/watchdogs. Unison's
  mean write time improved only 3.3% (6.469 to 6.258 s), so 50 MHz is not
  promoted. Removed the extra experiment from the routine CI build matrix;
  its opt-in code and historical v0.23.11 artifact remain for reproduction.
- Concurrent-upload recovery and runtime logging controls need hardware
  verification; previous sequential successes do not verify concurrency.

## v0.23.11 (unreleased)

- Added a separate P4 `50mhz-experimental` CI artifact. Normal P4 builds
  remain at 40 MHz; simultaneous SD uploads remain disabled.
- The experiment requests 50 MHz for both SD and C6 SDIO. As in MyPi-Hotspot,
  a linker wrapper lifts ESP-IDF v6.1's 40 MHz SDIO cap only after successful
  high-speed negotiation. SD memory cards already negotiate 50 MHz.
  A second wrapper logs negotiated and actual clocks on both slots and
  rejects a requested 50 MHz initialization that does not reach 50 MHz.
- Owner log for v0.23.10 confirms completed Wi-Fi uploads of 29,258,148 and
  265,847,632 bytes with SD at 40 MHz. No SD errors, watchdogs or remounts
  appear after that boot. Earlier failures in the same log precede v0.23.10.
  This is evidence of improvement, not full stability or 50 MHz verification.

## v0.23.10 (unreleased)

- P4 SD card now runs at 40 MHz, the same clock as the ESP-Hosted C6 SDIO link
  (pinned to 40000 kHz and checked at compile time). Both use separate pins
  but share one SDMMC controller and its host clock divider. With 20 MHz SD
  and 40 MHz SDIO, ESP-IDF reprogrammed the divider on every slot switch
  during Wi-Fi uploads; the 10 MHz recovery mode did the same. This matches
  the lost auto CMD12 seen in logs, but the link is a hypothesis until
  hardware-verified.
- P4 recovery remounts at the same 40 MHz after a card power cycle, and
  falls back to 4-bit/1-bit 20 MHz only if 40 MHz will not mount. A mounted
  card clock that differs from the SDIO clock is logged as a warning.
- Owner hardware result v0.23.9: no watchdog. The write error was detected
  in about 0.1 s, CMD12 returned the card from receive state, and remount
  succeeded. The write itself still failed.

## v0.23.9 (unreleased)

- SD write recovery on S3 and P4. Owner logs from P4 v0.23.8 show a response
  timeout during a multi-block write, after which the card stays in receive
  state (`r1=00000c00`). ESP-IDF then polls CMD13 for 5 s on CPU 0, which
  starves `IDLE0` and trips the task watchdog. Fixed in two places:
  - The SD transaction wrapper sends `STOP_TRANSMISSION` (CMD12) when CMD13
    reports a card stuck in receive state; retries at most every 500 ms.
  - The wrapper yields one tick when the card stays busy for more than 2 ms.
  - The wrapper keeps a failed CMD25 failed. ESP-IDF v6.1 returns the
    follow-up ACMD22 result instead, so after recovery a partial write would
    otherwise be reported as successful. The same bug is fixed upstream.
- Upload I/O errors remount the card before the rest of the HTTP body is
  drained, and remove the temporary file again after a successful remount.
- Unchanged: boot clock (P4 20 MHz) and watchdog limits; recovery remount
  still uses 10 MHz. The trigger (lost CMD12 response, CRC error) is not
  explained, and these changes are not hardware-verified yet.

## v0.23.8 (unreleased)

- P4 diagnostic build enables frame pointers for watchdog backtraces and a
  CPU-1 SD transaction sampler. Reports current command, preceding data command,
  status-poll streak, response and duration through serial/RAM logs without
  accessing the SD card. The C6 slot is not instrumented.
- Diagnostics can pause SD log persistence while leaving RAM/serial capture on,
  and download a RAM-only ZIP without reading SD files. Clock, bus width,
  watchdog limits and upload scheduling are unchanged; this is instrumentation,
  not a verified fix for SD timeouts or CPU starvation.

## v0.23.7 (unreleased)

- Moved internal-flash repair beside the SD format button, at the top right of
  the file manager. Added admin-protected NVS usage and binary partition backup;
  NVS is not JSON/FFat, and the backup may contain credentials. No web restore.
- Karaoke uses the browser width, with larger lyrics that fit up to two lines.
  Device hints identify `/otr/karaoke/karaoke.reg`; registry writes preserve the
  previous file on failure and report errors instead of silently discarding it.
- MIDI/KAR without embedded lyrics can use a matching UTF-8 `.lyr` sidecar:
  plain text scrolls manually on device/web, and LRC timestamps follow playback
  and seeking. Embedded lyrics take priority. Limits and examples are documented
  in `docs/KARAOKE_LYRICS.md`.
- Adventure editor can reveal coordinate layers (hidden treasures, enemy starts,
  portals and arrival points) with object previews, counts and a coordinate list.
  This does not change placements or simulate story actions.
- The owner reports the graphical editor looks good and works on P4 after USB
  recovery. This is not a maximum-map memory test or S3 verification. New changes
  in this version still need hardware verification.

## v0.23.6 (unreleased)

- The HTTP server now sizes its URI-handler table from the generated web asset
  count and reserves room for API/WebSocket routes. This prevents the expanded
  Adventure editor sprite assets from blocking API registration at startup.
- SD uploads are serialized. After an SD write/flush/close/install I/O failure,
  the server attempts the existing card recovery/remount path and skips the
  post-upload usage refresh. A reported timeout/watchdog incident still needs
  hardware reproduction; the software mitigation does not establish card health.
- Maps may now be up to 128×128 (was 80×80). `Otr::MAX_W/MAX_H` are 128; the
  live-view JSON buffer is 96 KiB and `SdSession::SAVE_CAP` is 459,674 bytes.
  Saves remain compatible. Engine memory grows (World ≈181 KB, Planner ≈640 KB,
  all in PSRAM); not yet checked on S3/P4 hardware. One 128×128 map is ≈16.5 KB
  of source, so the 64 KiB file limit still applies.
- The editor can create new `.adv` files (folder, name, title, size; validated
  first, never overwrites), add maps, resize a map with a chosen fill glyph and
  zoom the canvas.
- The device menu entry is now "Äventyr"/"Adventure" without "(test)", with an
  updated description.

- Added the graphical map view to the hosted Adventure editor (`/adventure-editor`):
  map tabs per internal map, a canvas with paint/erase/pick/move tools, a palette
  of built-in glyphs, NPC digits, legend glyphs and resource glyphs, and an
  editor-level undo for the current session.
- Added a legend helper (create/edit/remove `@legend` entries with kind, group,
  colour and belt direction checks, glyph suggestion, usage counts and
  undefined-glyph warnings) and an area helper for `@dark` rectangles. Moving a
  glyph also moves matching `@plategroup`/`@gategroup` coordinates; resizing
  drops coordinates that fall outside the map.
- The new lossless text model (`main/web/adventure-model.js`) rewrites only map
  rows, legend lines, dark rectangles and group coordinates; comments and other
  sections are kept byte for byte. Saves still go through production validation.
- Node tests round-trip all 63 bundled/documented `.adv` files unchanged.
  Destinations, portals, enemies, treasures and resource placements are still
  edited in text mode. Firmware CI and physical S3/P4 verification remain pending.
- Fixed text-mode edit preservation, empty-map fallback and existing legend
  editing; comment parsing and plate/gate group coordinates now remain valid
  through map edits and moves.
- Added image-symbol/character map display with retained tile colours, clearer
  tooltips and automatic width-fitting zoom. Legend/layout controls adapt to
  narrow screens; section text, group coordinates and individual dark areas can
  be edited or highlighted directly in the graphical workspace.
- The image mode and palette now use exported device sprites, including the
  device's standard resource bag. Resource entries show their adventure-specific
  `bitmaps/` PNG when it passes the device's size and 32×32 checks; missing or
  invalid overrides fall back to the same bag. The section helper can create a
  guided `@node` with speaker, localized text and a linked choice.

## v0.23.5

- Added the first hosted Adventure editor step: browse, open and edit existing
  SD `.adv` files in source mode, with validation through the production parser,
  story validator and world loader before saving.
- Saves reuse the file manager's staged atomic upload and require explicit
  confirmation before replacing an existing adventure. Validation is limited
  to 64 KiB and requires the admin PIN when configured.
- Host validator and web UI checks are added. Firmware CI and physical S3/P4
  verification remain pending; visual map editing is not included yet.

## v0.23.4 (unreleased)

- Added guarded `world tile map=N ...` and `world object map=N ...` story effects
  for allowlisted existing terrain/object IDs. Invalid or occupied targets fail
  without committing related story-state changes; existing save formats are
  unchanged.
- Added the numbered Motoräventyret SD chapters, installation/playing guide,
  spoiler solution traces and a mechanics-verification matrix.
- Host Adventure, story, resource, multimap, catalog and campaign tests passed.
  Firmware CI passed for S3, P4 and C6 on the initial implementation commit
  (`c87b57c`); current follow-up commits still need a fresh workflow run. The
  owner reports testing the complete campaign and story-driven map changes on
  P4; S3 hardware verification remains pending.

## Historical release notes through v0.23.3

The following notes were moved from README without changing their historical
claims. Versions, verification caveats and future plans below describe their
original context, not necessarily the current firmware. Current work and
remaining hardware checks belong in the linked TODO documents.

**Status: v0.23.3** – FAT supports long filenames and safe staged uploads;
directory uploads support up to three levels, SD formatting requires explicit
confirmation, and existing-file uploads now skip by default. Hardware
verification of the new SD operations remains pending. See
[file-management changes and measurements](docs/FILE_MANAGEMENT.md). ESP-Hosted versions are
cached and shown in P4 diagnostics; Karaoke lyrics scale with large-screen
height; P4 has a 32 MB partition layout
(existing devices need one USB partition-table flash); SoundFont budgets follow
the board profile; screen-off power policy and ESP-to-ESP Yatzy play are added.
The owner verified Karaoke layout on both boards, P4 partition migration and large
SoundFonts, and play between devices and the browser. Reconnection, reverse-role
coverage and Wi-Fi power-save measurements remain pending.
Earlier v0.22.7: configurable device name shown across web pages and used for
DHCP hostname/mDNS; RGB LED controls are omitted on P4; P4 Host-radio C6 firmware
can be uploaded and updated over ESP-Hosted OTA. CI builds `host_fw.bin` from the
pinned latest ESP-Hosted MCU source. The owner updated the factory C6 to ESP-Hosted
3.0.10 over OTA (host and co-processor versions now match). v0.22.6 boot/Wi-Fi scaling and all text sizes
were tested by the owner on both boards.
Earlier: dual-target ESP32-S3/P4 builds, including the v0.21.3
Adventure and UI changes below. The owner confirmed P4 startup and Wi-Fi with
v0.22.0 and app OTA with v0.22.1. The owner confirmed ADC readings, SD-backed
Adventure/Karaoke playback and RTC synchronization after NTP with v0.22.2.
This build fixes explicit repair of unmounted FFat and board-aware diagnostics.
OTA erases incrementally; P4 display refresh interrupts remain active during flash
operations. This takes effect for uploads performed after installing this version.
Screen power saving on both boards: Settings → screen-off timeout (off by default,
30 seconds to 60 minutes), or turn the screen off manually in Settings. Touch wakes
without activating controls; release and a minimum 250 ms guard are required before
a new touch. Audio/games/network stay active; OTA wakes and keeps the screen on.
This switches off the backlight, not the CPU or display controller; battery savings
need physical measurement. The P4 power button is not remapped.
RTC/VBAT retention after loss of main power still needs controlled deep sleep.

v0.21.3 – internal maps, named portal destinations and persistent
return visits. Player inventory and energy/lives are shared, inactive maps pause,
and blocked arrivals are rejected without moving obstacles.
See the [runtime format](docs/ADVENTURE_MULTIMAP_FORMAT.md) and copy the
[portal test adventure](docs/adventures/multimap_portals/README.md) from the SD bundle.
The Adventure HUD has a reserved 48-pixel strip above the map. Karaoke now has
an actually rectangular 30×14-pixel volume knob with its large touch target
preserved, and percentage inside the battery symbol's existing footprint.
Physical ESP32-S3 verification remains necessary; no editor or general undo
is included in this delivery.

The durable [Adventure checklist and session recovery instructions](docs/ADVENTURE_TODO.md)
record what is implemented, published and hardware-tested.

Previous: v0.21.2 – custom `@resources`: real pickups, shared story inventory,
caps, PNG/bag rendering, inventory menu, persistence and live web view.
The owner completed the [resource check](docs/adventures/z_resource_test/README.md) on ESP.
Engine saves use format 7; old resource-map saves require a new game.

Previous: v0.21.0 – adventure skates, poison ground/swamp/sharp rocks,
six colored push-box/plate pairs and explicit lever+plate AND groups.
The larger external demo and reproducible solution are in
[`docs/adventures/s3_demo/`](docs/adventures/s3_demo/), mirrored in the SD bundle.
Engine saves are now format 5 (one skates byte added to format 4);
formats 1–4 load with skates off. The SD-session container remains version 1.
See [authoring section 10f](docs/AUTHORING_ADVENTURES.md#10f-s3-skridskor-giftterräng-och-färgsokoban-v0210).
The owner confirms that this preceding gameplay block works on hardware.

Previous: v0.20.1 – the adventure engine includes S1 grouped Sokoban plates/gates
(introduced in v0.20.0) and S2 levers, timed gates, ice, belts, colored keys/doors
and par scoring. The S2 `.adv` example is in
[`docs/adventures/s2_demo/`](docs/adventures/s2_demo/); the four-room grouped
Sokoban example is in `sdcard_bundle/otr/adventure/sokoban/`. See
Start with the [adventure authoring quick guide](docs/ADVENTURE_AUTHORING_QUICKSTART.md);
see the [full authoring reference](docs/AUTHORING_ADVENTURES.md) for details.
S2 uses engine save format 4; formats 1–3 migrate, while the SD-session container
remains version 1. `tools/adv_parse.*` is still S1-only; S2 is validated by the
production loader. The owner has tested PR #11 on hardware and reports that it
works well.

Previous: v0.18.5 – **SD-card adventures with darkness, flashlight and pogo stick**.
Adventures now load as `.adv` text files from the SD card (`/otr/adventure`); see
[docs/AUTHORING_ADVENTURES.md](docs/AUTHORING_ADVENTURES.md). A map can mark **dark areas**
(`@dark`) that hide their contents until a **flashlight** (glyph `f`, levels 1–3) lights a cone
ahead – reach equals the level (1/2/3 cells), with the leading rows three wide. A **pogo stick**
(glyph `j`, levels 1–3) vaults over 1–N blocking cells; jumping is **manual** via a **split
action button** whose top third (**Byt/Swap**) cycles the actions available right now – **Slå**
(hit), **Prata** (talk) and **Hoppa** (jump) – and whose lower two-thirds performs the chosen one.
Both items are permanent and carry across all maps in an adventure. `@treasures` on the same cell
as a map pickup glyph takes precedence, so `f`/`j` can be raised to level 2–3. Saves are version 3
(legacy v1/v2 load with the new abilities at 0). **Hardware-tested by Kent** (darkness/flashlight/
pogo rendering, the flashlight cone, manual jump via the split button, and `@treasures` precedence);
other parts are host-tested and build-clean only. Karaoke is unchanged and paused. Existing B1
partitions: normal OTA from v0.12+.

Previous: v0.17.0 – **adventures moved to the SD card** (`.adv` format) with a catalog
(folders = adventures, `NN_` prefix = order, up to 16 maps each), chained maps with carry/reset,
an exported 12-stage MineSweeper campaign, and data-driven true minesweeper (`mine_level`).
At v0.17.0 the on-device and host reference parsers were twins
(`main/adv_loader` / `tools/adv_parse`). **Not hardware-tested** at that release.

Previous: v0.16.1 – **Joseph, chapter 1** (Genesis 37–50): two maps, six characters, bilingual
SV/EN dialogue, with UTF-8 (åäö) and map/choice-flow fixes. Hardware-tested by Kent ("the game works").

Previous: v0.15.0.2 – portrait (320×480) adventure dialogs, on-device new-player creation,
and conservative profile-storage error handling. Host tests and firmware build pass;
**independent layout review pending, not hardware-tested**. The reported intermittent profile loss
on the user's device is not diagnosed. Automatic FFat formatting is disabled; blank/unreadable
storage is left untouched. Karaoke is unchanged.

v0.15.0 – **adventure map travel and MineSweeper campaign**. The Village exit leads to
the Meadow and back, preserving map changes and story state. Version 2 saves bundle both maps, inventory,
story and campaign progress; legacy v1 saves remain readable. MineSweeper has 12 fixed stages, a findable
one-hit shield, and one 3×3 / one 4×4 bomb per stage with preview, confirmation and cancellation.
Read-only `/adventure` mirrors the new state. **Not hardware-tested.** Karaoke is unchanged and paused;
no Joseph chapter or quest-log expansion is included. Existing B1 partitions: normal OTA from v0.12+.

Previous: v0.13.7 – **song library with folders**: karaoke songs are scanned recursively (up to 2 000, cached
in `songs.idx`), browsed by folder / search / A–Z on the device and picked from a phone at `/karaoke/songs`. The file
manager (`/files`) gets multi-select, bulk delete/move, paging, sorting, new folders and drag-and-drop upload; the
diagnostics page shows a live log (SSE) and downloads all logs as a ZIP (`/otr/logs/otr_{0,1,2}.log` on SD). No
automatic file sorting. **Not hardware-tested yet.**

Previous: v0.13.6 – **countdown dots**: pauses of 3 s or more between lyric lines (and long intros) show up to
8 dots, white at first, lighting one per second in the sung-syllable colour so the last one lights as the next line
starts – on the device screen and on the `/karaoke` web page (new `countdown` frame, sample-synced). **Not
hardware-tested yet.**

Previous: v0.13.5 – **web karaoke**: open `http://<device>/karaoke` on a phone, tap Connect and the karaoke
plays in the browser. The device streams 22 050 Hz mono 16-bit PCM over the WebSocket `/ws/karaoke` (1 024-byte
frames) with the lyrics as JSON text frames placed at the exact sample, so the page highlights each syllable as it
is heard (0.3 s buffer). While a browser is connected and a song is open the device speaker is muted automatically
(ES8311 DAC volume 0) and restored when the last listener leaves. Max 3 listeners; NVS `kara_webstream=0` disables
the endpoint. **Not hardware-tested yet.**

Previous: v0.13.4 – **resampling to the output rate**: every sample above 22 050 Hz (28/30.5/32/44.1/48 kHz)
is resampled to the output rate while it is read from the SD card (polyphase Kaiser-windowed sinc, 75 dB stopband;
loop lengths are rounded and the zone's pitch is compensated exactly). The ±12 key margin is gone: the synth loads
exactly the keys the song plays at the current transpose and reloads in the background when the key changes
(keeping the previous key if the new one does not fit). The per-song budget is now the largest free PSRAM block
minus 512 kB, and the game sound-clip cache is freed first. Host-measured: GeneralUser-GS + Ainbusk 6.03 → 3.10 MB,
with Alan Parsons "Time" 7.60 → 4.64 MB, Jnsgm2 + "Time" 6.91 → 3.85 MB – all fit now. Dropout diagnostics: every 5 s
the log shows render load (avg/peak), underruns and voices; choose the `kara_voices` limit (32/64/96/128/160/192,
default 96) in the sound-bank picker.
**Not hardware-tested yet.**

Previous: v0.13.3 – **halving of high-rate samples**: when a song is prepared, samples recorded at ≥ 1.8 × the
output rate (44.1/48 kHz) are decimated 2:1 with a 47-tap half-band FIR while they are read from the SD card
(loops keep their pitch; short odd loops stay at full rate). Saves up to ~1.4 MB per song with large GM banks
(e.g. eawpats 4.3 → 3.0 MB); banks already at 22 050 Hz are unchanged. GeneralUser-GS still cannot fit two of the
five test songs (their samples are 28–32 kHz). `Synth::setHalving(false)` turns it off. **Not hardware-tested yet.**

Previous: v0.13.2 – **selective SoundFont loading + reverb/chorus**: opening a bank now reads only its structure
(hydra); when a song is opened the synth scans it (presets, keys ±12 so transposing never reloads, velocities,
bank select and drum channel exactly as TinySoundFont picks zones) and reads only those sample ranges from the SD
card into PSRAM (budget 6 MB per song). Banks larger than PSRAM work – the 7 MB limit is gone (GeneralUser-GS,
31 MB, tested on the host). Over budget the synth keeps only the velocity layer holding 100, then one zone per
key; if it still does not fit the song shows "Song needs too much sample data". New `otr_fx`: Freeverb-style
reverb and a chorus as mono send effects, per channel via CC91/CC93 (GM defaults 40/0), on at 50 % (NVS, no UI
controls yet). Host-measured: 0.1–0.8 MB per song with 2–4 MB GM banks, 3.5–4.8 MB with GeneralUser-GS (two of
five test songs do not fit); selective output is bit-identical to a full load. Selective loading idea from
copych/ESP32_SF2_Sampler_Synthesizer (MIT). Same partitions → plain OTA. **Not hardware-tested yet.**
v0.13.1 – **karaoke in landscape + multiple SoundFonts**: the karaoke module turns the display to
landscape (480×320, LVGL software rotation in the flush, touch mapped by LVGL; portrait and the 180° setting are
restored when leaving) so whole lyric lines fit; list, player and sheets re-laid out for 480 px. Several `.sf2`
files can live in `/otr/sf2`: pick a global default (saved in NVS) from the song list and optionally a per-song
sound bank from the player (saved as `sf2=<file>` in `karaoke.reg`, old lines still valid). The font is reloaded
in the background when a song wants another one (only one font in PSRAM); the active font name is shown. Files
are validated: SF3/compressed, non-RIFF/sfbk and > 7 MB (limit removed in v0.13.2) are rejected with a clear message. Entering karaoke with
sound off asks "Turn sound on?" (yes/no; yes saves the setting). Adventure live view (`/adventure`) now scales to
the browser window: map and info side by side in wide/landscape windows (≥ 800 px), info below the map in
portrait, plus a size selector (fit / small / medium / large, saved in the browser). Same partitions → plain OTA.
**Not hardware-tested yet.**
v0.13.0 – **karaoke mode**: new pure-C++ components `otr_midi` (SMF/.kar parser, lyrics with
syllable timing, melody-track detection, sequencer, per-song registry; 102 host tests) and `otr_synth`
(vendored TinySoundFont, patched for 16-bit samples in PSRAM, float filters, fixed-point mono render and voice
stealing, max 32 voices). A new gold **Karaoke** card in the menu: song list from `/otr/karaoke`, lyrics on the
device with word-by-word highlighting (previous/current/next line), play/pause, seek, tempo 50–150 %, key ±12,
volume, melody on/off (sing it yourself) and a melody-track picker. Tempo, key and melody track are saved per
song in `karaoke.reg` (keyed by CRC32 + size, survives renames). The synth runs in the audio mixer task through
a new external-source hook (dice/adventure music is paused, not lost). A SoundFont (`.sf2`, max 7 MB) is needed
in `/otr/sf2` for sound – without one the lyrics play silently. Same B1 partitions as v0.12.0 → plain OTA.
**Not hardware-tested yet.** Microphone + scoring is planned next ([docs/MUSIC_KARAOKE_PLAN.md](docs/MUSIC_KARAOKE_PLAN.md)).
v0.12.0 – new partition layout **B1**: 2 × 5 MB app slots (OTA) + 5.9 MB FFat (was 2 × 3 MB +
9 MB), and the firmware is now built with size optimisation (`-Os`): 1.77 MB, 34 % of a slot.
**Requires a one-time USB flash of the merged image; FFat is reformatted (players and adventure saves on FFat are
lost).** Not hardware-tested yet.
v0.11.1 – adventure live view: new page `/adventure` shows the running adventure read-only
(canvas map with player, people, items and gates, HUD with energy/lives/keys/gems/items, and the current
dialogue with speaker, full text, reference and choices), fed by a separate `AdvLive` snapshot via
`/api/adventure` (map only sent when its revision changes). Links from the overview and `/game`.
**Not hardware-tested yet.**
v0.11.0 – conversations in the adventure: new pure-C++ component `otr_story` (dialogue
trees, conditions, effects, flags, items, quests; 182 host tests), people on the map (`Obj::NPC`), the
Hit button turns into **Talk** when facing a person, tap a person to walk there and talk, dialogue box
with portrait + typewriter text and up to 4 answer buttons, demo world "Byn" (the village) with three
people. Story state is saved as `.sts` next to the world save. Hardware-tested by Kent: the village and
the dialogues work very well.
Before that (`40ea276`) – touch release filter against double taps, 500 ms
guard on every toggle, new adventure HUD (icon + count rows left, carried items right, quick sound on/off,
zoom in the hamburger menu); not hardware-tested yet. Next: a Bible adventure with conversations
([docs/BIBLE_ADVENTURE_PLAN.md](docs/BIBLE_ADVENTURE_PLAN.md)).
v0.10.0 – adventure control panel without a top bar, half walking speed (300/150 ms), 30° straight joystick
sectors, lava tie-break fix in the Pro pathfinder (bridge bug), SD/boot status on the web overview.
Hardware-tested by Kent (v0.9.0/v0.10.0): sound, SD card, file browser, adventure saves, joystick feel and
speed, diagonal sectors, bridge fix, web SD status, zoom debounce.
v0.9.0 – sound (ES8311, chiptune + WAV), microSD with web file browser, adventure saves on SD and an
analog-style joystick (hardware-tested). v0.8.0 – adventure engine with tap-to-walk, energy/lives,
Minfältet and per-player saves (saves hardware-tested). Earlier: v0.5.6 – 180° screen rotation (setting on device and web; MADCTL MX|MY + mirrored touch),
personal 4-digit player PINs (player file v2 with automatic v1 migration, on-device numeric keypad),
and a new `/play` flow: pick your name, enter your PIN (no shared game code any more; web seats are
bound to an internal session id, with a 5-attempt lockout). The overview page links to Live and Play.
v0.5.6 builds with 0 errors / 0 warnings and passes the host tests, but is **not yet tested on
hardware** (the rotation via MADCTL in particular). v0.5.5 web play, v0.5.0's RTC and sprite dice
animation and v0.2.0 are hardware-verified. See [ROADMAP.md](ROADMAP.md).
