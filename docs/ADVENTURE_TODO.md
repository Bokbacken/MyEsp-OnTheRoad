# Adventure: arbetsplan och återstart av session

> v0.26.117: ESP32-S3 stöds inte längre; kvarstående S3-kontroller är inaktuella.

## Börja här i en ny session

Repository: `Bokbacken/MyEsp-OnTheRoad`. Läs detta dokument, därefter
`ADVENTURE_MULTIMAP_FORMAT.md`, `AUTHORING_ADVENTURES.md` och
`ADVENTURE_AUTHORING_QUICKSTART.md`. Kontrollera aktuell `main`, öppna PR:er
och deras faktiska innehåll innan du fortsätter. En mergad äldre PR betyder
inte att senare commits på samma branch också finns i `main`.

Detta dokument är projektets beständiga checklista. Uppdatera det i samma
PR som arbetet, med vad som är implementerat, publicerat och hårdvarutestat.
Ocheckade punkter är inte färdiga. Spara kod och testbanor på en pushad
branch och öppna PR för granskning; enbart agentens arbetskopia är inte
åtkomlig för användaren via GitHub. Ändra inte skyddad `main` direkt.

Användaren arbetar via GitHub och provar firmware och testbanor på ESP32-S3.
Varje ny firmwareleverans ska ha en unik patchversion. Testbanor med
instruktioner ska ingå i `sdcard_bundle/otr/adventure/`.

### Verifierad utgångspunkt 2026-10-31

- Aktuell `main` är firmware `0.23.4`; PR #37 med storyförändringar och
  Motoräventyret är mergad. Den äldre noteringen nedan beskriver statusen vid
  skrivdatumet och bevaras som historik.
- Editorleveransen föreslår `0.23.5`; CI och fysisk S3/P4-provning redovisas
  separat, utan påstående om hårdvarutest.
- Punkterna PR #13–#18 nedan är verifierade noteringar från 2026-10-29, inte
  påståenden om dagens status.

- PR #13: skridskor, tre giftterränger, färgade Sokoban-lådor/plattor och
  kartgrupper med AND-villkor för spak och platta.
- PR #14: sugpropp som drar objekt samt patrull- och jagarfiender.
- PR #15: manuella, SHA-låsta S3-releaser.
- PR #16: Karaoke-volymreglage och kalibrerad batteristatus.
- PR #17: synk av authoring-dokumentationen.
- PR #18, mergad: egna resurser, Resursprovet och firmware `0.21.2`.
  Användaren har provat Resursprovet på ESP. Flerkartsdokumentet beskriver
  fortfarande framtida funktionalitet, inte implementerat runtime-stöd.
- Volymknappens faktiska utseende och batteriindikatorns layout behöver
  ytterligare korrigering trots PR #16.

## I. Flerkartsformat och runtime

Historisk leverans: `feat/adventure-multimap-portals`, PR #19, firmware
`0.21.3`. Vid noteringen var kod och testbanor pushade men ännu inte mergade.
PR #19 är nu mergad till `main`. Kodversion `084ae6e` byggdes med ESP-IDF
6.1 för ESP32-S3 i Actions-körning `40874166116`; följande
checklisteuppdatering ändrar ingen firmwarekod.
Själva planen publicerades separat på `main` via PR #20.

Bekräftade spelregler för denna leverans:

- Blockerad portalankomst avvisar resan; spelaren stannar på källkartan
  och får ett meddelande. Ingen reservposition väljs.
- Energi-/livregler hämtas från huvudkartan och aktuella värden är
  gemensamma. Portalresa ger ingen påfyllning.
- Bara aktiv karta tickar fiender och timers. Portalresan kostar ingen
  extra tur.

- [x] Lås och dokumentera runtime-reglerna och kapacitetsgränserna.
  Högst fyra kartor och 64 KiB källfil. Savebuffer 459 674 byte i PSRAM.
- [x] Stöd `@map` för huvudkarta, `@map N` för extra kartor och explicit
  kartval enligt formatspecifikationen. Utelämnat kartval betyder alltid
  huvudkartan, aldrig senast deklarerad eller aktiv karta.
- [x] Kartlokala grupper, regler, resurspickups, NPC:er och fiender;
  filgemensamt inventory och storytillstånd.
- [x] Bevara kartornas ändringar vid återbesök utan att dubblera inventory.
- [x] Kartmedvetna checkpoints och beständig save/restore.
- [x] Avvisa saknade kartor, felaktiga referenser och kapacitetsöverskridanden
  med begripliga fel. Bevara gamla enkartsäventyrs beteende.

## II. Portaler, destinationer och spelbar leverans

### Framtida äventyr inom befintlig motor

- [ ] Indiana Jones-inspirerat äventyr med återanvändbara banobjekt:
  rullande stenbumling som hot/fälla, avgrunder eller floder och möjliga
  sätt att ta sig över med piska eller pogo. Återanvänd befintliga rörelse-
  och objektregler där det går; begränsa motorändringar till små, generella
  tillägg. Kullalabyrint kan också utforskas som ett separat spelläge med
  egna rörelseregler, utan att ersätta det rutbaserade äventyret.

Genomförs tillsammans med I så flerkartsstödet går att prova på ESP.

- [x] Filunika namngivna destinationer och portaler inom/mellan kartor.
- [x] Dialogstyrd förflyttning använder samma destinationsmodell.
- [x] Skydd mot omedelbar portalstuds, även efter save/restore och respawn.
- [x] Definierat beteende vid dynamiskt blockerad ankomst; inga tysta
  reservpositioner och inga raderade/flyttade objekt för att lyckas.
- [x] Reserverad HUD-remsa ovanför kartan; kartan ska inte döljas av HUD.
  Implementerad som 48 pixlar med titel och en delad rad för extra info.
  Automatisk layoutkontroll klar; fysisk ESP-verifiering återstår.
- [x] Testäventyr på SD med hemlig karta, returresa, lokala grupper,
  flyttade objekt, resurser, checkpoints och spara/ladda.
  `sdcard_bundle/otr/adventure/multimap_portals/`.
- [x] Testinstruktioner och uppdaterade authoring-exempel.
- [x] Relevanta automatiska tester, firmwareversionsbump och publicerad PR.
  Multimapkontroller, ASan/UBSan, tidigare resurser och SD-sessioner samt
  Adventure/Karaoke-layout är kontrollerade. Slutligt firmwarebygge ska
  avse PR:ens senaste SHA, inte en äldre grön commit.
- [x] Slutlig ESP-IDF-byggkontroll för implementationen i PR #19:
  `084ae6e`, Actions `40874166116`.
- [ ] Användarens verifiering på ESP32-S3.

## Småfixar i samma leverans

- [x] Karaoke: mindre, tydligt rektangulär volymknapp i den verkliga
  renderingen, inte bara ändrade stilvärden. Behåll fungerande touchyta.
  LVGL:s ritrektangel är 30 × 14 pixlar, touchytan minst 52 pixlar bred.
- [x] Karaoke: batteriprocent inne i batterisymbolen, ingen procenttext
  bredvid. Behåll indikatorns nuvarande yttermått och procentstyrda färg.
  Hela indikatorn är fortsatt 62 × 32 pixlar. ESP-verifiering återstår.

## III. Story-styrda kartförändringar

- [x] Begränsade `world tile map=N x y id`- och
  `world object map=N x y id`-effekter med explicit målkarta; endast
  allowlistade befintliga terräng-/objekt-ID:n kan användas.
- [x] Avvisa ogiltiga kartor/koordinater/ID:n samt rutor med spelare, aktör,
  objekt, dold skatt, portal eller destination. Avvisad story-effekt ändrar
  inte storyinventarium/flaggor; dialogen visar ett fel i stället för att
  fortsätta som om ändringen lyckades.
- [x] Testa aktiv och ännu obesökt karta, återbesök, save/restore, checkpoint,
  restart, misslyckad/upprepad dialog samt kampanjens bro- och nyckeländring.
- [x] Dokumentera syntax, ID-listor, säkerhetsregler och kvarvarande
  avgränsningar i authoring/Quickguide och leverera Motoräventyret med
  produktionsmotortrace.
- [x] **Hårdvara, ägarrapport 2026-10-31:** hela Motoräventyret och
  story-styrda kartförändringar provade på ESP32-P4; ägaren bedömer att
  det räcker för denna leverans.
- [ ] **Hårdvara:** prova kampanjen på ESP32-S3.

## IV. Legend och authoring-underlag inför editorn

- [x] Visa statiska äventyrsomslag från `@about cover` / `cover.image` på
  menyernas äventyrskort; begränsa till 32×32 PNG ≤16 KiB, standardikon och
  tydlig varning vid saknad/ogiltig angiven bild. Se
  [authoringreferensen](AUTHORING_ADVENTURES.md#3-about--det-sd-menyn-visar).
- [ ] Hårdvaruverifiera omslag, fallback och varning på ESP32-S3 och ESP32-P4.
- [x] Slutför legendstöd där editorns palett behöver det (palett och legendhjälp i kartvyn).
- [x] Synka feature-gap-listan, authoring och Quickguide med det nya
  storystödet och Motoräventyrets levererade syntax.
- [ ] Håll koordinatlistor, mörkerrektanglar och andra funktioner åtskilda.
- [ ] Produktionsparser-/loadertesta dokumenterade exempel och referensbanor.

## V. Editorbackend på ESP32

- [x] Återanvänd SD-filhantering, sökvägskontroll och befintligt skrivskydd.
- [x] Validera hela `.adv`-källan med produktionsparser, storyvalidator och
  world-loader för varje intern karta.
- [x] Visa parserns radfel och kart-ID för motorfel.
- [x] Kontrollera parserns referenser/kapaciteter och säkra
  portal-/destinationsrutor via motorn.
- [x] Spara genom filhanterarens temporärfil/atomiska installation efter
  validering och uttrycklig bekräftelse av ersättning.
- [ ] Kontrollera bildfilers existens/format och visa kolumn/kartruta direkt
  i editorn.

## VI. HTML-editor

- [x] Hostas från inbäddade flash-assets på ESP32.
- [x] Läsa/redigera/spara befintliga `.adv`-filer på SD i källtextläge.
- [x] Skapa nya `.adv`-filer direkt i editorn (mapp/filnamn, titel, storlek; skriver aldrig över), lägga till kartor, ändra kartstorlek (högst 128×128) och zoom.
- [x] Kartflikar, rityta, palett (terräng, objekt, NPC-siffror, legend- och
  resursglyfer), flytta/sudda/plocka och editorintern ångra.
- [x] Visa dolda koordinatlager: skatter, fiendestarter, portaler och
  ankomstpunkter med bilder, antal och koordinatlista. Visningen ändrar inte
  placeringar och simulerar inte story-styrda ändringar.
- [x] Legendhjälp (skapa/ändra/ta bort `@legend`, glyfförslag, användning och
  odefinierade glyfer) och mörkerrektanglar; grupp-koordinater följer flyttade
  rutor.
- [x] Växla mellan bildsymboler och teckenglyfer med bibehållna kartfärger;
  visa och redigera gruppkoordinater/mörkerområden, samt redigera textavsnitt
  direkt från kartvyn. Automatisk zoom anpassar sig till tillgänglig bredd.
- [x] Bildläge och palett använder exporterade enhetssprites; resursers egna
  `bitmaps/`-bilder visas med enhetens formatgränser och gul påse som reserv.
- [x] Skapa guidade textavsnitt, med formulär för `@node`-talare, repliker och
  länkade val. Noden behöver fortfarande granskas och produktionsvalideras.
- [x] Grafisk placering av skatter med föremåls-/mängdval och upprepade
  kartklick; befintlig syntax, kommentarer och kartavgränsning bevaras.
- [ ] Grafisk redigering av resurser, fiender, NPC-placering, destinationer,
  portaler, `@andgate`, rutor för spakar/tidsgrind och story.
- [x] Textläge som behåller kommentarer och okänd syntax vid öppna/spara.
- [x] Visa valideringsfel med rad från parsern och kart-ID från motorn.

## VII. Provspelning och slutverifiering

- [ ] Provspelning av separat testkopia i riktig motor utan att skriva över
  ordinarie sparläge.
- [ ] Hela flödet öppna → redigera → kontrollera → provspela → spara på S3.
- [ ] P4-bring-up och motsvarande verifiering när hårdvaran finns.

## Avgränsningar och leveranslogg

Ingen generell undo planeras: sugpropp och omstart är avsedd pusseldesign.
Validering ska skilja säkra fel från varningar och får inte lova att alla
syntaktiskt giltiga pussel är lösbara. Crafting, gravitationsblock, rörliga
plattformar och andra nya mekaniker ingår inte i första editorleveransen.
Mät och begränsa minnesbehovet; allokera inte obegränsat många kartor.

| Datum | Leverans | Verifiering/status |
|---|---|---|
| 2026-10-29 | Plan återställd efter tappad session | Utgångspunkt: PR #18, `0.21.2`. I+II och småfixar beställda. |
| 2026-10-29 | I+II och UI-fixar i PR #19 | Kod och testbanor pushade. Slutlig kodversion `084ae6e` byggd med ESP-IDF 6.1; fysisk ESP-verifiering kvar. |
| 2026-10-31 | PR #19 finns på main; storyförändringar och Motoräventyret | PR #19 bekräftad mergad. Motoräventyret/storyförändringar levererade i v0.23.4; ägaren har provat hela leveransen på P4. S3-verifiering återstår. |
| 2026-10-31 | Editor steg 1: källtextläge och produktionsvalidering | Öppna/redigera/validera/spara befintliga SD-äventyr på `/adventure-editor`; visual editing och hårdvarutest återstår. |
| 2026-10-31 | Editor steg 2: grafisk kartvy, legend- och områdeshjälp | Kartflikar, palett, rita/flytta, legendhjälp och `@dark` på `/adventure-editor`; Node-tester kör alla 63 `.adv`-filer utan ändring. Firmware-CI och fysisk test av kartvyn kvar. |
| 2026-10-31 | Editorgranskningens åtta kodfixar | Textredigering bevaras, tomma kartor faller tillbaka till textläge, legendposter kan ändras och gruppkoordinater/kommentarer hanteras vid kartredigering. Riktade Node-tester passerar; fysisk S3/P4-verifiering återstår. |
| 2026-10-31 | Editor: enhetssprites, egna resursbilder och guidade noder | Bildläge använder exporterade enhetssprites och äventyrsmapparnas giltiga resurs-PNG; avsnittsformuläret skapar grundläggande `@node`-dialog. Riktade Node-tester och inbäddade asset-kontroller; fysisk S3/P4-verifiering kvar. |
| 2026-11-01 | Editor: nya filer, kartstorlek, 128×128 | Maxkarta höjd från 80×80 till 128×128 (World ≈181 KB, Planner ≈640 KB i PSRAM, live-JSON 96 KiB), menyknappen utan "(test)". Node- och värdtester samt CI; minnesbeteende och editorn på S3/P4 är inte hårdvaruprovade. |
| 2026-10-31 | Ägaren har testat grafiska editorn på P4 | Efter USB-återställning rapporterar ägaren att kartvyn ser bra ut och fungerar. Detta verifierar inte S3 eller maxkartans minnesbelastning. Nya koordinatlager återstår att hårdvarutesta. |
| 2026-11-02 | Statiska `@about`-omslag i äventyrsmenyn | `cover`/`cover.image` visas som PNG på äventyrskort; saknad/ogiltig angiven bild får standardikon och loggvarning. Värdtestets produktionskodkontroller passerar; LVGL-layoutbygget och fysisk S3/P4-verifiering återstår. |

## VIII. Chip's Challenge-modul (CCLP/DAT)

Egen ren C++-modul (inte `otr_engine`) som läser DAT-nivåfiler och spelar dem med MS-reglerna.
Originalets CHIPS.DAT får inte bundlas; community-set (CCLP) läggs på SD-kortet och licensen
kontrolleras per set. Egna sprites, inget GPL-kopierat (clean-room från publicerad filspecifikation).

- [x] Etapp 1a: DAT-läsare `main/cc_dat.*` (lager med RLE, titel, hint, lösenord, fällor, kloner, monsterlista) + värdtest `tests/test_cc_dat.cpp`.
- [x] Etapp 1b: spelkärna `main/cc_game.*` (Chip, väggar, tunna väggar, dörrar/nycklar, stövlar, chips, uttag, block, vatten/eld/bomb, dolda väggar, hint, exit) + värdtest. Block i vatten/eld är overifierat mot originalet.
- [x] Etapp 1c: LVGL-vy (`main/ui_chips.*`) med 9x9-vy, tryckstyrning, egna enkla ritade rutor (inga sprites än), nivåfil `/sdcard/otr/games/chips/level.dat` (flyttad till spelbiblioteket i 0.32.2: `/games/<kategori>/chips/`), post i tidsfördriv-menyn (v0.26.92). Ej enhetsprovad.
- [x] Etapp 1d: joystick som i äventyret + tryck-för-att-gå med kortaste säkra väg (`Cc::Game::nextStep`, värdtestad) (v0.26.94). Ej enhetsprovad.
- [x] Etapp 2: tickloop (20 ticks/s), tidsgräns och nedräkning på banan (v0.26.95). Ej enhetsprovad.
- [x] Etapp 2b: egna detaljerade sprites (`main/ui_chips_art.*`, 32-rutnät; Chip i fyra riktningar, monster, nycklar, stövlar, is, kraftfält m.m.) som kan ersättas med PNG-filer, och flera nivåset (`main/cc_sets.*`, värdtestad): mapp per set med valfri `pack.txt`, lösa `.dat` listas också (v0.26.96). Ej enhetsprovad.
- [x] Etapp 3: monster (alla nio sorter), kloningsmaskiner, fällor, knappar (grön/röd/brun/blå) och teleportar i `main/cc_game.*` (värdtestat, v0.26.97). Ej enhetsprovad; teleportens exakta utgångsregler och monsterhastighet (0,2 s) är förenklade jämfört med originalet.
- [x] Etapp 3b: ljud (originalets WAV-filer i <set>/sounds/ med originalnamn, inbyggda reservljud) och BMP-tileset (	iles/tiles.bmp + 	ileset.txt) i main/cc_bmp.*, Sound::sfxOriginal, Audio::setSoundDir (v0.26.98). Ej enhetsprovad; filnamn→händelse är gissat och BMP-layouten ej provad mot originalet. MIDI (CHIP01/02.MID) återstår.
- [x] Etapp 3c: MIDI-bakgrundsmusik (<set>/sounds/CHIP01/02.MID, Yamaha_XG_Sound_Set.sf2) via Karaoke::openWithFont (v0.26.99). Av/på-knapp för musiken i set-listan (v0.26.106). Ej enhetsprovad.
- [x] Etapp 4: is (med hörn), kraftfält (även slumpmässigt), tjuv, engångsplattor, grus och block som krossar monster (v0.26.100). Hörnriktning och glidhastighet är tolkade och ej provade mot originalet/enhet; blå block-/kraftfältsregler i detalj (t.ex. monster på is, block på kraftfält) återstår.
- [x] Etapp 5a: framsteg per nivåset (main/cc_progress.*, värdtestad): högsta upplåsta bana, bästa tid och poäng sparas i <fil>.dat.progress bredvid nivåfilen; set startar på högsta upplåsta bana; banlistan (knapp i spelhuvudet) visar upplåsta banor med lösenord och bästa poäng och hoppar till vald bana (v0.26.107). Poäng = 500 x banans nummer + 10 x sekunder kvar (förenklad, ej originalets formel). Ej enhetsprovad.
- [x] Etapp 5b (0.26.116): knappen Lösenord i banlistan låser upp och startar bana via lösenord (Cc::Dat::findPassword, värdtestad). Ej enhetsprovad.
- [ ] Poäng per spelare (kräver spelarbegrepp i Chips; ej påbörjat).
- [ ] Ingen enhetsverifiering gjord; endast värdtest.

## IX. Z-machine (Infocom/Inform-textäventyr) - BORTTAGEN i 0.26.160

Beslut (ägaren, 2026-12-18): Z-machine och Arcade togs bort när Äventyr-hubben (Chip's, BASS, Loom i spelläge) infördes. Texten nedan är historik.

Tredje spelmotor: Frotz-baserad tolk för fria textäventyr (.z3/.z5/.z8) på SD-kortet i `/otr/zcode/`. Spel medföljer inte i firmware; Lost Pig saknar tydlig omdistribueringslicens.

- [x] Etapp 1 (0.26.114): tolkkärna i `components/otr_zcode` med värdtest (`tests/test_zcode.cpp`, kräver en story-fil). Inte hårdvarutestad.
- [x] Etapp 2 (0.26.115): spelväljare, rullande textvy, verbknappar, `Skriv` med tangentbord, ångra, spara/ladda (`main/ui_zcode.cpp`). Ägarprovad på P4 med Lost Pig: startade och såg ut att fungera (spara/ladda och tangentbord ej särskilt bekräftat).
- [ ] Etapp 3: ordkomplettering från spelets ordlista, kompassgrafik, statusrad separat, rensa text vid många sidor.
- [ ] Välj ett fritt licensierat spel att kunna bunta med SD-paketet.
- [ ] Hårdvarutest på S3 och P4 (minne, SD-läsning, spara/ladda).

## X. Beneath a Steel Sky (ScummVM)

Sparning (0.26.129, ej verifierad på enhet): spelarval först, per spelare/gäst under \/sdcard/otr/bass/saves/\, 6 platser + autospar (var 5:e minut, vid avslut, laddas vid start), ScummVM-format rev 6. Se \components/otr_sky/port/sky_save.cpp\.

Se `docs/SKY_FEASIBILITY.md`. Speldata (`sky.dsk`, `sky.dnr`, `sky.cpt`) ligger i `/sdcard/otr/bass/` och medföljer inte.

- [x] Etapp 1 (0.26.118): `components/otr_sky` (ScummVM-delmängd + portlager), menykort under Fritid, touch som mus (tryck = vänsterklick, håll 500 ms = högerklick), Tillbaka. Endast CI-kompilerad och värdtest av touch-mappningen (`tests/test_sky_touch.cpp`); **inte hårdvarutestad**.
- [ ] Hårdvarutest på P4: start, SD-läsning, bildfrekvens, stack/minne, omstart efter avslut.
- [x] Ljud: effekter, tal, inställningar och GM-musik via SoundFont-synten (v0.26.134, ej enhetsprovad).
- [ ] Intro, kontrollpanel/spara-ladda, språkval.

## Spelbiblioteket: SCUMM-flytt

- [x] Indy 3/4 flyttade till biblioteket (0.32.3): `type=scumm`, `engine=indy3|indy4`, data och `saves/` i spelmappen. Ej hårdvaruverifierat.
- [ ] Övriga SCUMM/AGI/SCI-spel (Loom, Monkey 1/2, Tentacle, Zak, SQ, PQ, LB, MH, Gold Rush, Dr Brain, Sky) flyttas; motorerna finns redan i `UiLoom::showLibrary`, Sky saknas.

## Y. Loom och Day of the Tentacle (SCUMM, förstudie)

- [ ] Förstudie klar (skrivbordsstudie, ingen kod): se `docs/SCUMM_FEASIBILITY.md`. Nästa steg: värdprototyp av beskuren `engines/scumm` (Loom CD först), mät kod, heap och rumsladdning.
- [x] Värdprototyp klar: Loom CD kör i äkta SCUMM-motor på x86 och ritar svårighetsmenyn.
- [ ] Etapp 1 (0.26.136): `components/otr_scumm` (v4-motorn), menykort "Loom", pekare/skip/paus. Tyst, inga sparningar. CI-kompilerad endast; **inte hårdvarutestad**, appstorlek och heap omätta.
- [ ] Etapp 2 (0.26.147): sparning/laddning (6 platser, saves/loom.sNN), anteckningsbok för fyra-tonsutkast (manuell: 'spara senaste 4 toner') och volyminställning (utan effekt före ljud). CI-kompilerad endast; **inte hårdvarutestad**. Etapp 3 (0.26.148): CD-musik ur Track1.ogg via stb_vorbis (CI-kompilerad, **inte hårdvarutestad**; effekter/tal ej undersökta).
- [ ] Spelläge (0.26.152): Loom och Sky startar om i ett nätverkslöst läge (flagga i NVS, se docs/GAME_MODE.md) och startar om till normalläge vid avslut. CI-kompilerad endast; **inte hårdvarutestad** – mät heap-raden game mode ... i loggen och kontrollera att DMA-minnet räcker, att Loom startar efter omstart och att avslut ger normalläge igen.
- [ ] Etapp 2: sparning/laddning och inställningar. Etapp 3: CD-ljud ur `Track1.ogg` (stb_vorbis). Etapp 4: DOTT (v6, tal ur `monster.sof`, MIDI via GM-synt).
- [ ] Ägaren bekräftar filförteckning för Loom CD och DOTT CD (`*.LFL`, `*.000/001`, `monster.sou`).

## Z. Space Quest I och II (AGI, via otr_scumm)

- [x] SQ1 (0.29.19-0.29.23, PR #173): AGI-motorn i `components/otr_scumm`, data i `/otr/sq1/`. ?garen har bekr?ftat bild, tangentbordsinmatning och ljud (PCjr-emulering) p? enheten. Inte rapporterat: piltangenter, spara/ladda, tangentraden och l?nga sessioner.
- [x] SQ2 (0.29.24, PR #174): samma v?g, data i `/otr/sq2/`. ?garen har meddelat att bygget fungerar ("gr?n"). Tolkversion 2.936 (2.0F) antagen; om n?got beter sig fel ?r det f?rsta misst?nkta.
- [ ] Verifiera piltangenter, spara/ladda och tangentraden i SQ1/SQ2.
- [ ] Ta bort diagnosraden `agi: room N lit L` n?r den inte beh?vs l?ngre.
- [ ] Zak (FM/Euphony-ljud, 0.29.15-0.29.18) ?r fortfarande inte bekr?ftat p? enheten; ta bort kvarvarande Zak-diagnostik (`zak snd`, `towns: start sound`).
- [ ] N?sta: SCI-spel (PQ1 EGA f?rst, d?refter SQ3+/SQ4-SQ6/PQ2-PQ4), sedan MegaZeux.
- [ ] Onskelista: Gold Rush (Steam, RPG Maker MV, 2D point-and-click) kan inte koras av ScummVM-motorn. Layouten liknar MegaZeux; utred en egen/RPG Maker-liknande runtime tillsammans med MegaZeux-stodet. (Sierras AGI-Gold Rush! gar att lagga till som PQ1 om DOS-filerna finns.)
- [ ] Onskelista: SoundFont-musik (otr_synth/TinySoundFont, /otr/sf2) som MIDI-drivrutin for spelmotorerna. Forst SCUMM (MI1, MI2, Indy 4, DOTT, Loom), sedan SCI-spel med General MIDI-spar. AGI har ingen MIDI. Installning per spel: original/FM eller SoundFont; PSRAM/CPU-belastning ska matas pa hardvara.

## AA. Commander Keen 1-3 (CloneKeen) och framtida spel

- [x] Keen 1-3 via CloneKeen 8.4 (0.30.1, ej verifierat pa hardvara): data i /otr/keen1..3/, se docs/KEEN.md.
- [ ] Verifiera pa enheten: bild, tangent- och multitouch-knappar, ljudhastighet, bildfrekvens, spara/ladda, avslut.
- [x] Keen 1-3 verifierade av agaren (0.30.1x): start, grafik, ljud, OTA till ota0/ota1, Spara/Ladda-menyn nas (0.30.12). Textinmatning av sparnamn fungerar inte annu; OTA via PSRAM-ring (0.30.9) ar jamnare utan timeouts, samma totaltid.
- [x] Chip's Challenge flyttat till spelbiblioteket och joystick for DOS-spel (`joystick=`, `joy.*`) i 0.32.2, ej enhetsprovat. Flytta `/otr/games/chips` till `/games/<kat>/chips/` med `game.ini`.
- [x] Agarbekraftat (0.32.2): Chips fran `/games/puzzle/chips/` fungerar (inga knappandringar); `fix=ega64` loste saknade/svarta farger i Keen 4, 5, 6 och Keen Dreams. Joysticken ar annu inte rapporterad som provad.
- [x] Keen 6: frageskydd ("creature question") borttaget med uppackad, patchad EXE (se docs/KEEN.md); fungerar enligt agaren.
- [ ] Portrattlage (stalldt skarm) for DOS-spel, som Chips har; Chips ar det enda spelet som spelas stående idag.
- [ ] Joystick: grafisk placering i webbeditorn; analog spelport (201h, `joy.mode=gameport`).
- [ ] Keen: Space/Ctrl-val i menyn och sparnamn (textinmatning).
- [ ] Keen Dreams (separat motor) och Keen 4-6 (CloneKeen stodjer dem inte).
- [ ] The Incredible Machine via DOS-emulator (0.30.13, docs/DOS_EMULATOR.md): host-test OK (titel och Puzzle 1), ej testat pa P4. Verifiera: start, MIPS/hastighet, touch som mus, hogerklick (R), ljud, Esc/avslut. Senare: optimera planar-skrivningar, bottenremsan, BLE-tangentbord (MX Keys Mini, bara i spelläge).
- [ ] BLE-tangentbord/mus i spelläge (MX Keys Mini): steg A (0.30.17) = C6-firmware byggs med BLE-controller (HCI över SDIO/VHCI), ej verifierat. Agaren uppdaterar C6 med nya host_fw.bin och kontrollerar att WiFi, filöverföring och OTA fungerar som förut. Ägaren har flashat BT-bygget av host_fw.bin (C6 uppdaterad med 0.30.20-fixen). Steg B (0.30.22): NimBLE-host + scan-knapp i Administration (ej verifierat; kontrollera minnesraderna "ble: mem ..." i serialloggen, och att Wi-Fi fortfarande fungerar efter BT-start). Steg C (0.30.23): parning (lösenkod visas, skrivs på tangentbordet) i skanresultatet, bond i NVS, auto-anslutning i TIM och HID->XT-mappning, agar-verifierat med Lenovo YB9 KB (parning, auto-anslutning, WiFi fungerar efter BT). 0.30.24-0.30.26: tangentbord i Keen + testdialog i Admin; 11-byte-rapporter fixade i 0.30.26 och agaren bekraftar att Keen (inkl. cheat codes) fungerar. TIM visar ingen tydlig effekt (musstyrt). Shift och Ctrl verifierade av agaren (aA1! och Keen-styrning). 0.30.38: tangentbord i parserspelen (SQ1-5, PQ1-3 m fl), ej verifierat pa P4. Kvar: D mus-HID, tangentbord i alla textfalt (LVGL).
- [x] C6-uppdatering (Host-radio) fungerar igen (0.30.20): felet var att Wi-Fi-uppladdningen och SDIO-skrivningen till C6 kördes samtidigt (ESP-Hosted RPC `no response`/`tx_bytes rc=-1`); bilden buffras nu i PSRAM innan den skrivs. Ägaren verifierade: 1415600 B på ca 12 s, host=3.1.0 coprocessor=3.1.0 (match).
- [x] Uppdateringsläge (0.30.19): lean boot med bara Wi-Fi, webb och OTA-uppladdning; knapp på Wi-Fi-skärmarna och startskärmen. Ägaren: C6-OTA föll även här innan 0.30.20. Knappen flyttad till Administration-sidan i 0.30.21 (ej verifierat på hårdvara).
- [ ] Lemmings (senare). Micro Machines hoppas over.
- [ ] Startmenyn: kategorier/underkategorier (Aventyr / Plattformsspel / Pussel och kort / Verktyg, samt senast spelade).
- [ ] Cosmos Cosmic Adventure 1-3 via DOS-emulatorn (0.30.80, mapparna cc1-cc3, COSMOn.EXE): EGA-läge 0Dh med pel panning, host-test OK, CC1 startar på P4 (0.30.80, ägarrapport): PC-högtalare och tangentbord fungerar, men delar av grafiken och hint-text var svarta. 0.30.81: DAC 8-15 får VGA-standardfärger och Keen-lik touch med fuskknappar (ej verifierat på enhet). Kvar: ljud (MPU-401 till SoundFont, SB16, OPL), timer, INT10/1130-typsnitt om det behövs.
- [ ] SD-logg (otr_log): kraschboot saknas (t.ex. #580 mellan två `reset: panic`) eftersom RAM-ringen skrivs till SD bara var 2:a s. Åtgärder att utreda: flusha ringen i panik-/shutdown-hanteraren, boot-nummer + enhets-ID i `SD attached`-raden, större FILE_COUNT/FILE_MAX. Oförklarat: boot-numren i otr_0/1/2 går bakåt (581 -> 116 -> 95) trots samma enhet och kort; troligen nollställd boot-räknare (NVS) efter omformatering av intern flash, ej verifierat. Relaterat: `/ffat` FILESYSTEM_CORRUPT (256 av 258 rotposter ogiltiga) sågs första gången i boot #556 (v0.30.70), uppstod mellan boot #198 och #555, orsak okänd.

## AB. Spelbibliotek (kategorier, `game.ini`, `.opt`)

Design: [GAME_LIBRARY.md](GAME_LIBRARY.md). 0.30.138 innehåller tolkare, skanning, meny och start samt layout i `game.ini`. Owner-rapporterat: CC1 och Tim fungerar som före, menyn fungerar; CC2/CC3 och egna `button=`-layouter ej provade. Loggar i `docs/perf-logs/` (CC1 2.8 MIPS, Tim 1.4 MIPS median). Nästa bygge blir 0.31.1.

- [x] Tolkare för `category.ini`/`game.ini` med värdtester (inkl. `aspect`, `margin`, `button`, `layout`).
- [x] `GameLibrary`-skanning, kategorimeny, spellista, ny startväg (sökväg i bootflaggan). Omslag (`cover.png`, valfria `cover2..6.png` som animation) visas i menyn (0.32.15, ej hårdvaruverifierat).
- [ ] Hårdvarutest av biblioteksmenyn och layouten (Tim: mus, Cosmo: knappar) på 0.30.138.
- [ ] Tim och Cosmo flyttas till `/sdcard/games/dos/<spel>/`; hårdkodade optimeringar till `.opt` (JSON).
- [ ] Nya DOS-spel i samma kategori (Crystal Caves, Captain Comic m.fl.); CC2/CC3 spinn-hopp (0.30.137) väntar på hårdvarutest.
- [ ] Webbeditor för `.ini`/`.opt`/text under Files, med hjälpschema.
- [ ] SCUMM-spelen flyttas över ett i taget (ligger kvar i fasta Äventyr-menyn tills dess).
- [ ] Chip's Challenge och övriga inbyggda spel som `type=esp`.
- [x] Owner-rapporterat (0.30.138): Captain Comic 1 och 2 startar och har ljud (troligen PC-speaker); Jill of the Jungle startar och går att spela i EGA. Jills startmeny och Comic 1 är textskärmar som var svarta innan textläget.
- [ ] Textläge 00-03/07 (0.31.1, `Dos::renderText`, 8x16-font): hårdvarutest med Jills meny och Comic 1.
- [ ] Fler grafiklägen enligt tabellen i `docs/DOS_EMULATOR.md`: CGA 04-06, EGA 0Eh/10h, Mode X (Jill i VGA visar åtta miniatyrer idag). SVGA/VESA och PC-98 utanför.
- [ ] Lemmings (DOS, `args=/e`): 0.32.28–0.32.31 lade till `args=`, INT 21h/1B-1C, EGA-läge 10h (titelbild), text i grafikläge och `pointer=off`. Ej hårdvaruverifierat; färgavvikelser i gameplay ej undersökta. 0.32.42: tomma panelikoner löstes (INT 10h bit 7 respekteras i planläge); ägaren bekräftar att ikonerna syns. Kvar: logg-nivåer i game.ini (`log=off|basic|debug`).
- [ ] Arkanoid (1988) och Arkanoid II (DOS, 0.32.52): INT 21h/4Bh med kvarliggande förälder, 	ick-wait-loop i .opt, exempelmappar i docs/dos-ini/. På PC-värden startar och kör båda (Arkanoid II med rgs=EAM). Väntar på test på enheten (hastighet, knapparna E/M/K/Space resp. N/Y/Space).
- [ ] Lemmings 2 (L2-FIX) går inte: kräver SVGA/VESA 256 färger och troligen 386/XMS (ägarens DOSBox-X-konfiguration: `machine=svga_s3`, `memsize=8`, `cycles=10000`). Utanför emulatorns 8086/186-kärna och 1 MB; ingen plan. INT 25h/26h returnerar fel (0.32.31).
- [x] Joystickens mitt-/nollläge (`joy.center`, 0.32.24) och rutnätsredigerare i webbeditorn (en tangentruta per riktning). Ej hårdvaruverifierat.
- [ ] Analog joystick (A1/A2 och flera knappar via spelport 201h) som alternativ till den digitala; väntar. Defender kan hantera analog styrning och är ett bättre val än tangentstyrning, men spelet är svårspelat och skjuts upp.
  - Design: spelporten 201h har fyra axelbitar (monostabil timing: skrivning startar, biten faller efter ett antal läsningar proportionellt mot läget) och fyra knappbitar. Emulera genom att räkna läget (−128…127 från touch eller handkontroll) till antal läsningar/cykler tills biten faller; spelen kalibrerar ofta själva och värdet beror på CPU-hastigheten (`clock=`).
  - INT 15h/84h (BIOS joystick) fanns sedan PC/AT men användes inte allmänt; de flesta spel läser 201h direkt. Lägg till 84h som billigt extra stöd först när något spel anropar den. Uppgifterna är från minnet, ej källverifierade.
  - Webbeditorn har redan Typ-val (analog avstängt) som ska aktiveras; analog ska släcka tangentfälten.
- [ ] Bluetooth-handkontroll (8BitDo Pro 3) som indata till spelen. Se `docs/MULTI_BOARD_TODO.md` (Handkontroll över BLE).
