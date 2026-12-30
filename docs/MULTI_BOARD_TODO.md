# Flera kort: ESP32-S3 + ESP32-P4, arbetsplan och återstart av session

> **v0.26.117: ESP32-S3 (ES3C35P och S3_35B) har tagits bort ur repot.** Projektet är nu enbart ESP32-P4 (P4_43). Punkter nedan som gäller S3 är historik och ska inte åtgärdas.

## Börja här i en ny session

Repository: `Bokbacken/MyEsp-OnTheRoad`. Läs detta dokument och
`docs/Waveshare_ESP32-P4-WIFI6-Touch-LCD-4.3_Hardware_Reference.md`.
Kontrollera aktuell `main`, öppna PR:er och deras faktiska innehåll innan du
fortsätter; en ocheckad punkt är inte klar.

Detta är den beständiga checklistan för stöd för flera kort. Uppdatera den i
samma PR som arbetet: vad som är implementerat, CI-byggt och hårdvarutestat.
Arbete ska ligga på en pushad branch med PR, aldrig bara i agentens
arbetskopia. Ändra inte skyddad `main` direkt.

Användaren arbetar via GitHub, flashar artefakter från GitHub Actions och
provar på båda korten. Varje firmwareleverans får en unik version.

### ESP UI-inställningar och snabbpanel

- [x] Kodnära inventering och stegvis UX-/implementeringsplan finns i
  `docs/ESP_UI_SETTINGS_PLAN.md` (PR #60). Endast planering; ingen firmware
  ändrad.
- [x] Kodverifierad inventering av `AppConfig` (ägare, ESP-/webb-editor,
  aktivering) finns i `docs/UI_SETTINGS_INVENTORY.md`; ägarbesluten
  2026-11-07 är införda där.
- [ ] Karaoke: mät och utvärdera reverb/chorus (CPU/RAM, S3 och P4, per
  SoundFont) innan standardvärden och editor beslutas.
- [x] Karaoke (v0.26.1): separat melodispårvolym och instrumentval/ommappningar per
  kanal. Visa instrumentnamn och låt användaren provspela varje val med låtens
  aktuella SoundFont innan det tillämpas. Namn och ljud kan skilja mellan
  SoundFonts. Visa programnummer 1–128 i UI:t (MIDI-ID 0–127 internt).
- [x] Karaoke (v0.26.1): spara låtinställningar i en separat fil per låt, inklusive
  SoundFont, volymer, sångspår/kanal och instrumentmappningar. Lägg bara till
  låtunika effekter om CPU/RAM-utvärderingen motiverar det. Ingen migrering av
  befintligt innehåll från `karaoke.reg` behövs; allt får börja om. Ett nytt
  centralt register kan fortsatt användas för spellistor och favoriter.
  Formatförslag i `docs/ESP_UI_SETTINGS_PLAN.md`: `<låtnamn>.mid.kcfg` /
  `<låtnamn>.kar.kcfg`, UTF-8 key/value med 1-baserade kanal-/GM-program-ID:n.
- [ ] Karaoke: mät reverb/chorus (CPU/RAM) på S3 och P4 med tydligt angivna
  SoundFonts och representativa låtar innan standardvärden eller eventuell
  global av/på-inställning beslutas. Reverb/chorus har nytillkomna globala
  kontroller och diagnostik i v0.26.0. Delmätning S3 (v0.26.3,
  `4gmgsmt.sf2`, 48 röster, reverb/chorus på 50): hela låten utan hörbara
  avbrott, 71–80 % medellast i toppen, minst 21 kB intern RAM ledigt.
- [ ] Karaoke: editorläge för manuell textsynk mot MIDI-fil, troligen på webben.
- [ ] Bekräfta ljudkontraktet (master mute, separat spelmusik-/SFX-mute och
  karaoke MIDI-kanal) innan metadata-/audioändringar.
- [ ] Implementera i små PR:er: typad settingskatalog, tvånivåers
  porträtt-/landskapspanel, konsekvent navigering och kontextuella
  inställningar utan att förlora aktiv spelsession.
- [ ] TIDIG BESLUTSGATE före touchintensiva spel: separat touchdiagnostik,
  valbar hårkors-pointer och Sudoku-baserade
  9×9-/tangentbordspass med råa koordinater, träfflogg, värmekarta och
  rekommendation av personlig Sudoku-dödzon 0–8 px genom simulering av samma
  rådata (inklusive alternativet 0). Ångra senaste försök, kassera session
  och fråga vid tydlig felträff om den ska behållas eller göras om. Prova
  fysiskt på båda 3,5-tumskorten och avgör uttryckligen vilka touchspel och
  målstorlekar de klarar; jämför med P4. Vänta med touchintensiv spelportning
  tills ägaren granskat och accepterat resultatet. Se UX-planen.

### Uppsamlings-PR utan speländringar, v0.25.15

- [x] Avbryt fil-/mappuppladdning: stoppa kö och aktiva HTTP-anrop; visa
  bekräftat klara filer separat från osäkra pågående utfall. Behåll färdiga
  filer/mappar och befintligt original vid ofullständig temporär uppladdning.
- [x] Avbryt rekursiv radering även på servern, inte bara i webbläsaren.
  Bakgrundsjobb, admin-skyddad status/avbryt och räknare för partiellt resultat;
  redan raderat kan inte återställas.
- [x] Kvitterbara fel-/avbrottsresultat i filhanteraren; ingen migrering av
  spelens dialoger eller andra ändringar i spelvyer/regler/protokoll.
- [x] Uppladdningslogg med begärda, mottagna, stdio-accepterade och installerade
  byte. Detta är bättre diagnostik, inte en lösning på SD-skrivfelet/hastigheten.
- [x] RTC: korrigera sekundkvantisering och skrivningens sekundgräns för
  DS3231/PCF85063; granska interna RTC utan att ändra retention/VBAT.
- [x] Städa dubbla implementeringspunkter: LFN, C6-versionsdiagnostik,
  kort-ID/release/partitioner och power-historik. Fysiska tester står kvar.
- [x] Firmware-CI för båda S3-profilerna och P4:
  `42056620797`, kodrevision `e798b36`. Ingen ny C6-radio behövs.
- [x] P4, ägarprovning 2026-11-05: avbruten karaokeradering, avbruten
  återuppladdning och ny uppladdning/avbrott tills borttagna filer var tillbaka
  fungerar bra. Loggen visar avbruten radering efter 100 poster och fortsatta
  uppladdningar utan SD-fel. Detta bekräftar inte temporärfilstädning.
- [x] S3_35B och ES3C35P, ägarprovning 2026-11-05: samma
  avbryt-/återupptagningsflöde rapporteras fungera även på nya och gamla S3.
- [x] RTC, ägarprovning natt 2026-11-05/06: en korrigering på nya S3, inga
  återkommande korrigeringar; enheten med DS3231 hade inga korrigeringar alls.
  Bedöms rimligt med DS3231:s högre noggrannhet. Inga tiominutersvisa
  sekundavrundningskorrigeringar observerades.
- [ ] Hårdvara: avbryt under mappförberedelse och aktiv filöverföring samt
  rekursiv
  radering; kontrollera original/temporärfiler, partiellt resultat och nya
  operationer efteråt.

Separata framtida arbeten (ingår inte i uppsamlingen):

- [ ] Översyn av ESP-UI, möjlig nästa UX-leverans. Börja med inventering av
  alla inställningar: stabil kategori/underkategori, ägare (globalt,
  spelkategori eller specifikt spel), var den visas (huvudmeny,
  spelkategori, aktivt spel) och när ändringen träder i kraft (direkt,
  nästa omgång/start eller omstart). En inställning har ett enda kanoniskt
  värde; flera menyer är genvägar till samma inställning, inte kopior.
  Spelkategorins värden bör vara standardvärden för nya spel och ett specifikt
  spels värde ett explicit undantag. Gruppera globalt exempelvis skärm/
  tillgänglighet, ljud, kontroller och enhet/administration; visa endast
  relevanta kategorier i spelvyerna. Enhetlig Tillbaka-/navigeringsplacering.
  Ändringar som kan göras under spel bevarar aktuell spelstatus; ändringar
  som kräver ny omgång/omstart märks tydligt och får inte tyst kasta bort
  en aktiv session. Följ upp med provning av varje inställnings ägare,
  synlighet, sparning och effekt på samtliga tre ytor.
- [ ] Utforska utdragbar snabbpanel från överkanten som frigör skärmyta:
  kort drag visar nivå 1, längre sammanhängande drag expanderar nivå 2;
  uppåtgest eller tryck utanför stänger. Nivå 1 visar status och snabba,
  kontextrelevanta kontroller (ljusstyrka, volym/ljud, Wi-Fi/BLE/spela
  tillsammans, batteri och vid behov skärmviloläge). Nivå 2 visar relevanta
  spelinställningar i aktivt spel, annars relevanta globala/administrativa
  inställningar. Genvägar ändrar alltid inställningens kanoniska värde.
  Avgränsa startgesten till överkanten och testa scrollvyer, spelgester,
  liggande läge och samtliga skärmstorlekar så panelen inte öppnas av misstag.
  Panelen fångar input medan den är öppen och återgår till samma spel/session
  när den stängs; lägg inte omstartskrävande eller destruktiva åtgärder bland
  omedelbara reglage.
- [ ] UI-inventering ska även täcka navigering/Tillbaka, skärmzoom och
  textstorlek, ljusstyrka/viloläge, ljud och volym, Wi-Fi/BLE och
  Spela tillsammans, batteri/laddning, touch/kontroller,
  uppdatering/omstart samt SD-/filstatus. Håll avancerad administration och
  diagnostik åtkomlig men skild från snabba spelreglage.
- [ ] Nätlägen i Administration på ESP:n: STA, AP och Hotspot (AP+STA med NAT),
  20 MHz kanalbredd, SSID/lösenord och samma fyra adressnätsval som i
  `Bokbacken/MyPi-Hotspot`. Återanvänd lämpliga delar; kontrollera faktisk
  AP/STA-kanalbindning, adresskonflikter, DHCP/DNS och publik captive portal.
- [ ] Kryptera sparade nätuppgifter så en kopierad inställningsfil inte
  avslöjar lösenord; enhetsspecifik nyckel utanför filen, inte permanent
  flash-kryptering eller löfte om skydd vid full flashåtkomst.
- [ ] BLE för Spela tillsammans: idéstadium, alla kort som mål.
  Gemensamt spelprotokoll med alternativ transport; P4 kräver BT-stöd i C6.
- [ ] Rörelsesensor/IMU i nya S3_35B: verifiera modell, axlar och anslutning
  mot kortrevisionen; läs acceleration/rotation utan att störa touch på delad
  I2C-buss. Prova neutralställeskalibrering, filtrering och låg styrfördröjning.
  Pausat enligt ägarens beslut. Spelidé: luta en kullabyrint,
  undvik hål och nå målet; alternativ touchstyrning på kort utan sensor.
- [x] v0.26.4: **Arcade** finns som huvudmenykategori för framtida egna
  arkadspel. Första styrprototypen är ett sidscrollande rymdflygfält med
  direkt fingerföljning, automatisk eld, portar, målträffar, kollisioner och
  omstart. Kollisioner räknas och skeppet blinkar, men testet avbryts inte.
  Vid släpp stannar skeppet på sin senaste position. Ingen lutningssensor
  krävs; detta är en touchprototyp, inte ett färdigt spel. Hårdvarutest kvar.
- [x] Ägarens S3_35B-test av v0.26.4: grafiken flyter tillräckligt bra, men
  fingret skymmer skeppet och direktstyrningen känns för enkel.
- [x] Ägarens S3_35B-test av v0.26.5: tvåtumstyrningen fungerar bra.
- [x] v0.26.5: separata styrzoner för två tummar utanför spelplanen.
  Vänster väljer önskad höjd med mjuk acceleration/inbromsning; skeppet
  hoppar inte till fingret. Höger styr sidofart: uppåt åt höger, nedåt åt
  vänster, neutralzon i mitten och släpp bromsar till stopp. Vid vänstersläpp
  behålls senaste målhöjden. Banans scrollfart är konstant.
  Touchdrivrutinerna exponerar två cachade kontakter i opt-in-läge; vanliga
  menyer behåller sin enfingerinmatning. Ingen extra I2C-pollning på S3_35B.
- [x] v0.26.6: synliga styrspår krympta till en fjärdedel av tidigare bredd;
  ursprunglig touchträffyta behållen. Spelplanen breddad in under de
  genomskinliga, större touchzonerna.
- [ ] Hårdvarutesta v0.26.5 med två fingrar samtidigt, omvänd nedtrycksordning
  och släpp av ett finger i taget. Kontrollera tröghet, stoppzon, kanter,
  rotationsinställning, väckning och att menyer fungerar efter återgång.
- [ ] Hårdvarutesta touchprototypen på S3_35B, ES3C35P och P4_43: fingerföljning
  över hela fältet, hörn/kanter, svep, release/press-lost och rotationsbyte.
  Anteckna om skeppet känns följsamt, om touchfel stör kursen och om
  portar/feedback tillräckligt tydligt visar hur styrningen beter sig.
- [x] (Struket, Arcade borttaget i 0.26.160) Fortsatt Arcade: forma ett originellt sidscrollande rymdspel, inspirerat
  löst av TI-99 Parsec. Prova även Breakout/Pong eller labyrintjakt som senare
  titlar. Prioritera stora tydliga objekt, kontroller som inte skymmer
  spelplanen och stabil bild-/inmatningsrytm på S3. Egna namn, banor, grafik
  och ljud; undvik att kopiera Parsec-innehåll eller presentation.
- [ ] Supernova i webbläsaren (v0.26.33): automatisk uppspelning (spellista/slump)
  med paus/stopp/nästa i helskärm finns i `/supernova/play`. Enheten är
  fjärrkontroll (huvudets WiFi-knapp i låtlistan): visar aktuell sång och
  position men inte videon, och kan starta vald sång, spellista (blandad eller
  inte) eller slump, samt pausa/stoppa/nästa. Webbsidan rapporterar status till
  enheten ca varje sekund (`POST /api/supernova/web/state`) och hämtar köade
  kommandon i samma anrop. Webbsidan måste vara öppen och ha klickats en gång
  (webbläsarens regler för automatisk uppspelning). Ej hårdvarutestat.
  v0.26.65: källistan i /supernova/play har även filter (mapp/genre/språk/
  årtionde) och ett partyläge (helskärm utan text, med sång); spellisthanteraren
  /supernova var sönder (syntaxfel) och är lagad. Kvar att testa på enheten:
  skapa/byta namn/radera/ordna spellistor i webben och att de syns på enheten.
- [x] USB-C-hörlurar/-högtalare på P4: borttaget i v0.30.31. Hostporten matar ingen VBUS, så
  funktionen kunde aldrig användas; USB-host-stacken, UAC-drivrutinen och `/api/usbaudio` är borta (4 interna task-stackar frigjorda).
- [ ] Supernova (v0.26.7): första UltraStar-inspirerade video-/texttestet är
  avgränsat till ESP32-P4. Katalogen är
  `/sdcard/otr/supernova/<Artist - Title>/` med `.mp4` och `.txt`; separat
  `.mp3` är valfri, annars används MP4:ans ljudspår. Texten tidsätts från
  UltraStar BPM/GAP. Bygg på P4 och verifiera faktisk H.264-/AAC-/MP3-kompatibilitet,
  ljud-/bildsynk, texttiming, paus/återgång och upprepad uppspelning på enheten.
  Konvertering på enheten (v0.26.14-17) prövades och togs bort i v0.26.18:
  ägarens MP4-filer var inte H.264. Konvertera till MJPEG-AVI på dator
  (`tools/konvert_mjpeg.bat`) eller hämta H.264 (avc1).
  `tools/supernova_convert.ps1` konverterar hela samlingar direkt till SD-kortet
  med optimal storlek per bildformat (värdetestat med syntetiska videor; ännu
  inte på enheten – verifiera bildyta `-Area`, kanter och uppspelning).
  `-WebMp4`/`-Mp4Only` (verktyg, ej firmware) skapar webb-MP4 (H.264, 720p max,
  2500 kbit/s); testat på syntetisk video, ännu inte med ägarens samling.
  USDX-taggar (v0.26.39): START/END/VIDEOGAP, duett P1/P2, BPM-byte och fler
  metadatataggar tolkas;   webbspelaren använder START/END/VIDEOGAP. Enhetens
    spelare använder START och VIDEOGAP (v0.26.40, ej hårdvarutestat; VIDEOGAP bara
    med separat mp3, negativt värde klipps till 0, END används inte).
  Ingen mikrofonpoängsättning ingår i detta steg; karaokepoäng och eventuell
  S3-portning beslutas efter praktiskt P4-test.
  Mätning (ägarens logg, MJPEG-AVI 15 fps via LVGL): ~14,6 fps men ~65 ms
  CPU per bildruta. v0.26.8 testar direkt PPA-rotation till DPI-framebufferten
  förbi LVGL; v0.26.11 lägger texten som genomskinligt grått band blandat
  i videobilden (storlek S/M/L, läge topp/mitten/botten); väntar på enhetstest (bildruta, rotationsriktning, färger,
  tearing, `video(PPA direct)`-loggraden).
- [ ] Supernova med ~1000 sånger. Steg 1–2 implementerade i v0.26.19 (ej
  verifierade på enhet: skanning/cache med ~50 och ~1000 mappar, sökning,
  sortering, filter, A–Ö, ombyggnad efter att mappar lagts till/tagits bort,
  `supernova.idx` på riktigt SD-kort). Indexet byggs på enheten (ingen
  PC-/SD-flytt krävs), jämför `main/kara_index.*` och USDX-metadata:
  1. [x] `supernova_index`/`supernova_library` i PSRAM med cache
     `supernova.idx`: mapp, artist, titel, genre, språk, år ur `.txt`-taggar
     (bara början av filen läses). Bakgrundsskanning med förloppsvisning,
     rescan-knapp, ändringsdetektering via mapptid. Gräns 2000 låtar.
     Omslag/video-/ljudflagga sparas inte; mediafiler hittas vid start.
  2. [x] Enhets-UI: sidindelad lista (20/sida), sök (artist/titel), A–Ö,
     sortera (artist/titel/år), filtrera (mapp/genre/språk/årtionde), artist–titel
     i stället för mappnamn. Ändring av en fil på plats syns först efter
     Läs om.
  2b. [ ] Ljudvarianter `[Kar]`/`[Voc]` (v0.26.20) och `#AUDIO`/`#MP3`/
     `#INSTRUMENTAL`/`#VOCALS`-taggar som reserv (v0.26.23) är ej verifierade
     på enhet. Volymlist, förloppsstapel      och nedräkningspunkter (v0.26.22) är verifierade av ägaren på enheten.
     Längd hämtas via `esp_player_get_duration`, annars sista frasens slut.
     Ägaren har bekräftat att `.txt`-taggar enligt UltraStar-formatet räcker
     (ingen ID3-läsning i mp3-filerna).
  2c. [ ] Mörkare knappar i spelaren, textsynk och "trasig synk"-markering
     (v0.26.25, ej verifierade på enhet): knappen Synk byter rubrikraden mot
     −5/−1/−0,1 s och +0,1/+1/+5 s, Nollställ och Trasig synk. Justeringen
     gäller från aktuell position och framåt, så ett glapp mitt i låten rättas
     utan att början påverkas. Sparas per mapp i `supernova.sync` (sparas när
     spelaren stängs). Trasiga låtar märks "(!)" i listan. Kvar: filter/sortering
     på trasiga, justera/markera från webben, kontroll av att knapparna ryms på
     fysisk skärm. v0.26.27 (ej verifierad på enhet): `<5s`/`5s>` och paus i
     synkläget, samt texten över hela videoytan även för smala videor.
  3. Webb: spellisteditor på `/supernova` implementerad i v0.26.26 (ej
     verifierad på enhet): skapa/byt namn/ordning/radera, sånglista med sök
     och sortering, lagring i `supernova.pl` (identitet via mappnamn, saknade
     låtar behålls och märks). Spellistor väljs under Filter på enheten; ändringar
     från webben syns efter nästa filterbyte eller omskanning. Kvar: USDX
     `.upl` import/export.
  4. Webbfjärr för Supernova implementerad i v0.26.28 (ej hårdvarutestad):
     fjärrpanel på `/supernova` (aktuell sång och textrad, position, start ▶,
     paus/återuppta, ±10 s, stopp, volym) via `/api/supernova/now` och
     `/api/supernova/control`. Start kräver att sånglistan är öppen på
     enheten. Ingen videoström till webben. Kvar: nästa i spellista/kö.
- [ ] NES-emulator, separat framtidsprojekt: utvärdera ESP32-S3-emulatorers
  prestanda, ljud, skärm-/kontrollerportning, lagring och UI. Emulator och
  firmware måste ha kompatibla licenser; ROM-ylland och BIOS ingår inte.
- [ ] Flipperspel på önskelistan: undersök om S3 kan ge tillräckligt jämn
  uppdatering och låg fördröjning för bollfysik, flipperkontroller och ljud.
  Börja med enkel egen spelplan och grafik.
- [ ] SD/Wi-Fi-grundfelsökning, USB-lagring och ytterligare strömsparning
  följs separat i respektive avsnitt; inte småfixar i denna PR.

### Waveshare S3 3.5B och fysisk textstorlek, v0.25.0

- [x] v0.25.14: gemensam "drag/släp är inte klick"-spärr i MyLvgl för
  ES3C35P, S3_35B och P4_43. Rörelse över 20 fysiska pixlar spärrar
  klickvarianterna till nästa tryck; släpp och scroll behålls.
  S3_35B behåller dessutom sin spärr för läsfel och rörelse i samplingstasken.
- [x] v0.25.14: båda S3-profilerna och P4 byggda i CI (`42047601853`);
  gemensam spärr verifierad med riktig LVGL-händelseleverans.
- [ ] Bekräfta v0.25.14 på alla kort: rena tryck, drag, scroll och snabba släpp.
  Ägaren godkänner funktionen efter provning 2026-11-05; exakt testade kort
  och moment är inte specificerade. PR #58 är mergad.

Aktuell touchstatus (2026-11-05): ägaren accepterar touchfunktionen efter
gemensam touch/PWR-task och högre Sudoku-knappar. Undersökningen avslutas;
återöppna vid regression. v0.25.13 stänger av extraloggen och återaktiverar
"drag är inte klick". Historiska diagnostiksteg nedan är inte aktuell drift.

- [x] Separat `S3_35B`-profil och byggartefakt: AXS15231B-skärm/touch,
  AXP2101, TCA9554, PCF85063, ES8311 och 1-bitars SDMMC.
- [x] Tidig initiering av delad I2C/strömkrets före SD och skärm; laddarens
  inställningar och spänningsnivåer skrivs inte över på chans.
- [x] PMIC-spänning/laddstatus/batterimätare i diagnos och inställningar;
  direkt spänning används i batteriloggen. ADC-kalibrering döljs för PMIC.
- [x] Fysiskt pitchskalade teckensnitt och gemensamma UI-mått; större P4-
  typsnitt, med värdtester för verkliga glyphöjder och relevanta layouter.
- [x] Oberoende skärmzoom (85/100/115 procent) och textstorlek i enhet/webb.
  P4:s befintliga fysiska Normal är referens; spelplaner anpassas till
  skärmen medan spel-/karaoketext följer fysiska teckensnittsroller.
  Större text får mer utrymme eller rullningsbar vy, inte global bildzoom.
- [x] Sudokus ångra/gör om-symboler finns i samtliga genererade fontstorlekar;
  värdtest kontrollerar symbolerna efter varje byte av zoom/textstorlek.
- [x] Inställningarnas reglage skiljer vertikalt scrollsvep från horisontellt
  reglage-drag före värdeändring. Vanliga tryck på skalan och tangentstyrning
  behålls; värdtest med riktig LVGL täcker båda riktningarna och snabba släpp.
- [x] S3-touch: begränsade återförsök vid ogiltigt startsvar, atomisk
  kommando/läsning på den delade I2C-bussen och avbrutet klick
  om läsningen fallerar under ett tryck.
- [x] Korta touchläsfel bryggas med senaste giltiga punkt i högst 60 ms,
  utan att felen förlänger tidsgränsen. Touch kör åter Waveshares 400 kHz;
  100 kHz-provet ändrade inte startresultatet.
- [ ] Verifiera touchändringen fysiskt vid upprepade kallstarter och drag;
  ägarloggen visar upprepade byte vid start och förskjutna paket under drift,
  men grundorsaken är inte bekräftad.
- [x] Efter fem misslyckade touchstartsvar: en delad LCD/touch-reset och
  full panelåterinitiering innan ytterligare fem läsförsök. Ingen automatisk
  MCU-omstart eller ändring av PMIC-spänningar; fel rapporteras fortfarande.
- [x] Grundorsak till "touch not found": utan beröring svarar kontrollern med
  fjorton likadana utfyllnadsbyte vars värde varierar mellan starter
  (`02`, `13`, `17`, `37`, `57`, `D7`). Endast `37` accepterades, övriga
  räknades som fel. Waveshares BSP ignorerar dem tyst; alla helt enhetliga
  rapporter tolkas nu som ingen punkt, vid start och under drift.
- [ ] Verifiera på kortet: touch hittas vid varje kallstart utan finger på
  skärmen, och knappflimmer/avbrutna klick minskar.
- [x] Diagnostikbygge för S3: `CONFIG_OTR_S3_TOUCH_DIAGNOSTICS` aktiverad i
  kortprofilen. Extra klickspärr för rörelse/läsfel förbikopplas; startfix och
  60 ms-gräns behålls. `touch: DIAG` visar koordinater, lässtatus, hypotetisk
  spärr samt LVGL-klick och observerad scroll. Svep kan tillfälligt ge felklick.
- [x] Ägaren har provat vidare och accepterar touchkänslan, inklusive förbättrat
  Sudoku. Detaljerade kallstarts-/tvåfingersscenarier är inte därmed verifierade.
  Ägaren bekräftar bra touch i Waveshares originalexempel på samma kort;
  någon specifik ESP-IDF-/LVGL-inkompatibilitet är ännu inte påvisad.
- [x] v0.25.1: rålogga 512 läsningar i RAM efter första beröring, skriv först
  efter inspelningen. Löpande touchutskrifter avstängda; samma klickbypass och
  start-/bortfallshantering som föregående diagnostikbygge. Reset återaktiverar.
- [x] Jämfört v0.25.1-råpaket och läsintervall med fabriksexemplets inspelning:
  appen har många fler förskjutningsliknande paket och oftast 16 ms mellan
  läsningarna mot fabrikens 30 ms. Inga transportfel i dessa inspelningar;
  byteförskjutningens orsak är fortfarande inte fastställd.
- [x] v0.25.2: PWR/EXIO6-pollning sänkt från 20 till 100 ms, med oförändrad
  tvåsekundersgräns och PMIC-period. Touchpollning/råcapture lämnas oförändrade.
- [x] Ägaren upplever bättre touch på v0.25.2. Två kompletta 512-läsnings-
  inspelningar visar 88 parseravvisningar på v0.25.1 mot 36 på v0.25.2,
  utan transportfel. Giltiga kontakt-/släpprapporter: 122 mot 266; enhetliga
  tomrapporter: 300 mot 209. Olika beröringsförlopp begränsar jämförelsen.
  Medianpollning är fortfarande 16 ms; grundorsaken är inte bevisad.
- [ ] Prova PWR-väckning samt långt tryck på v0.25.2.
  Mycket korta tryck mellan två 100 ms-samplingar kan missas.
- [x] v0.25.3: enbart touchpollgränsen ändrad från 15 till 30 ms;
  PWR kvar på 100 ms, samma protokoll, 60 ms-bortfallsgräns och RAM-capture.
- [ ] Jämför känsla och råpaket på v0.25.3 med v0.25.2 och fabriksprovet.
- [x] v0.25.3-loggen bekräftar cirka 32 ms pollning, kvarvarande förskjutnings-
  liknande paket och luckor upp till cirka 320 ms. 512 I2C-anrop tog
  686-997 us, medel 788,8 us inklusive eventuell väntan i IDF-drivrutinen.
  Mestadels tomrapporter; lägre felantal bevisar därför inte en lösning.
- [x] v0.25.4: gemensam mutex och minst 100 us paus efter varje avslutad
  I2C-transaktion, även fel/probe. Alla S3-bussanvändare omfattas, utan paus
  inne i touchens kombinerade kommando/svar. Touch/PWR kvar på 30/100 ms.
- [x] v0.25.4-dragloggen `S3-New-20261105-105144-261.log`: 512 läsningar
  under 20,454 s, 385 accepterade kontakt-/släpprapporter, 78 enhetliga
  tomrapporter, 45 parseravvisningar och fyra avvikande nollpunktpaket.
  Fyra accepterade kontaktrapporter har dessutom avvikande svans.
  Inga transportfel. Anropstid 695-1092 us, medel 827,6 us, median 836 us;
  pollmedian 32,014 ms, max 89,015 ms. Mutex/100 us löser inte rapportfelen.
- [x] v0.25.5: begär och läs 8 byte för en touchpunkt i stället för 14.
  Behåll kombinerad transaktion utan STOP, 400 kHz, touch/PWR 30/100 ms,
  mutex/100 us paus, 60 ms-bryggning och diagnostisk klickbypass.
- [x] v0.25.5-loggen: 512 läsningar under 20,916 s, 236 accepterade kontakt-/
  släpprapporter, 254 enhetliga tomrapporter, 21 parseravvisningar och ett
  avvikande nollpunktpaket; inga transportfel. Anropstid 559-898 us,
  medel 689,1 us, median 699 us; pollmedian 32,012 ms, max 329,089 ms.
  Förskjutningsliknande paket och blandad FF/37 finns kvar med 8-bytebegäran.
- [x] v0.25.6: samma 8-bytebegäran, men STOP mellan kommando och läsning.
  Gemensamt lås över båda anropen; befintlig 100 us paus även efter kommandot.
  Övrig touch-/PWR-timing och parser oförändrade.
- [x] v0.25.6-loggen: 512 läsningar under 21,580 s, 241 accepterade kontakt-/
  släpprapporter, 235 enhetliga tomrapporter, 35 parseravvisningar och ett
  avvikande nollpunktpaket; inga transportfel. Anropstid 719-14357 us,
  medel 875,5 us, median 849 us; pollmedian 32,013 ms, max 291,681 ms.
  n236-281 har tio förskjutningsliknande fel var femte läsning, cirka 200 ms.
  Samband med varannan nominell TCA-poll är misstänkt, inte tidsverifierat.
- [x] v0.25.7: ändra enbart TCA/PWR-taskens paus från 100 till 109 ms.
  Touch kvar på 8 byte/STOP, 30 ms och mutex/100 us paus.
  PWR-gräns 2000 ms kvar (19 samplingar); PMIC nominellt 10,028 s.
- [x] v0.25.7-loggen: 512 läsningar under 22,983 s, 264 accepterade kontakt-/
  släpprapporter, 214 enhetliga tomrapporter, 33 parseravvisningar och ett
  avvikande nollpunktpaket; inga transportfel. Anropstid 717-1156 us,
  medel 846,9 us; pollmedian 32,014 ms, max 297,316 ms.
  Förskjutningspaket samlas kring cirka 109,45 ms mot cirka 100,28 ms i v0.25.6.
  Starkt stöd för TCA-samband, men exakt sammanfall saknas.
- [x] v0.25.8: under 512-read capture hoppa över enbart TCA9554 input reads.
  PWR-knappens status/hold återställs vid start; PWR-övervakning pausas cirka
  20-25 s. PMIC-refresh och 109 ms-taskrytm fortsätter. TCA läsning återupptas
  automatiskt efter sista provet. Touchens 8-byte/STOP och övriga timing kvar.
- [x] v0.25.9: samma task läser touch var 20 ms och EXIO6/PWR var femte pass
  (nominellt 100 ms); LVGL använder cachat touch-tillstånd. Återställ 14-byte-
  rapport och tvåpunktsstöd; capture innehåller även utlösande rapport och
  pausar inte TCA-pollning. PMIC-refresh fortsatt nominellt 10 s.
- [ ] Jämför v0.25.9 på kortet med samma avsiktliga en- och tvåfingerdrag.
  Bedöm om 0x37- och 0xFF-rapporter/timing förändras när touch och PWR läses
  sekventiellt i samma task. Andra I2C-klienter delar fortsatt bussen.
- [x] v0.25.9: ägarens enfingerlogg visar 261 kontakt-/släpprapporter och 251
  tomrapporter under 11,127 s, inga transportfel eller synliga förskjutnings-
  starter. Ägaren upplever förbättrad touchkänsla efter vidare användning.
  Bara åtta av fjorton byte skrevs ut; rapporternas svans är inte verifierad.
- [x] v0.25.10: Sudoku får högre siffer-/verktygsknappar: minst 36 px på båda
  S3 i stående läge, 50 px på P4 och 48 px i liggande läge. Hjälpöverlägg och
  dess inställningsreglage tas bort; sparfel visas som kvitterbar modal popup.
- [x] Ägaren bekräftar att Sudoku fungerar klart bättre på S3_35B med
  v0.25.10. Loggen `S3-New-20261105-130817-353.log` innehåller 512 lyckade
  touchläsningar under 10,879 s: 216 enpunktsrapporter och 296 tomrapporter,
  inga synligt felaktiga starter i de åtta utskrivna byten.
- [ ] Prova särskilt Sudokus nedersta knapprad på ES3C35P och P4 med de högre
  knapparna; förbättringen är hittills ägarbekräftad endast för S3_35B.
- [x] v0.25.10 bygger för båda S3-profilerna; P4 stoppas fortfarande före
  kompilering av saknade USB-manifestsymboler i ESP-Hosted-beroendehanteringen.
- [x] v0.25.11: lås ESP-Hosted exakt till befintlig 3.0.10 i stället för
  versionsintervall, så att nyare kandidaters USB-villkor inte blandas in.
  SDIO/C6-version och radiobeteende lämnas oförändrade.
- [x] v0.25.11: P4-jobbet bygger åter igenom med exakt Hosted-låsning.
- [x] v0.25.12: uppdatera P4 Hosted och C6 OTA-exemplet tillsammans till
  3.1.0, med exakt komponentversion och pinnad taggcommit.
- [ ] Verifiera kompletta P4/C6-bilder för 3.1.0 och prova Wi-Fi, radio-OTA
  och samtidig SD-trafik på kortet. Ingen prestandaförbättring är uppmätt.
- [x] v0.25.12: P4, båda S3-profilerna och C6 byggda i CI
  (`42034204303`). P4-/C6-bildhuvuden och C6:s 1,75 MiB-slotgräns
  kontrollerade; genererade beroendelås sparade från artefakterna.
  C6-appversionen är upstream-revision `235aca9`, inte versionssträngen
  `3.1.0`; radioprotokollets version och faktisk radiofunktion provas på kortet.
- [x] v0.25.13: extraloggen av, enhetliga `37`-tomrapporter ignoreras tyst;
  verkliga buss-/parserfel räknas och varnas fortfarande. Rörelse över 20 px
  eller läsfel under en gest spärrar klick, även vid opt-in diagnostik.
- [x] Gemensam touch/PWR-task dokumenterad i hårdvarureferensen och
  repositoryinstruktionerna, inklusive cachad LVGL-läsning och I2C-låsning.
- [x] v0.25.13: P4, båda S3-profilerna och C6 byggda i CI
  (`42039990374`). S3_35B-bygget kontrollerar att extradiagnostiken är av.
  Återställd klickspärr är ännu inte separat bekräftad på hårdvaran.
- [ ] P4 efter radiobytet: ägarens stora SF2-uppladdning misslyckas fortfarande
  med SD-skrivfel, mottagningsläge och återmontering vid 40 MHz.
  En mindre SF2-fil (29 258 148 byte) går igenom på 70,556 s,
  cirka 0,415 MB/s; mottagningsanrop tar 68,576 s, buffertväntan 28 ms
  och SD-låsväntan 124 ms. Mottagnings- och skrivtider överlappar.
  Ingen visad Wi-Fi-frånkoppling eller watchdog; SD-grundfelet kvarstår
  och mottagningshastighetens begränsning är inte isolerad till radion.
  Skärmöverföringarnas påverkan på långa luckor är fortfarande omätt.
- [ ] Prova kombinationerna av zoom och textstorlek på alla tre fysiska kort;
  värdtester ersätter inte avläsbarhet och uppmätt skärmyta i mm.
- [x] Kortidentitet i OTA-bilden. Fel kort och äldre bilder utan identitet
  avvisas; återgång till äldre firmware kräver USB.
- [x] Alla tre firmwarebyggen och värdtester är gröna i CI-körning
  [41844848779](https://github.com/Bokbacken/MyEsp-OnTheRoad/actions/runs/41844848779)
  för `ca6c3d7`. Verkliga appbilder har verifierad kortidentitet vid offset 288.
  Tre separata v0.25.0-artefakter finns; nytt kort är fortfarande hårdvaruoverifierat.
- [x] Första USB-flash (ägarlogg): skärm, touch-start, SD, ES8311, PCF85063,
  Wi-Fi och SNTP fungerade. Tom FFat på nytt kort monterades inte, och
  AXS15231B-läsningar gav upprepade `ESP_ERR_INVALID_RESPONSE` vid användning.
- [x] Uppföljande ägarlogg: SD monteras, men FFat misslyckas fortfarande.
  Touch rapporterar upprepade `37`-bytes; PMIC visar 4484 mV/100 procent.
- [x] Korrigerad åtgärd: kontrollera hela logiska FFat-volymen efter WL-init,
  inte råpartitionen vars metadata redan skrivits. Endast helt raderade
  logiska volymer formateras automatiskt. Städa misslyckade WL-monteringar.
  Touch följer Waveshares kortspecifika kombinerade 14-byte-protokoll och
  accepterar kontakthändelse 3; felaktiga koordinater klampas inte till tryck.
  PMIC-värdet är direkt mV: den felaktiga faktorn 1,1 är borttagen, så den
  rapporterade mätningen motsvarar cirka 4076 mV, inte 4484 mV.
- [ ] Bekräfta åtgärden på kortet: FFat monterad, inga touchläsfel.
- [x] Ägarlogg efter uppdatering: FFat och SD monteras, sparad spelare läses,
  start utan fel och batterispänning 4090 mV. Touch fungerar, men hela
  `37`-rapporter räknades fortfarande som fel.
- [x] Ägaren bekräftar att `37`-varningarna upphör under hållen beröring och
  återkommer efter släpp. Exakt fjorton `0x37`-bytes hanteras därför som ingen
  punkt, med befintlig släppdebounce. Andra rapportfel och bussfel behålls.
- [x] Ägarens senaste logg efter `a105ab7`: start utan fel, FFat/SD och
  spelarsparning fungerar, batteri cirka 4,17 V och Karaoke utan ljudunderrun.
  `37`-varningsflödet är borta. En blandad felaktig touchrapport avvisas
  fortfarande korrekt; orsaken är inte fastställd.
- [ ] Färgtest, touch i hörn/rotation och
  karaoke-landskap, SD, ljud, Wi-Fi, RTC efter omstart och SNTP-synk.
- [ ] Prova USB med/utan batteri samt laddning/laddning klar; jämför PMIC-
  spänning mot multimeter. PCB-revision är obekräftad, möjligen V1.
- [x] S3-skärmsläckning släcker endast bakbelysningen så att den I2C-pollade
  touchen kan väcka skärmen; fysisk PWR-knapp väcker också utan att korttryck
  släcker skärmen. Två sekunders hålltryck begär kontrollerad AXP2101-avstängning,
  som väntar högst 30 sekunder på OTA/filöverföring/formatering och visar skäl
  om avstängningen avbryts. Touchdrag över 20 px avbryter LVGL-klicket.
  Värdtester täcker beteendena.
- [ ] Prova fysisk skärmväckning med touch/PWR, två sekunders PWR-avstängning,
  rätt/fel OTA-bild och RTC-tidhållning med verklig ström-/batterikoppling.
- [ ] Mät aktiv skärmyta och jämför Liten/Normal/Stor i mm på alla tre kort.
  Nuvarande fysiska mått är uppskattningar, inte nya panelmätningar.

Se [hårdvarureferensen](Waveshare_ESP32-S3-Touch-LCD-3.5B_Hardware_Reference.md)
för verifierade källor, signaler, PMIC-data och uttryckliga begränsningar.

### Native Yatzy och skatteditor, v0.24.4–0.24.6

- [x] ESP-klienter använder den inbyggda Yatzy-vyn; värden är ensam
  regelauktoritet. Skatter placeras via föremål/mängd och kartklick.
- [x] Ägaren har provat S3 som värd och P4 som klient samt skatteditorn
  (2026-11-03). Rapporterat problem: värden avslöjar kastet före klienten.
- [x] Ägaren bekräftar editorn och visningsordningens princip i v0.24.5.
  Värdens tärningar stannade dock på provisoriska sidor under väntan.
  v0.24.6 låter kastade tärningar fortsätta snurra/byta sida tills grinden
  släpper; hållna tärningar står still. Fysisk omprovning återstår.
- [x] v0.24.5 inför privat resultat till kastande klient och bekräftelse
  efter rendering innan värd/övriga visare avslöjar slutvärdena.
  Avbrott/femsekunderstimeout släpper väntan med loggad varning.
- [x] Kompakta skattlistor med Visa/Ta bort och ångra. Placeringslistan
  stängs med placeringsläget; separat visning av dolda lager bevaras.
- [x] Sessionsutkast i webbläsarfliken återställer osparad källa,
  redigeringsläge, karta, verktyg och skattval efter refresh. Lagringsfel
  visas; återställning skriver inte över SD-filen.
- [ ] Prova visningsordningen med S3/P4 som värd i båda riktningarna,
  blandad browser, olika animationsinställningar och avbrott under kast.
- [ ] Prova kompakt lista, radering/ångra och refresh med osparad källa i
  både kart- och textläge mot enhetens webbserver.
- [ ] Beständig matchhistorik och uttrycklig koppling mellan lokala
  spelarprofiler på olika enheter. Samma namn/id är inte en global identitet;
  använd match-id för att undvika dubbel historik vid återanslutning.

### Webbjusteringar, v0.24.1

- [x] Karaokens anslutningsknapp centreras under textrutan. Låtväljaren
  använder samma responsiva innehållsbredd som övriga sidor.
- [x] Namnet återanvänds från flikens sessionscache innan sidtitel/huvud
  visas, och uppdateras fortsatt från enhetens status. Vid kontaktfel visas
  varning; blockerat webbläsarlager hindrar inte sidans användning.
- [x] Webbläsarkontroll vid 320, 390, 768, 1440 och 1920 px: lika bredd
  och centrum för Karaoke-panel/knapp och låtväljarens innehåll, utan
  horisontell scroll. Cachad titel/namn är stabila även med två sekunders
  fördröjt statussvar.
- [x] S3/P4-firmwarebyggen och värdtester är gröna i PR #52,
  Actions-körning 41631899766; firmwareartefakter finns för v0.24.1.
- [ ] Prova navigation, namn och Karaoke/Låtar på enheternas webbserver.

### Sudoku, OTA-filval och bootbatteri, v0.24.0

- [x] Inbyggt Sudoku med fyra svårigheter och 100 offlinepussel per svårighet,
  siffer-/anteckningsläge, ångra/gör om, kontroll, paus och sparning i NVS.
  Spelinställningarna har en bekräftad funktion för att radera
  Sudoku-framsteg ur NVS.
  Färdiga siffror gråas ut, sifferbyten bekräftas och sparfel hindrar utgång;
  paustiden räknas upp till själva pausen. Kontroll markerar siffror som
  avviker från lösningen, och regelkonflikter kryssas direkt. Fasta givenceller
  ignorerar tryck; dödzonen kan ställas 0–8 px per kant i Sudoku-inställningarna
  (standard 2) med en rödmarkerad illustration. Motorn upptäcker regelbrott
  i rad, kolumn och ruta. Tryck på
  samma valda siffra växlar den i rutan; konfliktanteckningar tas bort,
  statusraden ligger ovanför brädet och lösning följs av val för nästa eller
  tillbaka. Slumpad uppmuntran visas 3,7 sekunder före valet, och Tillbaka står
  till vänster om Nästa. Ångra/gör om visas med böjda pilar.
- [x] Animerad mini-Sudoku på startsidan under Tidsfördriv; samma på/av-val
  som övriga menyikoner. Yatzy-synkroniseringen är inte ändrad.
- [x] Större filval för app-/C6-OTA och första giltiga batterispänningen
  loggas direkt efter boot, därefter som tidigare var femte minut.
- [x] Värdtester kontrollerar alla 400 pussels unika lösning samt riktig
  LVGL-layout/interaktion, sparning och återställning i svenska/engelska,
  flera textstorlekar och S3/P4:s stående/liggande upplösningar.
- [x] Firmwarebyggen för S3/P4 och LVGL-värdtester är gröna i PR #51,
  Actions-körning 41492735344. Firmwareartefakter är uppladdade som v0.24.0.
- [x] Ägaren bekräftar 2026-11-03 att Sudoku fungerar väl. Kort och
  enskilda testscenarier anges inte; punkterna nedan markeras inte klara
  enbart utifrån den allmänna bekräftelsen.
- [ ] Prova touch, läsbarhet, röda felkryss, paus och återställning efter
  omstart på båda fysiska korten.
- [x] Nästa pusselblock läses automatiskt från `/sdcard/otr/sudoku/` när de
  inbyggda 100 pusslen per svårighet är klara. Väljaren räknar och visar alla
  giltiga poster i filerna; index cachas per filstorlek och ändringstid.
  En popup visas för nya eller ändrade filer och ligger kvar tills användaren
  trycker OK; räknaren visar fortfarande lösta pussel av de första 100 under
  tiden. Ingen scan-task startas när inga Sudoku-filer finns. Indexen ligger som
  `.sidx` på SD-kortet, inte i NVS; nollställning av spelframsteg lämnar dem
  kvar. Extreme accepterar
  `extreme.txt` eller `diabolical.txt`.
- [ ] Upprepa öppning av Sudoku på S3 utan extrafiler och kontrollera den
  tidigare rapporterade omstarten; samla seriell startlogg/resetorsak om den
  återkommer. Prova även popup, progressvisning och bekräftad nollställning.
- [x] Sudokuens stående spelplan använder tillgänglig bredd. Tillbaka är en
  ikon i statusraden, där Sudoku och nivå/ban-/tidsinformation växlar. Hjälp
  visas tillfälligt vid funktionsbyte och kan stängas av i spelinställningarna.

### Sudoku-varianter, v0.26.68

- [x] X, Hyper och Anti-Knight med egna svårighetsgrader, 100 inbyggda
  pussel per nivå och SD-banker i `otr/sudoku/{x,hyper,antiknight}/`.
  Värdtester verifierar unik lösning för alla inbyggda pussel.
- [ ] Prova varianterna på P4 och S3: variantknappen, blå diagonal/gröna
  regioner, röda felkryss, Fortsätt efter omstart och SD-banker från
  `sudoku_sd/otr/sudoku/`.

### CI-byggurval

- [x] Byggvillkor i `build.yaml`: dokumentändringar hoppar över firmwarejobb,
  och en redan grön PR-körning återanvänds för rena dokumentuppdateringar
  med oförändrad jämförelsebas. Misslyckade/pågående körningar återanvänds inte.
- [x] C6 byggs vid ändring av `.github/c6-firmware.json` eller manuell begäran;
  vanliga S3/P4-ändringar behöver inte bygga om samma uppströmsradiofirmware.
- [x] Ingen extra körning efter merge/push till `main`; direkta pushar kräver
  manuell **Build firmware** eller ska ersättas med PR-flödet.
- [ ] GitHub-verifiering: kod-PR bygger S3/P4 men hoppar över C6,
  dokumentuppdatering efter grön körning hoppar över firmware, manuell C6
  fungerar och fel i urvalsjobbet blockerar kontrollerna.
- [x] Första körningen med byggurval är grön för urvalsjobbet och S3/P4/C6
  (2026-11-01, run 41333525902). C6 byggdes eftersom dess nya
  konfigurationsfil tillkom. Dokumentuppdateringens skip-beteende provas härnäst.

### USB-lagring efter S3-utredningen

- [ ] Ägaren väljer USB-lagringsläge på båda enheterna, men arbetet ska börja
  först efter felsökningen av S3:s SPI-krascher och interna FFat. Ändra inte
  USB-/lagringsdrivrutiner samtidigt som den nuvarande kraschen isoleras.
- [ ] Exportera SD och intern FFat till datorn med exklusivt filsystemägande:
  pausa/stäng firmwareåtkomst till utlånade volymer, inklusive loggning och
  spel, och återmontera säkert när datorns åtkomst avslutas. Samtidig montering
  i datorn och firmware får inte tillåtas, inte heller bara för läsning.
- [ ] P4: native USB OTG för lagring, befintlig USB-UART för debugserial med
  separat kabel. S3: undersök kombinerad MSC + CDC för lagring och debugserial
  på samma port; nuvarande USB Serial/JTAG måste ersättas på denna USB-väg.
- [ ] Verifiera särskilt att FFat:s wear-levelling-lager översätts korrekt;
  den råa flashpartitionen är inte en vanlig FAT-volym att exportera direkt.

### Mål

`MyEsp-OnTheRoad` ska byggas och fungera på flera kort från samma källkod:

| Profil | Kort | Target | Skärm | Radio |
|---|---|---|---|---|
| `ES3C35P` | Heemol/LCDWIKI ES3C35P 3,5" | `esp32s3` | ST77922 QSPI 320×480 | inbyggd Wi-Fi |
| `P4_43` | Waveshare ESP32-P4-WIFI6-Touch-LCD-4.3 | `esp32p4` | ST7701 MIPI-DSI 480×800 | ESP32-C6 via ESP-Hosted (SDIO) |

Fler kort ska kunna läggas till genom en ny profil, egna `board_*`-filer och
en sdkconfig-overlay, utan ändringar i spel/UI-logiken.
Profilkonvention, fysisk skärmgeometri, fakta-/verifieringsstatus och
tröskeln för att lägga till nya gemensamma deskriptorer beskrivs i
[hardware profile model](HARDWARE_PROFILE_MODEL.md).

### Verifierade fakta om P4-kortet (2026-10-29)

- esptool: ESP32-P4 **revision v3.2**, 40 MHz kristall, flash-ID `0x1940c8`
  (GigaDevice, 32 MB). USB-UART-brygga CH343 (VID `0x1a86`, PID `0x55d3`).
- Bygg därför med `CONFIG_ESP32P4_REV_MIN_300` (v3.0–v3.99). Ett v1.x-bygge
  behövs inte för detta kort.
- Ägaren har startat v0.22.0 på P4 och anslutit till Wi-Fi. RTC fungerar
  inte ännu och batteri-ADC saknas. Övriga hårdvarukontroller nedan är
  inte automatiskt godkända av detta första test.
- Ägaren har även bekräftat app-OTA med v0.22.1. SD-loggen visar att kortet
  först monteras (4-bit, 20 MHz) och att kataloger skapas, men senare
  förlorar kommunikationen (`ESP_ERR_TIMEOUT`); det är inte bara ett
  visningsfel eller ett oläsbart filsystem.
- P4-logg 2026-10-30: SD monteras först i 4-bit/20 MHz. Efter senare
  filhanteringsproblem loggas `host controller with slot registered`,
  `conflict found for GPIO[42]` och därefter lyckad montering i
  4-bit/10 MHz. Koden väljer 10 MHz när återhämtningsläget är aktivt:
  `remount()` aktiverar det uttryckligen, och status-/monteringsfel kan också
  aktivera det. Om 4-bit/10 MHz misslyckas görs strömcykel och försök i
  1-bit/10 MHz. Frekvensskillnaden är alltså avsiktlig återhämtningspolicy,
  inte slumpmässig klockvariation. Från v0.23.10 sker återhämtningen
  i stället på 40 MHz, eftersom 10 MHz också växlade den gemensamma
  SDMMC-klockdelaren (se FILE_MANAGEMENT).
- Schemat bekräftar separata P4-I/O-signaler för microSD
  (GPIO39–44; D3 är GPIO42) och C6-värdradions SDIO. De ska därför inte
  kollidera på samma P4-I/O. GPIO42-konfliktvarningen vid återmontering
  kvarstår att förklara och bevisar inte i sig att SD och C6 delar signal.
- Samma loggutdrag visar Wi-Fi-roaming mellan två accesspunkter med cirka
  4–6 sekunders frånkoppling. `recv : 113` kommer vid nedkopplingen, och en
  ofullständig `.mid.part`-fil tas senare bort. Detta kan avbryta HTTP-
  uppladdningen; loggarna fastställer inte att roaming orsakar SD-
  återmonteringen eller filsystemproblemet.
- Filnamnstest 2026-10-30: samma två MIDI-filer misslyckas med långa namn
  på både S3 och P4, även efter byte av SD-kort. Namnen är 87 respektive
  81 ASCII-tecken:
  `Enemy - Imagine Dragons (Arcane _ League of Legends) - Octet - Wastgeim Slaebyrtwyn.mid`
  och
  `Alan-Parsons-Project-You-Don-t-Believe-Anonymous-20211124164554-nonstop2k.com.mid`.
  Ägaren bekräftar att samma innehåll fungerar med de kortare namnen
  `Enemy - Imagine Dragons.mid` och
  `Alan-Parsons-Project-You-Dont-Believe-Anonymous.mid`.
  Gemensam `sdkconfig.defaults` anger `CONFIG_FATFS_MAX_LFN=64`, medan
  `FsPath::validName()` accepterar upp till 255 byte och uppladdningen
  lägger till `.part`. Detta bekräftar ett filnamnslängdsproblem för dessa
  filer, inte ett P4-specifikt SD-hastighetsfel. Det förklarar inte ensamt
  tidigare lyckad-uppladdningsloggar, förlorad katalogåtkomst eller GPIO42-
  varningen; de observationerna ska utredas separat.
- Schemat visar ingen separat I²C-RTC. `RTC BAT` är kopplad till P4:s
  `ESP_VBAT`. I²C-skanningen i bootloggen visar bara `0x18`, `0x40`, `0x5D`.
- SD-kortets VDD styrs av Q1/AO3401 via **GPIO45, aktiv låg**.
  LDO4 försörjer SD-IO/pullups, inte själva kortets VDD.
- Batteriets GPIO20 är **ADC1 kanal 4**, med R12/R15 = 200 kΩ/100 kΩ.
- v0.22.2 på fysisk P4: ägaren bekräftar rätt batterivärden, Karaoke med
  musik och fungerande äventyr från SD. Webbdiagnostiken visar monterat
  SD (4-bit, 10 MHz), ES8311 igång och intern RTC `OK` efter NTP.
- Intern FFat är fortfarande omonterad. Webbens gamla reparationsväg
  krävde felaktigt en redan monterad FFat och hjälpte därför inte.
  v0.22.3 tar bort det kravet och kan formatera/montera den tidigare
  valda partitionen efter uttrycklig adminbekräftelse.
- Ägaren rapporterar att efter USB-flash av partitionstabellen använder P4
  hela flashen och FFat visar 22 172 kB. Stora SoundFonts fungerar på P4;
  mindre SoundFonts på S3 medger fler samtidiga röster. Karaoke-layouten
  fungerar på båda korten. Detta verifierar inte fjärrspel mellan enheterna.

### Beslut

- Senaste releaser föredras (ESP-IDF 6.1, LVGL 9.6). Waveshare-BSP:n låser
  LVGL 9.5 och egen LVGL-adapter; vi använder den bara som referens för stift,
  panelsekvens och timing. Egna drivrutiner bakom samma `board_*`-API.
- Ett `HwProfile` per kort väljs i Kconfig och är bundet till target.
- Gemensam `sdkconfig.defaults` + `sdkconfig.defaults.<target>`; inget
  `CONFIG_IDF_TARGET` i den gemensamma filen. Bygg med separata katalogen
  `build_esp32s3` / `build_esp32p4`.
- Firmwareartefakter namnges per kort. En OTA-fil för fel kort ska avvisas.
- Wi-Fi-API:t i `my_wifi` behålls; på P4 levereras det av `esp_hosted` 3.x
  mot C6 (IDF ≥ 6.1 kopplar `esp_wifi` direkt till esp_hosted, så
  `esp_wifi_remote` behövs inte).
- Bara P4 rev v3.x stöds (`CONFIG_ESP32P4_REV_MIN_300`, CPU 400 MHz).
- Första installation på ett kort: `build/merged.bin` från CI-artefakten
  skrivs på adress `0x0` med esptool/esptool.js. Därefter OTA-filen
  (`MyEsp_OnTheRoad.bin`).
- Komponentlås per target: `dependencies.lock.esp32s3` och
  `dependencies.lock.esp32p4` (rot-`CMakeLists.txt`).

## I. Byggsystem för två targets

- [x] Plan och återstartsdokument (detta dokument).
- [x] Kconfig: profil bunden till target (`ES3C35P` ↔ S3, `P4_43` ↔ P4).
- [x] `sdkconfig.defaults` uppdelad i gemensam + `.esp32s3` + `.esp32p4`.
- [x] Stift per profil (`board_pins_es3c35p.h`, `board_pins_p4_43.h`).
- [x] Källfiler per profil i `main/CMakeLists.txt`; P4-beroenden bara för P4.
- [x] CI-matris: S3 och P4 byggs i varje PR, artefakter
  `firmware-esp32s3-…` och `firmware-esp32p4-…`.
- [x] README: byggkommandon för båda korten.

## II. Första körbara P4-bygget: grafik

- [x] MIPI-DSI-buss, LDO för DSI-PHY, ST7701-initiering, DPI-panel 480×800
  RGB565 (timing från Waveshare-BSP 1.0.1).
- [x] `my_lvgl` flush mot DPI-ramminnet, rotation 180° och karaoke-landskap
  via LVGL-mjukvarurotation.
- [x] Bakgrundsbelysning GPIO26, LEDC PWM, inverterad.
- [x] GT911-touch på I²C GPIO7/8, adress `0x5D`/`0x14`, polling utan INT.
- [x] I²C-skanning på delad buss.
- [x] Ingen RGB-lysdiod: `Rgb` blir no-op utan att påverka appen.
- [x] Startskärmen visar rätt kortnamn/upplösning.
- [x] CI-bygge för P4 grönt.
- [ ] **Hårdvara:** färgtest, startskärm och huvudmeny syns; touch träffar rätt.

## III. P4-kringutrustning

- [x] microSD: SDMMC slot 0 (IO MUX), on-chip LDO kanal 4 för IO-matning;
  avmontering får inte stänga SDMMC-värden som C6-länken använder.
- [ ] Ljud: ES8311 med I²S MCLK13/BCLK12/WS10/DOUT9/DIN11, förstärkare
  GPIO53 (aktiv hög).
- [x] Batteri: ADC-drivrutin väljer kanal från kortets GPIO (S3 GPIO8,
  P4 GPIO20); P4 har förvald skala 3000 permille. Sparad egen kalibrering
  behålls; noll/reset återgår till kortets standard. Hårdvarutest återstår.
- [x] RTC: intern P4-timer bakom `MyRtc`, separat från S3:s DS3231.
  NTP/manuell tid skapar en betrodd UTC-ankring i RTC-minne. Diagnostik
  visar rätt källa och ingen påhittad temperatur. Hårdvarutest återstår.
- [ ] RTC/VBAT: kontrollerad deep sleep och verifierad backup vid förlust
  av huvudmatning. P4:s VBAT kräver rätt viloläges-/strömsekvens; en
  plötslig avstängning får inte utlovas fungera som en fristående DS3231.
- [x] SD: explicit styrning av kortmatning GPIO45, strömcykel vid
  återmontering/fel och 1-bit-fallback. Från v0.23.10 körs SD på 40 MHz,
  samma klocka som C6-SDIO, även vid återhämtning.
  Felkod exponeras i webbdiagnostik. Slot 1/C6 lämnas igång.
- [ ] **Hårdvara:** verifiera att SD håller sig läs-/skrivbart samtidigt
  som Wi-Fi används, och att återmontering fungerar efter timeout.
- [x] v0.23.8: P4-diagnostik med frame pointers och oberoende SD-kommandosampling
  på CPU 1; pausbar SD-loggning och RAM-only ZIP. Ägarens seriella logg
  2026-10-31 bekräftar IDLE0-watchdog med `fs_upload_sd` på CPU 0.
- [x] Reproducerat med v0.23.8, med SD-loggning både på och av. Svars-timeout
  under CMD25 lämnar kortet i mottagningsläge (`r1=00000c00`). Därefter
  frågar ESP-IDF kortets status (CMD13) i 5 s på CPU 0 och `IDLE0`-watchdogen
  slår till. SD-loggern är inte orsaken.
- [x] v0.23.9 på hårdvara, 20 MHz: ingen watchdog, CMD12 tar kortet ur
  mottagningsläget och återmonteringen går snabbt. Skrivningen misslyckas
  fortfarande.
- [x] v0.23.10: två Wi-Fi-uppladdningar på 29,3 och 265,8 MB slutförda
  med SD på 40 MHz. Ägarens logg visar inga SD-fel, watchdogs eller
  återmonteringar efter v0.23.10-starten. Längre belastningstest återstår.
- [x] v0.23.11: båda slotar loggade faktisk klocka 50000 kHz och tre
  uppladdningar slutfördes utan SD-fel/watchdog. Unison skrivtid förbättrades
  cirka 3,3% i medel. Ägaren valde 40 MHz för liten vinst mot eventuell risk.
- [x] Felsökningsresan, bevisgränser och återanvändning på fler P4-kort
  dokumenterade i [SD/Wi-Fi-utredningen](P4_SD_WIFI_INVESTIGATION.md).
- [x] v0.23.12: fyra SD-uppladdningar med samordnad återhämtning efter
  att överföringarnas filer stängts. Normal Info-loggning, valbara nivåer
  och separat tillfällig SD-spårning i Diagnostik.
- [ ] Hårdvara v0.23.12: flera stora filer samtidigt, hashkontroll,
  avbrutna överföringar och återhämtning med flera filhållare.
  Verifiera loggnivåer, SD-spårningens timeout och normalnivå efter omstart.
- [x] Ägarens v0.23.12-logg: 199 små MIDI/KAR-uppladdningar slutförda
  (9 199 403 byte), utan nya SD-fel/watchdog. Hit_Trax med befintliga filer
  gav 25 HTTP-parserfel, inte SD-skrivfel.
- [x] v0.23.13: läs färdigt hoppade HTTP-kroppar före svar och dränera
  tidiga async-avslag före socketåteranvändning; stäng vid avbruten kropp.
- [x] Hårdvara v0.23.13: ägaren har flashat och provat Hit_Trax-rättningen
  och rapporterar att den fungerar klockrent. Leveransen är godkänd och mergad.
- [x] Ägarrapport 2026-11-01: senaste bygget är installerat på båda enheterna;
  filkopieringens nya status/presentation upplevs som mer logisk och fungerar
  bra. Inga hash- eller långtidsresultat rapporterade.
- [x] Ägarrapport 2026-11-01: ett specifikt Samsung 32PRO-SD-kort ger åter
  många skrivfel efter en period med fungerande filhantering och bedöms av
  ägaren som trasigt. Det är okänt om kortet var defekt från början eller
  skadades under tidigare tester. Kortet är därför en bekräftad
  hårdvarufelkälla i den historiska felsökningen, men förklarar inte i sig
  mjukvarufel som redan reproducerats eller åtgärdats.
- [ ] Undersök P4-loggens `host controller with slot registered` och
  `conflict found for GPIO[42]` vid återmontering. Bekräfta om GPIO42-
  konfliktrapporten är förväntad efter SD-slotens avregistrering eller om
  pin-matrisen inte städas korrekt. Fastställ vilken operation som först
  aktiverar återhämtningsläget och rapportera det ursprungliga SD-felet
  separat från Wi-Fi-roaming/avbruten HTTP-uppladdning.
- [x] Långa FAT-filnamn på båda korten: höj/verifiera LFN-gränsen och
  samordna filhanterarens validering med FAT-konfigurationen och temporära
  uppladdningsnamn. Avvisa för långa namn med tydligt fel före skrivning.
  Lägg regressionstest för de två rapporterade namnen, gränsfall och
  `.part`-suffix; verifiera att befintliga filer inte skadas vid fel.
  Implementerat i v0.23.2; fysisk gränsfallsprovning följs i avsnitt X punkt 8.
- [ ] **Hårdvara:** SD läses/skrivs, ljud hörs, batteriprocent rimlig.
- [x] **Hårdvara v0.22.2:** SD-läsning för Adventure/Karaoke, ljud och
  batterimätning bekräftade av ägaren. Längre SD-stabilitetstest återstår.
- [x] **Hårdvara v0.22.2:** intern RTC sätts av NTP och rapporterar `OK`.
  Betrodd tid efter mjukvaruomstart och VBAT-retention återstår att prova.

## IV. Wi-Fi via ESP32-C6 (ESP-Hosted)

- [x] `esp_hosted` 3.x (SDIO, C6 som slav) initieras på P4;
  Wi-Fi-anslutning bekräftad av ägaren med v0.22.0.
- [x] `my_wifi`, mDNS, webbserver, NTP och app-webb-OTA fungerar på P4.
  Ägaren bekräftar båda kortens senaste firmware efter v0.22.6-test.
- [x] Visa C6-firmwareversion och värd/slav-kompatibilitet i diagnostik.
  Implementerat enligt avsnitt X punkt 1; fysisk mismatch-provning återstår.
- [x] Webb-OTA kontrollerar nu C6-version och kräver firmware ≥2.6.0
  innan en uppdatering kan aktiveras; system-RPC saknas/är för gammal ger
  ett tydligt fel med hänvisning till återställningskontakten.
- [x] **Hårdvara v0.22.6:** ägaren bekräftar funktion på både S3 och P4.

## V. OTA för C6-radiochippet

- [x] Uppdatera C6 från P4 med ESP-Hosted RPC OTA (`begin/write/end/activate`).
  Administratörs-PIN kontrolleras; app-headern måste vara ESP32-C6; enheten
  startar om efter aktivering för att återansluta till radion. Host-OTA finns
  bara på P4 med Host-radio; S3-app-OTA påverkas inte.
- [x] CI bygger `host_fw.bin` från ESP-Hosted MCU-repositoryns aktuella
  källrevision `78b1c1c43c02b0c4e898cf87f94679278b1ddaff` i den separata
  artefakten `host-fw-esp32c6-78b1c1c`. C6-byggprojektets dubbla OTA-slots
  är 0x1C0000 byte; webb-OTA avvisar större filer.
- [x] Kontrollera C6-version och värd/slav-kompatibilitet i diagnostiken
  vid uppstart. Flyttad till avsnitt X punkt 1.
- [ ] Dokumentera återställning via C6:s 4-poliga flashkontakt.
- [x] **Hårdvara:** C6-OTA från fabriksfirmware till 3.0.10 verifierad av
  ägaren; efter omstart rapporterar `eh_init_evt` host=3.0.10
  coprocessor=3.0.10 (match) och Wi-Fi fungerar.

## VI. UI för 480×800 och fler upplösningar

- [x] **Hårdvara v0.22.4:** ägaren bekräftar ren skärmväxling följd av
  OTA-progress, utan tidigare startflimmer. De flesta spel samt Karaoke
  har provats och fungerar; detta ersätter inte full layoutverifiering.
- [x] v0.22.6: startskärm, Wi-Fi-nätlista, lösenordshjul och
  anslutningsvy beräknar layout från skärmstorlek och aktuella
  radhöjder. S3 Normal behåller tidigare startgeometri; P4 fyller
  skärmen med större logga, rader och namn. Inställningsskärmen använder
  också hela P4-skärmen.
- [x] v0.22.6: sparad textstorlek (NVS `text_size`, enhet + webb/API):
  Liten / Normal (standard) / Stor på båda korten, Extra stor bara på
  skärmar med kortsida ≥ 400 px (P4). De fyra textrollerna
  `my_font_14/18/24/36` byts tillsammans (12/16/20/32, 14/18/24/36,
  16/20/28/40, 18/22/32/44 px) via `MyFonts::apply()`; typsnitten
  genereras reproducerbart med `tools/gen_fonts.sh`. Ändringen gäller
  när huvudmenyn byggs om (direkt efter Spara på enheten, nästa
  menyvisning vid ändring från webben). `tests/test_text_size_layout.py`
  kontrollerar start/Wi-Fi-layout för alla nivåer på båda upplösningarna.
- [x] **Hårdvara v0.22.6:** ägaren bekräftar att ändringarna är testade på
  båda enheterna. Fortsätt notera eventuella layoutproblem i senare test.
- [ ] Ta bort fasta 320×480-koordinater (inställningar, Wi-Fi, Yatzy,
  Adventure-setup) och använd `ui_metrics`/aktuell skärmstorlek.
- [ ] Typsnitt och träffytor skalas för större skärm. Textstorlek finns
  (v0.22.6); träffytor i spelen är kvar att skala.
- [ ] Layouttester för 320×480 och 480×800 för alla huvudskärmar.
- [ ] **Hårdvara:** alla appar användbara på båda korten.
- [x] v0.23.24: animerade startsidesbilder med sparat på/av i Administration
  och PIN-skyddad webbinställning; inga bildbyten med släckt/inaktiv startsida.
- [ ] **Hårdvara:** prova animationernas utseende/flyt, på/av, sömn/väckning
  och förbrukningsskillnad på S3 och P4.
- [ ] **Hårdvara:** verifiera statusradens navigation och reglage, lokal
  admin-PIN-inmatning, undermenygruppering, statiska spelbilder,
  äventyrsomslag/fallback och kortens text-/bildlayout på S3 och P4;
  värdtester ersätter inte provning av de fysiska skärmarna.

## VII. Release, app-OTA och säkerhet mot fel kort

- [x] Kort-ID i firmware; web-OTA avvisar bild för annat kort.
- [x] `tools/firmware_release.py` och release-workflow per kort.
- [x] Partitionstabell för 32 MB på P4 (större app/FAT, separat C6-artefakt).

## VIII. Prestanda och P4-möjligheter

- [x] Strömsparning på båda korten: första steg är släckt bakgrundsljus
  med touch kvar för väckning, inte deep sleep eller avstängning.
  Första väcktrycket ska inte samtidigt aktivera en spelkontroll.
- [x] Ägarens val: automatisk och manuell släckning, även i spel/Karaoke
  med fortsatt spel/ljud. Väcktrycket får bara väcka; ett nytt tryck
  kräver släppt finger och minst 250 ms efter väckning. Implementerat i
  v0.22.5 med gemensamt filter före LVGL:s pointerhändelser.
- [x] Sparad tidsgräns i enhetens inställningar och webb/API:
  Av (standard), 30 s, 1/2/5/10/30/60 min. Manuell släckning finns i
  Inställningar från huvudmenyn. Vald ljusstyrka bevaras även om den
  ändras via webben medan skärmen är släckt. OTA väcker och håller tänt.
- [ ] **Hårdvara v0.22.5:** verifiera auto/manuell släckning och väckning
  i spel, Karaoke och menyer på båda korten. Första trycket/ett hållet
  väcktryck får inte spela, navigera eller flytta något; prova även ett
  snabbt andra tryck inom 250 ms. Starta OTA med skärmen släckt.
- [x] P4-knappar kontrollerade mot schema: power/Key3 går till U20:s
  KEY-ingång, inte till P4 GPIO. BOOT/Key2 är GPIO35 och kan läsas under
  drift, men är inte deep-sleep-wake-kompatibel. Touch pollas utan wake-INT.
- [x] Välj RTC-/viloväg för P4: separat RTC-GPIO-knapp + kontrollerad
  VBAT-deep-sleep, light sleep med huvudmatning kvar, eller separat kalender-RTC.
  Ägaren har monterat DS3231 på P4. v0.23.15 väljer den automatiskt vid
  I2C-adress 0x68, annars används intern RTC. Ägaren rapporterar
  2026-11-01 att RTC fungerar perfekt med DS3231. Enskilda testfall
  (temperatur, RESET och strömavbrott utan NTP) är inte specificerade.
  DS3231 löser kalender-RTC-behovet; deep sleep är fortsatt en separat
  möjlig energisparfunktion.
  Se [hårdvarureferensens RTC-avsnitt](Waveshare_ESP32-P4-WIFI6-Touch-LCD-4.3_Hardware_Reference.md#rtc-retention-known-limits-and-possible-next-steps).
  Ägartest 2026-11-01 utan Wi-Fi/NTP: omstart via webben behåller betrodd
  RTC-tid. Fysisk RESET-knapp ger "väntar på NTP/manuell tid" och `?`,
  vilket stämmer med att koden bara godtar mjukvaruomstart/deep sleep.
  Uppmätt med v0.23.14: RESET-knappen ger samma power-on-reset som
  strömavbrott. RTC-räknaren börjar om från 0 och RTC-minnet är skräp.
  Intern RTC kan alltså inte bevara tiden; kvarvarande vägar är extern RTC
  eller kontrollerad VBAT-deep-sleep.
- [x] v0.23.14 hårdvarutestat av ägaren: "last alive" loggas efter omstart
  via webben på båda korten. RTC-minnet tappas vid power-on (P4
  RESET/strömavbrott, S3 power-on) och tiden blir osäker (`?`).
- [ ] Testa P4-tid utan Wi-Fi efter Diagnostik → Testkrasch, både Panic
  (`reset=4`) och Watchdog (`reset=5`, interrupt-watchdog), samt att core dump lagras.
- [ ] Utred S3:s spontana panic-omstarter på v0.23.13. Ägarens export
  visar sju panic-boots, lagrat core dump och korrupt intern FFat
  (256 av 257 rotposter med ogiltiga namn vid senaste boot).
  Exporten innehåller ingen kraschstack; samla core dump/seriell panic
  före slutsats eller reparation. USB-matning är inte fastställd som orsak.
  Ägaren rapporterar att FFat-problemet återkommer efter upprepade
  reparationer på S3, medan P4:s interna flash fungerar bra.
  Den exporterade historiken visar redan 128 rapporterat ogiltiga rotposter
  på v0.23.2, före nattens panic-omstarter; på v0.23.12 ökar antalet till 256.
  128 FAT-poster motsvarar 4096 byte (32 byte per diskpost), vilket motiverar
  granskning av rå katalog-/sektordata men inte bevisar en sektorbugg.
  Båda targets använder samma FAT/WL-kod och 4096-byte WL-sektorer;
  partitionstabellerna överlappar inte i källan. Verifiera även S3:s faktiskt
  flashade partitionstabell innan den utesluts.
  Serielogg 2026-11-01 verifierar även faktiskt flashad S3-tabell: samma
  offset/storlek som `partitions.csv`, 16 MB flash, inga överlapp.
  Spontan v0.23.14-krasch avkodad med exakt matchande ELF
  (SHA256 börjar 756290538): LoadProhibited på adress 0 i SPI-avbrottet,
  `spi_bus_lock.c:591` → `spi_bus_lock_bg_exit` → `spi_intr`.
  Där försöker IDF v6.1 återuppta `lock->acquiring_dev`, som saknas.
  Avbrottet avbröt ljudmixern; ljudfunktionerna i stacken är inte i sig
  bevis för ett ljudfel. S3-skärmen använder SPI2 och blandar pollade
  kommandon med köade DMA-färgöverföringar. Utred bus-lock-race och
  eventuell minneskorruption; ingen rotorsak är ännu bevisad.
  Efter denna panic loggas föregående körnings last-alive-tid och
  DS3231 är OK (OSF 0). Core dump sparas med giltig checksumma.
  Senare export 2026-11-01 (17:53 lokal tid) visar v0.23.14 boot #31
  med panic och kvarvarande last-alive-tid. FFat-räknaren är fortfarande
  256 av 257; ingen ytterligare försämring syns i räknaren. Ingen
  kraschstack finns i denna export, så samma SPI-fel är inte bekräftat.
  Ny serielogg 2026-11-01 från v0.23.15 bekräftar två ytterligare
  LoadProhibited på adress 0 i samma `resume_dev_in_isr` /
  `bg_exit_core` → `spi_bus_lock_bg_exit` → `spi_intr`.
  Avkodning med exakt matchande ELF (SHA256 börjar `a199c9825`,
  CI run 41326171656). Första avbrottet avbröt ljudmixern, det andra
  CPU:ns idle-task; felet kräver alltså inte att ljudmixern kör just då.
  Båda visar samma fel-PC `0x40376b11` och samma SPI-stack.
  Boot #33/#34 behåller last-alive och verifierar core-dump-checksumman.
  FFat-räknaren ligger kvar på 256 av 257. SPI-felvägen är nu upprepad,
  men bus-lock-race kontra minneskorruption är fortfarande oavgjort.
  Rådump 2026-11-01 verifierad: FFat + core dump är exakt 0x5F0000 byte.
  Båda WL-v2-tillståndskopiorna (partitionsrelativt 0x5D3000/0x5D9000)
  har giltig CRC, samma dummy-position 238 och flyttvarv 0. IDF:s
  adressöversättning lämnar därför rotkatalogsektorerna 0x3000/0x4000
  på samma fysiska offset. Båda innehåller exakt 4096 byte 0xFF.
  Nästa sektor har `EVENTS.LOG` och därefter tomma poster, vilket matchar
  256 ogiltiga + en giltig post. Detta bekräftar katalogskada, men inte
  fysisk flashskada eller vilken avbruten skrivning som orsakade den.
  Core dump har giltig SHA256, ELF-id `a199c9825` och fel-PC `0x40376B11`,
  samma SPI-fel som de tidigare serieloggarna.
  Espressifs upstream-fix `a16c00376b85ffcf48b1ba53e96d83dd47f76fd5`
  rättar just en TOCTOU-race i `bg_exit_core`: använd en stabil lokal
  pekare efter kontrollen, inte flera läsningar av den föränderliga
  `lock->acquiring_dev`. Även idle-task förekommer i upstream-rapporten.
  v0.23.18 backportar exakt denna rättning endast för S3, i byggkatalogen
  med SHA256-kontroll av både original och resultat. P4/installerat SDK
  lämnas orörda. CI och ägarens längre kraschtest återstår; inte ännu
  hårdvarubevis för att alla S3-krascher försvinner.
  Ägarrapport 2026-11-01: intern FFat formaterad, återlagda flashloggar
  raderade och omstart utförd via webben. Ingen efterföljande
  hälsokontroll eller längre stabilitetsperiod är ännu rapporterad.
  S3 lämnas på v0.23.18 under observation; nästa strömspararbete fokuserar
  på P4 utan att kräva att S3 uppdateras.
  Uppdaterad ägarrapport 2026-11-02: S3 har därefter uppdaterats till
  v0.23.22 och gått många timmar utan krasch; intern flash är fortsatt
  okej. Detta stärker SPI-rättningen men anger ingen exakt testlängd och
  är inte bevis för att alla möjliga krascher är borta.
  **Formatera inte FFat innan råpartitionen och läsbara filer har säkrats.**
  Den manuella reparationsvägen säkerhetskopierar bara `players.bin` och
  `events.log`, inte alla filer/sparningar, och en formatering raderar övrigt
  innehåll. Filsystemet monteras redan vid boot; formatering behövs inte för
  att enheten ska starta. Efter rådump/backup kan ren formatering användas
  som kontrollerat jämförelsetest med känt fungerande SD-kort. Samsung
  32PRO-kortets bekräftade skrivfel är ett separat fel och får inte blandas
  ihop med den interna FFat-utredningen.
  Hälsokontrollen räknar alla namn med byte utanför ASCII som ogiltiga, även
  giltiga Unicode-namn; dess 256/257-räknare ensam är därför inte bevis för
  fysisk flashskada. Rå katalog-/sektordata behövs för att fastställa skada.
  Trolig mekanism (kodgranskning, ej bevisad med rådump): IDF:s FAT-diskio
  (`ff_wl_write`) raderar en 4096-byte-sektor och skriver den sedan i två
  separata anrop. En reset däremellan (panic, strömavbrott, USB-urkoppling)
  lämnar sektorn som 0xFF = 128 katalogposter med ogiltiga namn, vilket
  stämmer med stegen 128 → 256. `MyLog` gör fopen/append/fclose per händelse
  på `/ffat/events.log`, så rotkatalogen skrivs om ofta. S3:s många
  panic-omstarter ökar risken. Partitionstabellen i källan är korrekt
  (16 MB exakt, inga överlapp, 4 KB-justerat).
- [ ] Mät faktisk förbrukning och batteritid med skärmen släckt på båda
  korten. Touch-väckning innebär fortsatt aktiv elektronik; lova inte
  deep-sleep-förbrukning eller beräkna drifttid linjärt från batteriprocent.
- [x] Inför femminutershistorik på SD för batterispänning, tidskälla,
  boot-ID/drifttid, aktiv tid per spel, bakgrundsbelysning/skärmtid,
  Wi-Fi-status, lagringsöverföringar och ljud/volym. Komplettera med
  händelser, filrotation och synliga tappade poster. Batterispänning är
  inte uppmätt ström; faktisk energimätning kräver extra mätutrustning.
  Intern flash som destination väntar tills S3:s FFat-problem är utrett.
  v0.23.16 implementerar valbar SD-CSV med rotation och tappade poster,
  sessions-/skärm-/Wi-Fi-/ljudtid samt SD/FFat-byteantal. Verifiera flera
  intervall och CSV-nedladdning på båda korten innan punkten stängs.
  Ägaren rapporterar (2026-11-01) att SD-loggningen är igång och att
  CSV-filerna ser bra ut; analys av en längre körning återstår.
  Se [mätfält och begränsningar](POWER_HISTORY.md).
  Implementation klar; separat hårdvaruchecklista för retention nedan kvarstår.
- [x] v0.24.3: ersätt power-loggens 16-filsring med UTC-dagsfiler,
  bootfil vid osäker tid och gallring till högst 150 matchande loggfiler
  när en ny fil skapas. Behåll CSV-schema och femminutersintervall.
- [ ] Hårdvaruverifiera v0.24.3 på S3/P4: samma dagsfil efter omstart,
  osäker tid → säker tid, UTC-midnatt och gallring av äldre loggar.
- [ ] Hårdvarutesta v0.23.16:s valbara viloläge på S3/P4: Wi-Fi och
  I2S/förstärkare stoppas endast utan spel/överföring, touch återställer
  inställningar/nätverk och SD-historiken fortsätter. Jämför urladdning;
- [x] Lägg till kontrollerad omstart under enhetens lokala Inställningar
  tillsammans med strömspararbetet. Återanvänd webbens omstartsväg och
  skydda pågående skrivningar/OTA; bekräfta innan osparat spel lämnas.
  v0.23.19 implementerar bekräftelse, gemensam fördröjd omstartsuppgift,
  överförings-/OTA-spärr och stopp av FFat-händelselogg före omstart.
  Ägaren bekräftar (2026-11-01) att omstart via enhetens Inställningar
  fungerar bra.
- [ ] P4 v0.23.19: ekoläget skickar ST7701 display-off/sleep-in och
  sleep-out/display-on vid touch, innan bakgrundsbelysningen återställs.
  Kontrollera återkommande vila/väckning, första tryckets skydd,
  rotation/landskap efter väckning och felstatus. CPU/touch och DSI-stream/
  panelmatning är fortsatt på. Besparingen ska mätas; S3 ligger kvar
  på v0.23.18 under observation och får ingen ny panelviloväg.
  CPU/touch är fortsatt vakna, inte light sleep.
  Ägartest v0.23.19: vanlig släckning (utan eko) släckte bara ljuset.
  v0.23.20 låter P4-panelen sova vid all skärmsläckning. Ägaren
  rapporterar (2026-11-01) att skärmen nu slocknar helt; loggen visar
  "panel asleep"/"panel awake" vid upprepad släckning och touchväckning.
  Uppdaterad ägarrapport 2026-11-02: mycket svagt ljus finns fortfarande.
  Schemat skiljer GPIO26/PWM från GPIO33/BL_EN till AP3032; firmware styr
  ännu inte EN. Full bakljusavstängning är alltså inte verifierad.
  Effektmätning och lång körning återstår.
- [ ] P4: styr separat bakljus-enable GPIO33 enligt schemat och prova
  restljus, ljusstyrka och upprepad vila/väckning. Se
  [utredning och nattloggsanalys](POWER_HISTORY.md#p4-fortsatt-strömsparutredning-2026-11-02).
- [ ] P4: separat nätanslutet sparläge; jämför befintlig MIN_MODEM,
  MAX_MODEM/listen interval och C6 iTWT med verifierat AP-avtal. Webben
  ska förbli nåbar; mät latens, mDNS, roaming och överföringar.
- [ ] P4: stoppa DPI via säker drivrutinslivscykel före DFS-utvärdering.
  IDF v6.1:s DPI-objekt håller CPU_FREQ_MAX, DSI-bussen NO_LIGHT_SLEEP.
  Utvärdera 400/200/100 MHz och 40 MHz tomgång för kortets revision 3.2;
  visa faktisk klocka/lås. Automatisk light sleep är ett separat senare steg.
- [ ] Verifiera v0.23.17 på S3/P4: läsbara tidszonval på display/webb,
  sommartid och namnbyte i boot/huvudmeny, samtliga webbsidors gemensamma
  statusrad/meny samt DHCP/mDNS. v0.23.17 inkluderar historik/viloläge
  från v0.23.16, vars CI-bygge stoppades av en volatile-kompilatorvarning.
- [ ] Rivningsfri uppdatering (dubbla ramminnen/vsync) och PPA/DMA2D.
- [ ] Mätning av FPS och minne på båda korten.

### Strömsparutredning (v0.23)

- **Wi-Fi:** nuvarande S3-läge är `WIFI_PS_NONE` för låg webblatens. Den säkra
  första kandidaten är `WIFI_PS_MIN_MODEM` endast när skärmen är släckt; det
  är implementerat bakom skärmsläckningen. MIN_MODEM sover mellan access-
  punktens DTIM-beacons. `WIFI_PS_MAX_MODEM` kan sova längre men kräver lämpligt
  station-`listen_interval` och kan öka latens/missade paket. ESP-Hosted 3.0.10
  har RPC-stöd för `esp_wifi_set_ps()` och stationens listen interval; OnTheRoad
  sätter inte ett eget intervall. C6-beteende, strömvinst och återanslutning
  måste mätas på våra S3 respektive P4+C6; inga projektspecifika mätvärden finns.
- **DFS/automatisk light sleep:** `esp_pm_configure()` och
  `CONFIG_PM_ENABLE` kan sänka CPU-frekvensen när lasten är låg, men ingen
  frekvenspolicy är införd. S3 körs med sin befintliga frekvens och P4 med
  400 MHz. I2S/Karaoke kan behöva högre frekvens under rendering; P4:s
  DSI/DPI-vsync/DMA och S3:s QSPI-uppdatering måste verifieras mot PM-lås.
  UART/USB-loggens beteende vid sleep/frekvensändring måste också provas. Ingen
  säkert generaliserbar mW- eller batteritidsvinst är känd.
  Utredning 2026-11-02 verifierar P4:s 400/200/100/40 MHz-nivåer och att
  DSI/DPI:s livstidslås blockerar enbart påslagen DFS/light sleep.
  Se [detaljer, nätanslutna lägen och nattlogg](POWER_HISTORY.md#p4-fortsatt-strömsparutredning-2026-11-02).
- **Pausa Wi-Fi helt:** kan minska förbrukning mer än modem-sleep men bryter
  webbtillgänglighet och kräver återanslutning vid väckning. Av/på-vägen
  finns nu i det valbara ekoläget, men återanslutningstid/strömvinst är inte
  mätt. Vanlig skärmsläckning behåller anslutningen med MIN_MODEM.
- **Deep sleep/touch:** deep sleep stänger av körande spel/ljud/Wi-Fi och
  återstartar appen. Touch kan väcka endast om controllerens INT är kopplad till
  en RTC/LP-wake-kompatibel GPIO; I2C är inte aktiv som wake-källa. S3 INT är
  GPIO47, inte RTC GPIO på ESP32-S3. P4 touch INT är inte ansluten (`-1`), och
  touch pollas. Deep-sleep touch-wake är därför inte tillgänglig med nuvarande
  pinmap. Väcktiden omfattar boot, enhetsinitiering och Wi-Fi-anslutning; den är
  inte mätt och blir längre än ren backlight-väckning.

## IX. Fler kort i framtiden

### Waveshare ESP32-P4-WIFI6-Touch-LCD-7B (beställd)

Referens: <https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-7B> (kodexempel). Enligt ägaren liknar kortet
4,3"-kortet: samma ljudkretsar och samma RTC (kopplas på I2C). Skillnader:

- Display: styrkrets EK79007, 1024×600 (MIPI-DSI), i stället för 480×800.
- Touch: GT911.
- Lägg till kortet enligt guiden nedan (`HwProfile`, `board_pins_<id>.h`, displaydrivrutin bakom `board_display.h`).
  `Display::framebuffer()` och skärmdumpen antar idag 480×800 RGB565 och ska läsa upplösningen ur profilen.
- [ ] Hämta pinkarta, init-sekvens för EK79007 och touchadress ur Waveshares exempel; verifiera mot ägarens kort innan något anges som verifierat.

### Handkontroll över BLE (8BitDo Pro 3, beställd)

- Pro 3 pratar Bluetooth (BLE-HID, "D"-läget för Android/Apple/SteamOS; "S" är Switch). Parkoppling enligt manualen: läge D, tryck Start, håll Pair 3 s (LED rullar), välj "8BitDo Pro 3". Även 2,4 GHz-adapter och USB finns, men de är inte relevanta för ESP.
- ESP32-P4 saknar egen radio: BLE går via ESP32-C6 (ESP-Hosted). `ble_scan.cpp`/`ble_textkeys.cpp` finns redan för BLE-tangentbord; HID-värd för handkontroll (HID-over-GATT, rapportbeskrivare, bindning) är ny funktion.
- [ ] Undersök om Pro 3 i D-läget går att para som BLE-HID-enhet mot värden (bindning/kryptering) och vilka rapporter den skickar (knappar, hatt, analoga spakar).
- [ ] Mappa handkontrollens riktning/knappar till samma tangentbindningar som pekstyrningen (`game.ini`, `joy.*`/`button`).

### Guide: lägga till ett kort

1. Lägg till ett ID och en rad i `HwProfile::Info` (`main/hw_profile.h/.cpp`):
   namn, upplösning, periferikapacitet, flash/PSRAM, SoundFont-reserv och
   resamplingsstandard. Ange även aktiv fysisk displayyta i µm (eller noll om
   okänd) när källa/mätning finns. Härled pixelpitch/PPI ur upplösning och yta;
   duplicera inte härledda värden. Applikationskod ska fråga profilen om
   kapacitet i stället för att sprida kortvillkor.
2. Lägg kortets GPIO- och busskarta i `main/board_pins_<id>.h`, välj den via
   `main/board_pins.h` och håll kortdrivrutinerna bakom de gemensamma
   `board_*.h`-API:erna.
3. Binda profil till ESP-IDF-target i `main/Kconfig.projbuild`; lägg
   targetflaggor i `sdkconfig.defaults.<target>`. Om kortet behöver annan flash-
   layout ska det ha egen `partitions.<id>.csv`, vald av dess target-overlay.
4. Lägg målberoenden i `idf_component.yml` med target-regler. Lägg till
   drivrutinsfiler i `main/CMakeLists.txt` bakom profilen; undvik spridda
   `CONFIG_IDF_TARGET_*`-villkor i funktionskod.
5. Lägg target/profile-raden i CI-matrisen och verifiera att buildloggen väljer
   rätt profil, SDK-defaults, partitionstabell och beroenden. Lägg till
   hosttest för profilens kapabiliteter och minnesbudgets.
6. Först när stegen är stabila: samla metadata och pin-namn i
   `boards/<id>/board.h` och generera/validera profil- och konfigurationsdelarna
   från den filen. Flytta inte byggval till generering innan CI kan bevisa att
   genererade filer motsvarar targeten.
7. För varje fysiskt kort, uppdatera en separat läsbar hardware reference med
   revision, skärm/touch, knappar och icke-GPIO-kontroller, ljudkedja, ström,
   batteri, radio, lagring och kontakter. Märk källa och status för varje
   icke-trivialt värde. Lägg inte till `ButtonInfo` eller andra generella
   komponentlistor i C++ förrän gemensam firmwarelogik behöver dem.

### Etablerad modell och första fysiska UI-mått

- [x] Fortsätt med den typade C++ `HwProfile::Info` som enda byggtidskälla;
  behåll en mänskligt läsbar hårdvarureferens per kort. Se
  [`docs/HARDWARE_PROFILE_MODEL.md`](HARDWARE_PROFILE_MODEL.md) för gränser,
  utökningsregler och jämförelse med Device Tree/TOML/BSP.
- [x] Lägg till uppskattad aktiv displayyta i µm för S3/P4 och härled
  pixelpitch samt horisontell/vertikal PPI; värdena är ägarens pitchuppgifter,
  inte oberoende panelmätningar.
- [x] Lägg till hostassertioner för båda profilernas pixelpitch/PPI och
  ungefärlig fysisk storlek på 24 px S3 respektive 32 px P4.
- [x] S3/P4-firmware och hosttester gröna i PR #53, Actions-körning
  41641170780; artefakter byggda som v0.24.2.
- [ ] Verifiera aktiva displaymått mot datablad eller noggrann fysisk mätning
  innan fysisk UI-skalning. Ännu inga `ButtonInfo`/`AudioInfo` structs:
  nuvarande pinnamn och referenser räcker tills gemensam kod konsumerar
  semantik som BOOT, RESET, POWER eller skillnader i ljudkedjan.
- [ ] Vid framtida home-assistant HMI eller annat repo: ta med dokumentets
  hårdvaruinventering, faktakällor, osäkerhetsstatus, fysisk storlek kontra
  upplösning, kontroll- och power-path samt profiltestmatris. Återanvänd
  konceptet och gränserna, inte projektspecifika GPIO-värden eller
  ESP-IDF-profiler.

**Rekommendation – hybridgränser:** härled tillgänglig budget från faktiskt
ledigt/största PSRAM-block och flashpartitionernas storlek vid körning. Profilen
anger rekommenderat tak, reserv och standardval för respektive funktion; en
funktion får inte slås av automatiskt bara för att ett annat kort saknar minne.
Varje funktion ska ha en dokumenterad miniminivå och ett kontrollerat
reservbeteende. För Karaoke är nuvarande rekommendation 8 MB PSRAM, 512 kB
SoundFont-reserv och nedsampling på S3; P4-profilen anger 32 MB, 2 MB reserv och
nativ SoundFont-samplingsfrekvens. Större laddningar begränsas alltid av faktisk
ledig PSRAM.

## X. Nästa runda (v0.23, ägarens lista 2026-10-29)

Underlag och detaljer finns i PR-beskrivningen för den här rundan. Ordningen
nedan är arbetsordningen; utredningspunkter ska ge ett dokumenterat svar med
rekommendation innan kod skrivs.

1. **ESP-Hosted-version i webben.** Visa host-/coprocessor-version och
   match/mismatch (samma info som `eh_init_evt: esp-hosted fw versions:
   host=3.0.10 coprocessor=3.0.10 (match)`) i Översikt och Diagnostik, bara
   för kort med Host-radio. Ersätter punkten "Kontrollera C6-version" i
   avsnitt V.
   - [x] Cacha versionen vid uppstart (ingen RPC per webbanrop).
   - [x] Startkontroll/diagnostik: varning vid mismatch eller okänd version.
   - [ ] **Hårdvara:** verifiera match, mismatch och okänd-version-varning på P4.
2. **Karaoke på stor skärm.** P4 visar 4 textrader på övre halvan; resten är
   svart.
   - [x] Centrera texten horisontellt och vertikalt.
   - [x] Antal rader beräknas från skärmhöjd och textstorlek (S3 oförändrat).
   - [x] **Hårdvara, ägarrapport:** Karaoke-layouten har provats på båda
     skärmarna. Den här rapporten gäller layouten, inte fjärrspel.
3. **Kortdefinitioner.** Utred och föreslå hur nästa kort läggs till med i
   princip en definitionsfil (`hw_profile`, `board_pins_*.h`, sdkconfig,
   partitionstabell, CI-matris, `idf_component.yml`-regler).
   - [x] Dokumentera förslaget i "IX. Fler kort i framtiden"; capability- och
     minnesbudgetar ligger i profilen.
   - [x] Rekommendation: automatiska runtime-budgetar med profilens
     funktionsvisa tak/reserver och standardval; ingen automatisk avstängning.
4. **Flash, PSRAM och SoundFont.**
   - [x] P4-tabell med 32 MB flash och 21.875 MB FFat; OTA-offsetar behålls.
     S3-tabellen är oförändrad. **USB:** befintliga P4 måste flasha
     partitionstabellen en gång; se "P4-partitionstabell: USB-migrering".
   - [x] Profilstyrt SoundFont-tak/reserv; S3 behåller 7 MB/512 kB och
     nedsampling, P4 får dynamiskt minnestak/2 MB reserv utan nedsampling.
   - [x] Profilstyrt rösttak: S3 högst 96, P4 högst 192; väljaren visar bara
     värden som ryms inom kortets gräns.
   - [x] Dokumentera SoundFont-storlek kontra PSRAM, samplingsfrekvens och
     kvalitet i `MUSIC_KARAOKE_PLAN.md`.
   - [x] **Hårdvara, ägarrapport:** efter USB-flash av partitionstabellen
     använder P4 hela flashen och FFat visar 22 172 kB. Stora SoundFonts
     fungerar på P4; mindre SoundFonts på S3 medger fler samtidiga röster.
   - [ ] **Hårdvara:** verifiera omstart och OTA efter P4-migreringen.
5. **Stereoljud till webbsidan i Karaoke.** Utred stereoström (idag mono
   22050 Hz från mixen) för P4 och kommande kort; implementera om
   bandbredd/CPU räcker, annars dokumentera varför inte.
   - [x] Utredning och bandbreddsestimat dokumenterade i
     `MUSIC_KARAOKE_PLAN.md`.
   - [x] **Ägarbeslut:** behåll mono i v0.23; stereo kräver en stereo-synt,
     mixer/tap, ringbuffer och webbavkodare, samt CPU-/ljudmätning på P4.
6. **Strömsparning, nästa steg.**
   - [x] Karaoke: håll vaken medan en låt spelar; inaktivitet räknas från
     låtens slut.
   - [x] Pågående spel: dubbel inaktivitetstid innan skärmsläckning.
   - [x] Wi-Fi `MIN_MODEM` när skärmen släcks, av igen vid väckning. Styrs av
     befintlig skärmtimeout/manuell släckning.
   - [x] Utred Wi-Fi/DFS/deep sleep och dokumentera rekommendationerna nedan.
     **Hårdvara:** mät effekt och verifiera återanslutning på båda korten.
   - [ ] **Hårdvara:** P4 display-off/sleep och väckning är införda och
     ägarprovade, men mycket svagt ljus kvarstår enligt rapport 2026-11-02.
     Styr separat GPIO33/BL_EN och verifiera full bakljusavstängning före
     slutgodkännande; panelvila stänger inte av DSI eller CPU.
7. **Spela mellan enheter (Yatzy fjärrspel).** Flera OnTheRoad
   och mobiler/webbläsare på samma nät spelar samma spel; en enhet är
   master. Bygger på befintlig webb-live-vy och WebSocket-platser.
   - [x] Designdokument: upptäckt (mDNS), master-val, protokoll, säkerhet
     (PIN), återanslutning och Yatzy först.
   - [x] mDNS annonserar `_ontheroad._tcp` med protokollversion och stödda spel.
   - [x] Unik MAC-suffix på tjänstinstansen; upptäckaren hämtar SRV/TXT/A även
     när PTR-svaret inte innehåller kompletta serviceposter.
   - [x] Enhetens **Spela tillsammans**-vy hittar protokollkompatibla värdar
     och visar endast aktiva Yatzy-spel med ledig PIN-skyddad webbplats.
   - [x] Värden exponerar ett opakt sessions-ID i `/api/game` och
     WebSocket-`state`/`joined`. Ett `join` med ID avvisas om sessionen ändrats
     eller platsen inte längre är en ledig webbplats; äldre browser-`join`
     utan ID är oförändrad.
   - [x] ESP-klient med värd-/platsval, maskerad PIN-inmatning och den vanliga
     inbyggda Yatzy-skärmen. Snapshot, tur, tärningar och poäng kommer från
     värden; klientens Yatzy-kontroller skickar bara `hold`, `roll` och
     `choose`, och vänteläget blockerar input när någon annan har tur.
     Webbläsarens `/play`-gränssnitt behålls.
   - [x] Återanslutning använder endast vald värd, sessions-ID och plats.
     Bytt session eller upptagen plats stoppar anslutningen och kräver en ny
     join. PIN skrivs inte i loggar och browser-join utan sessions-ID fungerar
     fortsatt.
   - [x] CI-run 41051798946 bygger ESP32-C6-host, S3 och P4; S3-jobbets
     automatiska hostkontroller passerar. ESP-IDF saknas lokalt, så targetbyggen
     görs i CI.
   - [ ] Komplettera fysisk verifiering av den gemensamma Yatzy-skärmen,
     återanslutning och båda värd-/klientriktningarna enligt checklistorna
     nedan.
   - [x] **Hårdvara, ägarrapport:** discovery hittar andra enheter och visar
     deras aktiva spel. Detta är inte ett speltest.
   - [x] **Hårdvara, ägarrapport 2026-10-30:** S3 som värd och P4 som klient:
     P4 anslöt med PIN, väntade på sin tur och kunde spela i den förenklade
     fjärrvyn. Detta verifierar grundläggande kommunikation i denna riktning,
     inte alla spelkommandon eller fullständig hårdvarutestning.
   - [x] **Hårdvara, ägarrapport:** Ägaren bekräftar att spel fungerar mellan
     enheterna och med webben. Exakt kort, riktning och genomgångna moment är
     inte specificerade; checklistan per kort nedan står därför kvar.
   - [x] **Leveransgodkännande 2026-10-30:** Ägaren rapporterar att
     Spela tillsammans är i fungerande skick efter fjärrvyns förbättringar.
     Återanslutning och ospecificerade testmoment är fortsatt öppna;
     godkännandet innebär inte att hela hårdvarumatrisen är verifierad.
   - [ ] **Hårdvara, fjärrspel – väntar på fysisk verifiering:** ESP32-S3:
     [ ] join/PIN [ ] kast/håll/välj [ ] samtidig browser [ ] återanslutning.
   - [ ] **Hårdvara, fjärrspel – väntar på fysisk verifiering:** ESP32-P4:
     [x] join/PIN (som klient mot S3) [ ] kast/håll/välj [ ] samtidig browser
     [ ] återanslutning.
     Full fysisk änd-till-änd-verifiering är alltså inte utförd på något kort;
     den rapporterade P4-klienttestningen täcker inte omvänd riktning eller
     hela testchecklistan.
8. **FAT-långa filnamn och webbuppladdning (v0.23.2).**
   - [x] Aktivera 255 FAT-LFN-kodenheter på båda targets. Validera UTF-8 och
     räkna UTF-16-kodenheter per namnkomponent; avvisa ogiltiga/överlånga namn
     och fullständiga bytevägar som inte ryms i webbgränserna.
   - [x] Webbuppladdning använder unika, korta syskonfiler i stället för att
     lägga `.part` till destinationens basnamn. Staging skapas exklusivt;
     vid ersättning sparas originalet tills den nya filen installerats och
     återställs om installationen misslyckas. URI-gränsen är 1024 byte.
   - [x] Hostregressioner för rapporterade 87/81-teckennamn, 255/256-gränsen,
     UTF-8/UTF-16, temp-/URI-gränser, avbruten staging och befintligt innehåll.
   - [x] Konfliktval vid uppladdning: hoppa över (standard), avbryt eller skriv
     över; hoppa över fortsätter batchen och byter aldrig ut befintligt innehåll.
   - [x] SD-uppladdningar körs en i taget efter rapporterade SDMMC-skrivfel.
     En uppladdning dubbelbuffrar mottagningen i 32 KiB-block och försöker
     använda en 32 KiB intern DMA-kapabel skrivcache, med PSRAM-cache som reserv.
     SD:s öppna filgräns höjs till åtta.
   - [x] Uppladdningsloggen skiljer mottagning, buffertväntan, SD-låsväntan,
     skrivning, flush och stängning åt för prestandadiagnos.
   - [x] **CI:** ESP32-S3, ESP32-P4 och C6-jobbet passerade för v0.23.2 (run 183).
   - [ ] **Hårdvara:** prova 87/81-teckennamnen, Unicode och gränsfall samt
     avbruten/överskrivande uppladdning på båda korten. Verifiering återstår.
   - [ ] **Hårdvara/prestanda:** verifiera uppladdning och återhämtning efter
     SD-I/O-fel på den berörda enheten; watchdog- och kortstatusbeteendet är
     okänt. Upprepa även 144 MB-uppladdningen på båda korten och jämför `recv`,
     `buffer wait`, `SD lock wait`, `write` och `flush`.

9. **Filhantering och SD-kort (v0.23.3).**
   - [x] Lägg till explicit FAT-formatering av SD-kort med två bekräftelsesteg;
     admin-PIN krävs när en sådan är konfigurerad.
   - [x] Webbläsaren kan ladda upp en hel katalog med högst tre mappnivåer;
     befintliga kataloger kan återanvändas och filkonfliktens standard är hoppa över.
   - [x] Dokumentera filhanteringsändringar och ägarrapporterade mätvärden i
     `docs/FILE_MANAGEMENT.md`; höj versionen till v0.23.3.
   - [ ] **CI:** bygg ESP32-S3, ESP32-P4 och C6-jobbet för v0.23.3.
   - [ ] **Hårdvara:** verifiera formatering, admin-PIN, kataloguppladdning och
     återmontering på korten; prestandaresultat är observationsdata, inte garanti.

## Leveranslogg

| Datum | Steg | Status |
|---|---|---|
| 2026-10-30 | v0.23.1 fjärrspel | Ägaren bekräftar fungerande Spela tillsammans efter förbättringarna av fjärrvyn. ESP-klienten återanvänder tärnings-/bägarutseende, separat bo för hållna tärningar, kastanimation och dubbeltryck för poängval. Återanslutning och full testmatris per kort kvarstår. |
| 2026-10-29 | v0.22.6 hårdvarutest + merge | Ägaren bekräftar att båda enheterna är testade; PR #23 mergad till `main`. Start/Wi-Fi/textstorlek fungerar. |
| 2026-10-29 | v0.22.7 Host OTA, namn och P4-inställningar | Host-OTA och `host_fw.bin` CI från ESP-Hosted MCU, enhetsnamn för web/mDNS/DHCP, RGB-kontroller dolda på P4. Första C6-OTA föll på för stora chunkar (1500 B > ~1480 B gräns); efter fix till 1400 B uppdaterade ägaren C6 från fabriksfirmware till 3.0.10 (host=3.0.10 coprocessor=3.0.10, match). |
| 2026-10-29 | Plan | Skapad. |
| 2026-10-29 | I + II (PR #23) | Kod klar, CI grön för S3 och P4 (run 40884855527). Väntar på hårdvarutest av `merged.bin`. |
| 2026-10-29 | Första P4-test | Ägaren bekräftar uppstart och Wi-Fi med v0.22.0 (CI run 40885750801). RTC och batterimätning återstår. |
| 2026-10-29 | Integration med main | PR #19:s multimap, portaler och UI-fixar integrerade i P4-branchen. Versionskonflikt löst till v0.22.1. S3 och P4 gröna för mergecommit `07b5853` (CI run 40887806090); hostkontroller för multimap, Adventure och Karaoke godkända. |
| 2026-10-29 | Kringutrustning v0.22.2 | Intern RTC, P4 batteri-ADC, GPIO45 för SD-kortmatning och återhämtning implementerade i `2ac004b`. Båda targets och hosttester gröna (CI run 40893098350). OTA bekräftad av ägaren på föregående bygge; nytt hårdvarutest krävs. |
| 2026-10-29 | Diagnostik och FFat v0.22.3 | Ägaren bekräftar SD, ljud, ADC och NTP→RTC med v0.22.2. Korrigerar RTC-vänteläge vid start, P4-identitet/upplösning, GT911 firmwarebredd samt uttrycklig reparation av omonterad intern FFat. |
| 2026-10-29 | v0.22.3 byggverifiering | `9a0ea0d`, CI run 40901183845 grön för S3/P4 inklusive MAC-fixen. Ersätts vid leverans av v0.22.4 med OTA-skärmfixen nedan. |
| 2026-10-29 | OTA-skärm v0.22.4 | `e31311a`, CI run 40902453740 grön för S3/P4. P4-appfil nedladdad och SHA-256 verifierad: `a9b8b4c56d372dbaa96c37f4c3f07badc4848cc0d541dc5f52bb180a41e64f34`. Fysisk flimmerkontroll återstår. PR #23 är fortsatt draft, inte mergad; GitHub rapporterar konflikt med main som behöver hanteras inför merge. |
| 2026-10-29 | Skärmsläckning v0.22.5 | Ägaren bekräftar OTA-skärmfixen i v0.22.4 samt de flesta spel och Karaoke på P4. `f7385e2`, CI run 40909089936 grön för båda targets. Automatisk/manuell släckning och väckfilter implementerade; fysisk verifiering på båda korten återstår. |
| 2026-10-29 | Textstorlek v0.22.6 | `4db0df5`, CI run 40924732183 grön för båda targets. Startskärm, Wi-Fi och inställningar skalas efter skärm; textstorlek Liten/Normal/Stor (+ Extra stor på P4). PR #22 (gammal planversion) sammanslagen i main; denna branch behåller den nyare planen. Hårdvarutest återstår. |
| 2026-10-29 | v0.23.0 arbetspaket | ESP-Hosted-diagnostik, Karaoke-layout, profilbaserade SoundFont-budgetar, P4-partitioner, timeoutpolicy, Wi-Fi MIN_MODEM och Yatzy mDNS; utredningar i docs. Target CI och fysisk verifiering ska fortfarande köras. |
| 2026-10-29 | v0.23 X.7 discovery-slice | Enhetens UI filtrerar mDNS-värdar via `/api/game` och visar lediga PIN-skyddade Yatzy-webbplatser. Native WebSocket-join/fjärrstyrning är uttryckligen inte levererad; ESP-IDF-byggen och **Hårdvara**-test återstår. |
| 2026-10-30 | Ägarrapporterad hårdvara | Karaoke-layout fungerar på båda korten. Efter USB-flash av partitionstabellen använder P4 hela flashen och FFat visar 22 172 kB; stora SoundFonts fungerar på P4. Mindre SoundFonts på S3 medger fler samtidiga röster. mDNS-discovery hittar andra enheter och listar aktiva spel. Detta är inte verifiering av fjärrspel; omstart/OTA efter migrering och fysisk Yatzy-omgång återstår. |
| 2026-10-30 | v0.23.1 X.7 sessions-ID-inkrement | `PROJECT_VER` och README bumpade till v0.23.1. `/api/game` och WebSocket-state/joined skickar ett opakt sessions-ID; `join` med ID avvisas vid sessionsbyte eller upptagen/icke-webbplats. Browserformat utan ID bibehålls. ESP WebSocket-klient och fjärr-UI saknas fortfarande. Protokoll-/språktester körda; S3/P4-byggen kan inte köras lokalt eftersom ESP-IDF saknas. Fysisk fjärrspelstestning på båda korten är fortsatt väntande. |
| 2026-10-30 | X.7 ESP Yatzy-klient | ESP-firmware har WebSocket-join, maskerad PIN, värdauktoritativ touch-vy samt lagliga kast/håll/kategori-val. CI-run 41051798946 är grön för C6-host, S3 och P4; S3-jobbets hostkontroller passerar. Fysisk end-to-end-verifiering och samtidig browser-/ESP-testning på S3/P4 väntar. |
| 2026-10-30 | X.7 första ägarrapporterade speltest | S3 som värd och P4 som klient: P4 anslöt med PIN, väntade på sin tur och kunde spela i den förenklade vyn. Grundläggande kommunikation fungerar i denna riktning. Test av alla kommandon, samtidig browser, återanslutning och motsatt riktning återstår; full verifiering på båda korten är fortsatt väntande. |
| 2026-10-30 | X.7 ägarrapporterad gameplay | Ägaren bekräftar att spel fungerar mellan enheterna och med webben. Kort, riktning och detaljerad testmatris är inte angivna; checklisterna för S3/P4 står kvar tills dessa verifierats. |
| 2026-10-30 | v0.23.2 FAT/webbuppladdning | FAT-LFN 255, UTF-8/UTF-16-validering och skyddad staging med återställning; fokuserade hosttester godkända. ESP32-S3/P4/C6 CI passerade i run 183; hårdvaruverifiering återstår. |
| 2026-10-30 | v0.23.3 filhantering | SD-format med bekräftelse/admin-PIN, kataloguppladdning till tre nivåer och hoppa över som standard; mätningar dokumenterade. CI och hårdvaruverifiering återstår. |

### P4-partitionstabell: USB-migrering

P4-layouten har nu två 7 MiB OTA-slotar och 17.875 MiB FFat. App0 ligger kvar
på `0x10000`; app1 flyttas till `0x710000` och FFat till `0xE10000`.
Partitionstabellen kan inte ändras via OTA. Alla befintliga P4-enheter kräver
en engångs USB-flash med den nya layouten.

1. Bygg P4-firmware så att `partitions.esp32p4.csv` används. Anslut USB och
   radera hela flashen, till exempel med
   `idf.py -B build_esp32p4 -D SDKCONFIG=build_esp32p4/sdkconfig -p PORT erase-flash`,
   och skriv därefter firmware med `idf.py ... flash` eller skriv den nya
   `merged.bin` vid offset `0x0`. Enbart skrivning av merged-imagen raderar inte
   gamla FFat-data i området som nu tillhör den nya partitionen.
2. Helradering tar bort NVS-inställningar, nätverk, FFat-data och befintliga
   firmware. Den nya FFat-partitionen är tom och formateras vid första start.
   Kontrollera att FFat monteras innan fortsatt användning.
3. Verifiera OTA till den andra appslotten, omstart och coredump-partitionen.

**Hårdvara:** P4 USB-migrering, FFat-montering, OTA och återstart behöver
verifieras på enheten. S3-layouten ändras inte.

OTA-artefakter för v0.22.5, nedladdade och SHA-256 verifierade:

- S3: `firmware-esp32s3-v0.22.5`, app
  `91553aa60006bbd11bd6997697a3c84d9c021f53c176461926e42f2a78dd6864`.
- P4: `firmware-esp32p4-v0.22.5-unverified`, app
  `f7d00ace3b0f3a2e24527023cca32abc42ec4fc91bee4aca811a012e726aeaa4`.
- Fil i respektive artefakt: `build/MyEsp_OnTheRoad.bin`, inte `merged.bin`.
  Ingen merge utförd.

### OTA-start och P4-flimmer (v0.22.4)

- OTA läser uppladdningen och skriver flash i samma ström, inte först en
  komplett nedladdning till RAM. Tidigare raderade `esp_ota_begin` hela
  målområdet innan första skrivningen, vilket gav flera sekunders väntan.
  Nu används IDF:s `OTA_WITH_SEQUENTIAL_WRITES` för stegvis radering;
  storlekskontroll och verifiering före byte av startpartition behålls.
- P4:s DPI-DMA startas om av avbrott varje bild. Aktiverar
  `CONFIG_LCD_DSI_ISR_CACHE_SAFE` (väljer även cache-säker DW-GDMA) så
  bildöverföringen kan fortsätta när flashoperationer stänger av cache.
  S3-konfigurationen är oförändrad. Flimmerfrihet måste bekräftas på kortet.
- Förändringen körs av installerad firmware: uppladdningen **till**
  v0.22.4 kan fortfarande flimra; testa igen **från** v0.22.4.
- IDF verifierar chip-ID i `esp_ota_end` innan startpartition väljs, så
  S3-app på P4 och omvänt avvisas. Kortprofiler med samma chip skiljs
  inte åt av detta skydd.

### FFat-reparation och startdiagnostik (v0.22.3)

- OTA-appfil som vanligt, sedan **Filer → Intern flash → Reparera intern
  flash**. Kräver admin-PIN om konfigurerad och uttrycklig bekräftelse.
  Detta raderar intern FFat; läsbara profiler/loggar säkerhetskopieras
  först till SD när möjligt. SD, Wi-Fi-inställningar i NVS och firmware
  formateras inte. Ingen automatisk formatering vid uppstart införs.
- Efter lyckad reparation ska aktuell FFat-status visa monterad direkt.
  Startkontrollen är en historisk ögonblicksbild; starta om för ett nytt
  starttest. Misslyckad formatering eller efterföljande mount rapporteras
  som fel, inte som en lyckad reparation.
- Kallstartad intern RTC med fungerande timer men utan betrodd UTC visas
  som väntande, inte trasig. Aktuell RTC-status efter NTP finns under
  Diagnostik; startresultatet skrivs inte om i efterhand.
- Display/touch/PSRAM-namn är inte längre S3-hårdkodade. P4 visar
  480×800, ST7701 MIPI-DSI och GT911 på faktisk I²C-adress. GT911:s
  firmware visas som 16-bitars hex, inte trunkerad till 8 bitar eller
  förväxlad med produkt-ID. Saknade `sketch_*`-fält visas inte som NaN;
  appslotarnas verkliga partitionstorlek visas fortsatt.
- Återkommande `system_api: 0 mac type is incorrect (not found)` kom
  från systemdiagnostikens lokala `WIFI_STA`-MAC-läsning på P4 utan radio.
  Radiofria targets använder nu bas-MAC; Wi-Fi-providern rapporterar
  fortfarande C6:s nätverks-MAC. Ingen sänkning av loggnivå döljer felet.

### Nästa hårdvarutest (v0.22.6)

OTA-artefakter från [CI run 40924732183](https://github.com/Bokbacken/MyEsp-OnTheRoad/actions/runs/40924732183),
fil `build/MyEsp_OnTheRoad.bin`:

- S3: `firmware-esp32s3-v0.22.6`, SHA-256
  `93f52531098dde01d5461f3d5262df565637057b923f770f588ea437fb8b9389`
- P4: `firmware-esp32p4-v0.22.6-unverified`, SHA-256
  `3e6aba9944a7d71c92478a813ed9693ca12099fad25a5d639892569b968c379d`

1. Starta om och se startskärmen; anslut Wi-Fi via enheten (nätlista,
   lösenordshjul, anslutningsvy). P4 ska fylla skärmen, S3 se ut som förut.
2. Inställningar → Textstorlek: prova varje nivå (Extra stor finns bara
   på P4), spara och gå igenom meny, spel, Karaoke och Äventyr. Notera
   skärmar där text klipps eller överlappar. Ändring via webben gäller
   vid nästa visning av huvudmenyn.

### Tidigare hårdvarutest (v0.22.5)

1. Hämta rätt artefakt för kortet enligt ovan från
   [CI run 40909089936](https://github.com/Bokbacken/MyEsp-OnTheRoad/actions/runs/40909089936).
   Installera `build/MyEsp_OnTheRoad.bin` via den fungerande OTA-vägen;
   inte `merged.bin`. På båda korten: välj 30 s i Inställningar, spara
   och prova timeout samt manuell släckning. Väckning och 250 ms-spärr
   provas enligt checklistan ovan; kontrollera sparad tid efter omstart.
2. Låt NTP synka. RTC-diagnostik ska visa `ESP32-P4 RTC`, `OK` och ingen
   temperatur. Starta om via mjukvara/OTA och kontrollera att RTC kan
   återställa tiden. Kallstart utan nät får fortsatt visa osäker tid.
3. Med anslutet batteri: kontrollera ADC-mV, beräknad batterispänning och
   procent. Jämför mot multimeter och finjustera kalibrering vid behov.
   3:1 är schemats nominella värde, inte en garanti om mätprecision.
4. Läs/skriv filer på SD via webben medan Wi-Fi är aktivt, vänta minst
   fem minuter och prova även återmonteringsknappen. Vid fel: exportera
   logg och SD-diagnostik (`error`, `errors`, busbredd/frekvens).
5. Prova **Filer → Intern flash → Reparera intern flash** enligt
   beskrivningen ovan, efter att eventuell befintlig data har
   säkerhetskopierats. Kontrollera monterad FFat direkt och efter omstart.
   Låt Översikt/Diagnostik stå öppna och kontrollera att MAC-felet inte
   längre fyller loggen.

## Status v0.26.69 (2026-12-04)

- **ES3C35P pausad:** ägaren är inte nöjd med touchen; inga CI-byggen eller releaser tills vidare (koden finns kvar).
- [ ] Release + automatisk uppdatering (S3_35B, P4_43): publicera en release med `update.json` och verifiera på enhet att kontrollen hittar, laddar ned och installerar en nyare version (TLS-kedjan är bara byggverifierad).
- [ ] Supernova-tangentbordets höjd och Tillbaka/WiFi-knappar i rubriken: kontrollera på P4.

## Status v0.26.70

- [x] Hitori (Pastimes): generator med unik lösning, spel-UI, sparat spel och värdtest; se docs/HITORI.md. CI-byggd, ej provad på enhet.
- [x] Patiens (Klondike): motor med värdtest, spel-UI (dra/tryck, ångra, tips, auto-fyll, sparat spel, två kortstilar); se docs/SOLITAIRE.md. Byggverifierad, ej provad på enhet. Auto-lösning av resten när alla kort är uppvända (v0.26.87): enhetskontroll återstår.
- [ ] Provkör Patiens på P4 och S3: kortlayout, dra, tryck-välj, dra 1/3, tips, auto-fyll, spara/återuppta.
- [x] Färgsortering: motor med värdtest, spel-UI, sparat spel; se docs/COLORSORT.md. Byggverifierad, ej provad på enhet.
- [x] Färgsortering v0.26.82: spelarval, poäng och gästläge (alla nivåer öppna) bekräftade av ägaren på enhet (vilken/vilka enheter ej angivet).
- [x] Spelarprofil och statistik för Sudoku, Hitori och Patiens (v0.26.84): delad kod, se docs/PLAYER_STATS.md. Byggverifierad och värdtestad, ej provad på enhet.
- [x] Färgsortering: Okabe-Ito-palett och mönster, av/på i Spelinställningar (v0.26.86). Byggverifierad, ej provad på enhet.
- [x] Färgsortering v0.26.88: dimnivåer (9-10), gemensam kassa med köp av extra rör, träningsläge. Byggverifierad, värdtest för motorn, ej provad på enhet.
- [x] Spelinställningar per spel: knapp på startsidan för Sudoku, Patiens och Färgsortering, filtrerad lista och retur till spelet (v0.26.90). Byggverifierad, ej provad på enhet.
- [ ] Provkör v0.26.90: Spelinställningar från varje spel (endast det spelets kort, Spara/Avbryt/Tillbaka återvänder till spelet) och från huvudmenyn (alla spel, retur till inställningsmenyn).
- [x] Spelarinställningar med gäst = standard (per-spelare-värde eller ärv standard, raden "Gäller: ...") för Patiens (sida, stil, antal kort) och Färgsortering (märken), v0.26.91. Byggverifierad, ej provad på enhet. Kvar: knapp "Använd standard" per spelare, och samma modell för Sudoku/Hitori m.fl.
- [ ] Provkör v0.26.91: ändra en inställning som gäst och som spelare; en spelare som inte ändrat ärver gästens, och spelarens val överlever omstart.
- [ ] Provkör Färgsortering v0.26.89 ränder (Spelinställningar > Färgsortering): läsbarhet av 1 px linjer på S3 och P4, diagonal klippning, att färg 6-10 går att skilja.
- [ ] Provkör Färgsortering v0.26.88 på enhet: ?-lager i dimrör (läsbarhet, 14 rör två rader), köp av extra rör (kassa dras, träning/gäst gratis), träningsknapp, att gammal poängfil och sparat spel läses efter uppdatering.
- [ ] Provkör Färgsortering v0.26.86 på enhet: att alla 10 färger går att skilja (särskilt ljusgrå/ljusblå, rosa/lila, grön/brun) med och utan mönster, mönster på lock och låsta rör, och att av/på sparas.
- [x] Patiens: val av färdighögar vänster/höger, flyttade spelinställningar (v0.26.85). Byggverifierad, ej provad på enhet.
- [ ] Provkör Patiens-inställningar v0.26.85: Spelinställningar > Patiens, speglad layout (dra, tryck, ledtråd, vinnaranimation) och att sparade val finns kvar.
- [ ] Provkör statistik v0.26.84 på enhet: spelarval i alla tre spel, statistikvyn, att vinster med ledtråd inte blir rekord, att Gäst inte sparar, att spel återupptaget efter omstart inte krediteras.
- [ ] Provkör Färgsortering v0.26.82+ på enhet: nivåupplåsning vid poängtrösklar, hällning från färdigt rör till mottagare, synliga prickar ovanför rören, låst läge med "Ny bana", palett (v0.26.83).
- [ ] Provkör Färgsortering på P4 och S3 (inkl. nivå 5-6 med lås: hänglås, dolt innehåll, prickar, färdiga rör ej valbara): rörlayout (upp till 14 rör), tryck-häll, ångra, ledtråd, spara/återuppta, tidsfördröjd skärmsläckare.
- [ ] Provkör Hitori på P4 och S3_35B: tryck/cykla rutor, Check, Ångra, Paus, spara/återuppta och nytt pussel.
- [ ] Verifiera uppdateringskontrollen: enhet på v0.26.69 ska erbjuda v0.26.70 när den är publicerad.

- **Kortbyte (v0.26.72):** ägaren hade blandat ihop S3-korten. **S3_35B pausas nu** (inga CI-byggen eller releaser, koden finns kvar) och **ES3C35P byggs och släpps igen**. Tidigare rad om ES3C35P-paus gäller inte längre.
- [ ] Verifiera på enhet att ES3C35P-bygget/releasen startar och att uppdateringskontrollen hittar ES3C35P-bilden.
