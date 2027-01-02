# Spelbibliotek: kategorier, `game.ini` och `.opt`

Status: **design, ännu inte implementerad.** Dokumentet beskriver målbilden och leveransordningen.
Uppdatera det när något byggs; genomförda delar markeras i `docs/ADVENTURE_TODO.md`.

## Mål

- Ett spel är en mapp på SD-kortet. Mappen beskriver själv hur den visas och körs.
- Ett nytt spel (eller en ny samling) på en motor som redan finns i firmware ska gå att lägga på kortet och
  starta **utan ny firmware**.
- DOS-optimeringar ligger som data bredvid spelet, inte i firmware, så att en fristående PC-optimerare senare
  kan skapa dem.
- Ingen bakåtkompatibilitet med dagens `/sdcard/otr/<spel>`-mappar krävs.

## Mappstruktur

Roten ligger parallellt med `otr` (som fortsätter att innehålla systemdata, loggar och konfiguration):

```
/sdcard/games/
  <kategori>/
    category.ini        # posten i huvudmenyn
    cover.png           # valfri bild till kategorin
    <spel>/
      game.ini          # hur spelet visas och körs
      cover.png         # valfri bild till spelet
      ...               # spelets egna filer
      saves/            # sparfiler och spelets egna inställningar
```

Exakt två nivåer: `games/<kategori>/<spel>/`. Ett exempel:

```
/sdcard/games/dos/category.ini
/sdcard/games/dos/tim/game.ini
/sdcard/games/dos/tim/TIM.EXE
/sdcard/games/dos/tim/tim.opt
/sdcard/games/dos/cosmo1/game.ini
```

Allt som saknas får ett standardvärde: titel = mappnamn, sortering = 1000, ingen bild = generisk ikon.
En mapp utan `game.ini` visas inte (utom när `type` går att gissa, se nedan).
Sparfiler och spelets egna inställningar ligger alltid i spelets mapp, så att ett spel kan flyttas eller raderas
som en enhet.

## `category.ini`

Textfil med `nyckel=värde`, en per rad. `#` och `;` inleder kommentarer. Nycklar är skiftlägesokänsliga.

| Nyckel | Betydelse | Standard |
|---|---|---|
| `title` | Texten i menyn | mappnamnet |
| `description` | Undertext i menyn | tom |
| `sortorder` | Heltal, lägre först; lika värden sorteras på titel | 1000 |
| `hidden` | `1` döljer kategorin | 0 |

Exempel:

```ini
Title=Äventyr
Description=Samling av klassiska äventyr
Sortorder=10
```

## `game.ini`

Samma syntax som `category.ini`.

| Nyckel | Betydelse | Standard |
|---|---|---|
| `title` | Namn i spellistan | mappnamnet |
| `description` | Undertext | tom |
| `sortorder` | Som ovan | 1000 |
| `hidden` | `1` döljer spelet | 0 |
| `group` | Gruppnamn. Spel i samma kategori med samma `group` visas som en enda rad som fälls ut/in vid tryck (ett i taget); gruppnamnet är radens titel. En grupp med bara ett spel visas som ett vanligt spel | inget |
| `gameid` | SCUMM utan kompilerad post: ScummVM-id (`loom zak indy3 indy4 maniac monkey monkey2 monkey_ega monkey_vga tentacle`). Kräver `type=scumm`, `version` (3-6), `pattern`, `index` | tom |
| `pattern` | SCUMM-datafilernas namnmönster, t.ex. `%02d.LFL` eller `monkey2.%03d` | tom |
| `index` | `disknum`, `disknumsteam`, `roomnum` eller `roomnumsteam` | tom |
| `features` | Kommalista: `old256 few_locals use_key audiotracks small_header old_bundle 16color new_costumes` | tom |
| `platform` / `music` / `variant` | `dos`/`windows`; `none`/`soundfont`; ScummVM-variant (t.ex. `Steam`) | dos / none / tom |
| `files` | Kommalista med filer som måste finnas innan motorn startar | tom |
| `groupdescription` | Undertext för gruppraden; räcker i ett av gruppens spel (första som har den används) | tom |
| `type` | `dos`, `keen` (`version`=avsnitt 1–3, se [KEEN.md](KEEN.md)), `scumm` eller `esp` (se nedan) | gissas, se nedan |
| `execute` | Startfil (`dos`) eller spelets huvudfil | enda `.exe`/`.com` i mappen |
| `args` | Parametrar efter startfilen (`dos`), t.ex. `args=/e` | inga |
| `optimize` | Filnamn på en `.opt`-fil i spelmappen (`dos`) | ingen |
| `clock` | Emulerad klocka i MIPS, t.ex. `2.7` eller `2,7` (`dos`) | 4.0 |
| `engine` | Undermotor för `scumm`, t.ex. `agi`, `sci`, `scumm5`, `monkey`, `zak` | krävs för `scumm` |
| `version` | Spelversion för motorn (t.ex. 1..4 för AGI) | motorns standard |

| `pointer` | `off` döljer vår egen pekare (`dos`); för spel som ritar egen muspekare, t.ex. Lemmings | `on` |
| `log` | `off` (standard), `basic` eller `debug` (`dos`). `off` skriver ingenting till SD-kortet och är snabbast. `basic` loggar fel och en sammanfattning var 10:e sekund, `debug` loggar allt (långsammare, fyller kortet). Loggen ligger i `/otr/perf/`; vid påslagen logg visar statusraden en påminnelse | `off` |
| `sensitivity` | Pekskärmens musrörelse i spelläget (`dos`), procent av standardhastigheten, 25–400 | `100` |
| `extmouse` | Extern (Bluetooth) mus i spelläget (`dos`), procent av standardhastigheten, 25–400 | `100` |
| `mips` | `off` döljer MIPS-räknaren i spelläget (`dos`). Räknaren visas bara om det finns marginal under spelbilden, så den hamnar aldrig över spelet | `on` |
| `controls` | `mouse` (pekplatta som musen) eller `buttons` (touchknappar, flera fingrar) (`dos`) | `mouse` |
| `layout` | Förinställning för bild och knappar: `mouse`, `platformer` eller `none` (`dos`) | efter `controls` |
| `aspect` | Bildens form `B:H`, t.ex. `4:3` (`dos`) | efter förinställningen |
| `fix` | Kompatibilitetsfixar (`dos`), kommaseparerade: `ega64` = hela EGA-paletten (64 färger) i DAC, för spel med saknade/svarta färger (t.ex. Keen 4; ej enhetsprovat); `nopageselect` = ignorera sidväxling (INT 10h AH=05); `cgaports` = följ CGA-portarna 3D8/3D9 för palett/bakgrund (CGA-spel som Defender/Pac-Man med fel färger; ej enhetsprovat); `noblaster` = ingen `BLASTER=` i miljön, så spelet väljer AdLib i stället för Sound Blaster (Lemmings/Oh No: annars svart skärm efter start; ej provat på hårdvara); `idle` = hoppa över Lemmings väntloop (timer-väntan) i emulerad tid så CPU-tiden går till spelet (Lemmings/Oh No; på PC-värden ca 60 % färre instruktioner; ej provat på hårdvara) | inga |
| `margin` | Skärmyta som lämnas fri: `vänster\|topp\|höger\|botten` i procent (`dos`) | efter förinställningen |
| `button` | En touchknapp, kan upprepas, se nedan (`dos`) | efter förinställningen |

### Skärmyta och touchknappar (`dos`)

Bilden blir den största rektangeln med formen `aspect` som ryms inuti skärmen minus `margin`, centrerad där.
Spelet använder alltså full höjd eller full bredd beroende på formen. Allt anges i procent av skärmen
(0-100, decimaler med `.` eller `,`), så samma fil fungerar på alla paneler.

```ini
controls=buttons
aspect=4:3
margin=18,4|0|18,4|20,8
; label | tangent(er) | x | y | bredd | höjd | färg
button=Hopp|ctrl|0,5|67,5|17,4|14,1|green
button=Liv|c+0+f10|18,4|88,3|15,6|15|muted
button=<|@back|0,5|1,7|17,4|10
```

- Tangent: ett namn (`ctrl`, `alt`, `shift`, `enter`, `esc`, `tab`, `space`, `up`, `down`, `left`, `right`,
  `a`-`z`, `0`-`9`, `f1`-`f12`, `del`, `ins`, `home`, `end`, `pgup`, `pgdn`, `bksp`) eller ett enda tecken (`<`, `>`, `!`, `,`, `.`, `+` osv.; skiftade tecken som `<` och `!` håller skift + tangenten). Med `controls=buttons`
  hålls tangenten så länge knappen berörs (flera knappar samtidigt). Med `controls=mouse` trycks den en gång.
- `>`-makro: fältet börjar med `>` och är en sekvens som körs när knappen trycks. Varje tangent får eget tryck och
  eget släpp, så spel som kräver separata tryck fungerar (Jills fusk: `>x{*3}`):

  | Skrivsätt | Betydelse |
  |---|---|
  | `a` `Y` `!` | tecken, ett tryck var; versaler och symboler får skift automatiskt (US-layout) |
  | `[enter]` `[f10]` `[shift]` | namngiven tangent (samma namn som ovan) |
  | `{d100}` | väntar 100 ms extra efter föregående tryck/släpp |
  | `{&}` | tangenten före och efter trycks samtidigt: `[tab]{&}[f12]{&}[del]` |
  | `{+}` | håller föregående tangent tills makrot är slut: `[shift]{+}1` (skift ned, 1 trycks, skift upp); `[shift]1` släpper skift före 1 |
  | `{*3}` | upprepar föregående tryck 3 gånger |
  | `{g50}` `{h50}` | paus efter släpp / efter tryck (standard 60 ms), gäller resten av makrot |
  | `\[` `\{` `\]` `\}` `\\` | bokstavligt tecken |

  Blanksteg ignoreras (skriv `[space]` för mellanslag). Högst 64 tangenthändelser (ned och upp räknas var för sig),
  högst 4 hållna tangenter. Fältet får inte innehålla `|`. Tolkas av `GameIni::compileMacro` och körs av en timer
  i `ui_tim.cpp`; webbeditorn speglar reglerna i `validMacro`.
- `a+b+c` (högst tre) är det äldre makrot som trycks i tur och ordning (Cosmo-fusk, tangenterna hålls), `@back` lämnar spelet och
  `@rightclick` växlar högerklick (`mouse`).
- Färg: `blue`, `red`, `green`, `gold`, `teal`, `accent`, `muted` (standard).
- **Joystick** (`dos`): en rund touchstyrspak, placerad som en knapp (`x|y|b|h` i procent, den kvadrat som ryms
  i rektangeln används). Flera fingrar samtidigt fungerar, så joysticken kan kombineras med knappar. Riktningen väljs
  som i Chips (dominant axel, diagonal när fingret ligger minst 30° från axeln) och håller sina tangenter medan
  fingret ligger utanför dödzonen:

  ```
  joystick=3|45|22|40
  joy.up=w                    ; standard: up, down, left, right (piltangenter)
  joy.right=d+shift           ; högst två tangenter hålls samtidigt
  joy.upright=>[up]{&}[right] ; ett >-makro körs en gång när riktningen intas
  joy.deadzone=25             ; procent av radien, 0-80 (standard 25)
  joy.diag=off                ; bara fyra riktningar (standard on)
  joy.center=|                ; gäller när fingret ligger kvar i dödzonen (ingen standard)
  ```

  Nycklarna är `joy.up`, `joy.down`, `joy.left`, `joy.right`, `joy.upleft`, `joy.upright`, `joy.downleft`,
  `joy.downright`, `joy.center`. En diagonal utan egen rad håller sina två raka riktningars tangenter. Webbeditorn ritar joysticken i knappfliken ("Joystick på/av", dra/ändra storlek) och visar ett 3×3-rutnät där du anger tangent per riktning, mitten, dödzon och diagonaler. Tolkas av `GameIni::joyBinding`.
  Den analoga spelporten (201h) emuleras inte.
- Ogiltiga `aspect`/`margin`/`button`/`joystick`-rader (okänd tangent, utanför skärmen, fler än 24 knappar) hoppas över.
- `layout=platformer` (Cosmo-liknande: 4:3-bild mellan två knappkolumner och en fuskrad) och `layout=mouse`
  (640x448-bild med knappkolumn till vänster) fyller i det du inte själv anger. Anger du några `button`-rader
  ersätter de förinställningens knappar. `layout=none` ger bara det som står i filen.

Regler:

- **Decimaltecken:** `.` och `,` accepteras båda i alla numeriska nycklar. Internt sparas klockan som heltal
  (instruktioner per sekund). Värden utanför 0,1-8,0 MIPS (CGA-arkadspel som Defender kräver ca 0,2-0,4, ungefär en 4,77 MHz 8086) avvisas med en loggrad och standardvärdet används.
- **Okända nycklar** ignoreras med en varning i loggen, så att nya nycklar kan införas utan att gamla filer
  slutar fungera.
- **Parametrar:** `args=` skickas som kommandorad till startfilen. Ex. Lemmings EGA: `execute=VGALEMMI.EXE` och `args=/e` (`/v` = VGA). `.bat`-filer körs inte: emulatorn har ingen kommandotolk och `.bat` stöds inte, så `LEMMINGS.BAT` (som kör `autodet`) går inte. Välj version själv med `execute` + `args`.
- **Sökvägar** (`execute`, `optimize`) är relativa till spelmappen. `..` och absoluta sökvägar avvisas.
- **Gissning av `type`:** en mapp med en enda `.exe`/`.com` utan `type` behandlas som `dos`. Allt annat kräver
  `game.ini`.

### Skärmyta och knappar för SCUMM/AGI/SCI (`type=scumm`)

Spel med `type=scumm` använder `aspect`, `margin`, `pad=` och `button=` som DOS-spelen (positioner i procent av skärmen), men utan
förinställning: saknas alla fyra används den inbyggda layouten (bild 640x400 uppe till vänster, sidokolumn till höger och
tangentrad under bilden).

- `aspect`/`margin` ger bilden: största rektangeln med formen `aspect` (standard 8:5) inom skärmen minus marginalerna, centrerad där.
  Peksignalen följer bilden. Ändrar du bara bilden men inte knapparna ligger de inbyggda knapparna kvar där de var, så ange knappar också.
- Så snart `button=` eller `pad=` finns ersätter de hela den inbyggda knappsatsen. Knappar läggs ovanpå bilden och kan överlappa den.
- `pad=x|y|w|h`: pekplattan som flyttar pekaren (L/R-klick görs med `@lclick`/`@rclick`).
- `button=etikett|åtgärd|x|y|b|h[|färg]` där åtgärd är `@back`, `@skip` (hoppa replik), `@pause`, `@menu`, `@lclick`, `@rclick`,
  `@type` (skrivfönster, AGI/SCI), `@draft+`/`@draft-` och `note:c` (Loom), en tangent (`up down left right stop bksp enter esc tab space`)
  eller ett enskilt tecken (t.ex. `5`).
- Färdiga mallar med dagens layout: `docs/scumm-ini/<spel>/game.ini`. Webbeditorn (fliken Knappar) ritar och flyttar SCUMM-knapparna och padden ("Pad på/av") och har knappen "Importera standardlayout", som fyller i bild, knappar och pad med spelets ursprungliga layout efter engine=.

### Chip's Challenge i biblioteket

Lägg spelet i t.ex. `/games/arkad/chips/` med `game.ini` (`type=chips`, `name=Chip's Challenge`). Nivåseten ligger
direkt i den mappen (en undermapp per set med valfri `pack.txt` och `level.dat`, eller lösa `.dat`-filer), och
`tiles/XX.png` i samma mapp är det valfria tilesetet. Den gamla platsen `/otr/games/chips/` används inte längre.

### Spelmotorer (`type`)

| `type` | Motor | Anmärkning |
|---|---|---|
| `dos` | `otr_dos` (real-mode x86, EGA/VGA, AdLib/SB) | Tim, Cosmo och nya DOS-spel |
| `scumm` | `otr_scumm`: AGI, SCI, SCUMM, Sky m.fl. | Välj motor med `engine`/`version`; endast motorer som finns i firmware |
| `keen` | CloneKeen (Commander Keen 1-3), `version`=avsnitt | se [KEEN.md](KEEN.md) |
| `chips` | Chip's Challenge (inbyggd) | Spelmappen innehåller nivåseten (en undermapp per set eller lösa `.dat`); se nedan |
| `esp` | Övriga inbyggda spel | `game.ini` ger bara namn och bild; startfunktionen ligger i firmware |
| `pc386` | x86-PC-spåret (`otr_pc386`, ESPC386/tiny386) | Startar gästen direkt i spelläge; se nedan |

### `type=pc386`

Nycklar: `img-a`, `img-b`, `img-c` (filnamn utan sökväg, `.img` valfritt) och `args` (kommando som skrivs efter start,
högst 31 tecken, bokstäver/siffror/punkt/mellanslag). Avbilden söks först i spelmappen, sedan i `/sdcard/img`. Avbilder upp till 2,88 MB
blir disketter (A:, sedan B:; en tredje ignoreras med varning), större blir hårddisk (C:). BIOS-filerna ligger som
tidigare i `/sdcard/bios`. Exempel för `/games/utility/freedos/game.ini`:

```
type=pc386
name=FreeDOS
img-a=freedos
img-b=b
img-c=platform
```

Hårddiskavbild av en mapp: `python tools/make_hdd_img.py <mapp> platform.img --size-mb 80` (FAT16, bara 8.3-namn).
Styrning: BLE-tangentbord och BLE-mus. Tillbaka avslutar gästen och startar om till normalt läge.
Status och mätningar: [PC386.md](PC386.md).

Ett spel på en motor som saknas i firmware kräver ny firmware.

## `.opt`: optimeringsfil (JSON)

`.opt` ligger i spelmappen och pekas ut med `optimize=`. Formatet är JSON med versionsfält. Firmware ignorerar
okända fält men **avvisar** en fil vars `format` är nyare än firmware förstår; spelet kör då utan optimering.

```json
{
  "format": 1,
  "game": "The Incredible Machine",
  "clock": 2.7,
  "patterns": [
    {
      "type": "wait-counter",
      "match": "833E4EA40D72F9",
      "counter": "ds:A44E",
      "limit": 13
    },
    {
      "type": "nibble-unpack",
      "match": "C45EFA268A078846E8FF46FA..."
    }
  ]
}
```

Principer:

- **Nivå 1 (först):** deklarativa mönster av kända typer. Firmware har ett litet bibliotek av mönstertyper;
  `.opt` talar om var de gäller. De dagens hårdkodade optimeringarna flyttas hit:
  - `wait-counter`: väntloopar på ett räkneord som timern räknar upp (Cosmo form A och B).
  - `nibble-unpack`: Tims 4-bitars till 8-bitars uppackare.
### Implementerat i firmware (0.32.46)

Firmware läser `.opt` (max 8 KB) från spelmappen för DOS-spel. Hittills finns en mönstertyp, `wait-flag-loop`:
en väntloop som räknar ner `cx:dx` tills en timer-avbruten flaggbyte i `ds` får ett värde. Emulatorn hoppar då
fram till nästa timertick i stället för att köra varje varv.

```json
{ "format": 1, "patterns": [ {
  "type": "wait-flag-loop",
  "match": "49 75 05 23 D2 74 0A 4A 80 3E ???? FF 75 F1",
  "flagAt": 10, "value": 255, "perRound": 4, "ipAt": [0, 1, 8, 13] } ] }
```

`match` är hex med `??` som jokertecken, `flagAt` är byteoffset till flaggadressen (16 bit) i mönstret,
`ipAt` är offseter där loopen kan avbrytas. Okända eller ogiltiga mönster räknas som ignorerade. Första filen
är `docs/opt/lemmings.opt` (Lemmings och Oh No! More Lemmings): kopiera den till spelmappen och sätt
`optimize=lemmings.opt`. `fix=idle` är samma mönster inbyggt. Värdena ovan följer testet av `tests/test_otr_opt.cpp`.

Mönstertypen `tick-wait-loop` (0.32.52) hoppar över BIOS-tickväntan (`mov ax,es:[6Ch]` … `sub ax,[last]`, `cmp al,[limit]`, `jb`) till nästa tick: `lastAt` och `limitAt` är byteoffseter till de två 16-bitarsadresserna, `ipAt` som ovan. Exempel: `docs/dos-ini/arkanoid/arkanoid.opt` (Arkanoid 1). INT 21h/4Bh (starta program) stöds: föräldern ligger kvar och återupptas när barnet avslutar; exempelmappar för Arkanoid och Arkanoid II finns i `docs/dos-ini/`. Ej verifierat på hårdvara.

Mönstertypen `counter-wait-loop` (0.32.69) hoppar över id Softwares `WaitTicks` (Keen 4, 5, 6 m.fl.): loopen väntar så länge `(ord [counterAt] - ord [lastAt]) < limit` (`limitAt` är en 8-bitars konstant i koden) och timeravbrottet räknar upp `[counter]`. Emulatorn hoppar då till nästa timertick. Exempel: `docs/opt/keen-id.opt` (kopiera till spelmappen och sätt `optimize=keen-id.opt`). Mätt på värden: Keen 4 hoppar över 44 % och Keen 5 35 % av instruktionerna under titelfasen; Keen 6 och Keen Dreams har ännu inget mönster. Ej verifierat på hårdvara.

- **Matchning på bytes** (`match`): emulatorn använder ett mönster endast om bytesen på aktuell plats stämmer.
  Ett fel mönster kan då bara bli overksamt, inte felaktigt.
- **Verifieringsläge:** för utveckling kan emulatorn köra både interpretatorn och ett mönster och jämföra
  resultaten (samma princip som host-differentialtesten i `tests/test_x86_fast.cpp`).
- **Nivå 2 (senare, bara om mätning motiverar):** ett litet VM-format för ersättningsrutiner som en PC-optimerare
  kan generera. Ingen kompilerad maskinkod från SD-kortet.
- **PC-optimerare (senare):** läser perf-loggar (`prof pc`) och föreslår `.opt`.
- `clock` i `.opt` är bara ett förslag från optimeraren; `game.ini` har företräde.

## Ändringar i firmware

- `GameLibrary`: skannar `/sdcard/games/*/category.ini` och `*/*/game.ini`, tolkar nycklar, applicerar
  standardvärden och cachar listan (en skanning vid menystart räcker).
- Huvudmenyn visar kategorierna (plus dagens fasta poster, tills de flyttats). En kategori öppnar sin spellista.
- Start: bootflaggan (`GameMode`) bär i dag ett `gameId` på max 16 tecken. Den ska i stället bära spelmappens
  sökväg, och ett krascharbete ska fortfarande återgå till normalläge.
- `type=dos`: generisk start med `UiTim::showGame(id, mapp, exe)` som grund, `clock`/`optimize` från `game.ini`.
  Dagens `.ips`-fil ersätts av `clock=`.
- `type=scumm`: en enda dispatch `start(engine, version, dir)` ersätter dagens `showXxx`/`dataDir()`/`saveRoot()`
  per spel i `ui_loom.cpp`. Statistikfiler (`/<spel>_stats.bin`) flyttas in i spelmappen.

## Webbeditor (Spelhanterare, /games)

Implementerad i 0.31.10, utökad i 0.31.11 (main/web/games.html, logiktest tests/test_games_web.js; ej provad på
enheten). Använder /api/fs/* med Admin-PIN och sparar atomiskt (tempfil, namnbyte).

- **Spellista:** kategorier och spel under /games; skapa kategori eller spel (mapp + game.ini, valfri mall). Mappar som
  börjar med punkt (t.ex. `.template`) visas inte.
- **Inställningar:** formulär med hjälptext per nyckel (schemat finns i sidans JS och måste hållas lika med game_ini.cpp).
  **Startfil** är en lista över `.exe`/`.com`/`.bat` i spelmappen (och en nivå ned), med "(automatiskt)" och "Annan…".
- **Knappar:** 800x480-yta med spelbilden; dra och ändra storlek på knappar, tangentväljare, färg, rutnät.
  Varnar för okänd tangent eller knapp utanför skärmen.
  - **Bilddefinition** direkt under ytan: *Bildförhållande*, *x*, *y*, *b*, *h* (procent av skärmen, samma enhet som
    knapparna). Bildförhållandet kan skrivas `4:3`, `16:9` eller som upplösning (`640x480`, `800x600`, `320x200`) och
    sparas normaliserat som `B:H` (320x200 blir 8:5). Ytan x, y, b, h sparas som `margin=l|t|r|b`
    (l=x, t=y, r=100-x-b, b=100-y-h). Tomma fält = firmwarens förinställning (visas som platshållare).
  - **Mallar:** inbyggda `platformer` och `mouse` samt alla `*.ini` i `/games/.template/`. "Använd mall" kopierar
    `controls`, `layout`, `aspect`, `margin` och knappar (inte titel eller startfil). "Spara som mall" skriver
    nuvarande layout till `/games/.template/<namn>.ini`; en rad `description=` används som text i listan. "Nytt spel"
    kan skapas direkt från en mall.
- **Optimering:** redigerar .opt (wait-counter, nibble-unpack) med hexkontroll; okända typer och fält behålls.
- **Omslag:** laddar upp cover.png (skalas ned till högst 64x64 i webbläsaren). Menyn visar `cover.png` på spel- och kategorikorten (högst 128×128 och 64 KB; webbeditorn skalar till 64×64; skalas till ikonrutan). Lägg extra bildrutor som `cover2.png`…`cover6.png` i samma mapp för en animation (500 ms per bild); ett gruppkort (`group=`) växlar mellan medlemmarnas `cover.png`; webbeditorn (fliken Omslag) hanterar alla sex platser: miniatyrer, animeringsförhandsvisning, import/inklistring/släpp av bild med beskärning (Beskär/Placera/Anpassa/Sträck; Placera flyttar bilden fritt i rutan eller till vänster/mitten/höger), zoom och storlek 32/48/64 samt borttagning av vald plats.
- **Text:** rå ini. Kommentarer och okända rader behålls vid sparning från formuläret.
- Start av spelet från editorn finns inte (beslut: inte i första versionen).
## Leveransordning

1. **Dokumentet** (detta) och tolkare för `category.ini`/`game.ini` med värdtester (decimalkomma, gränser,
   okända nycklar, avvisade sökvägar).
2. **Meny och start:** `GameLibrary`, kategorimeny, spellista med omslag, ny startväg med sökväg i bootflaggan.
3. **Tim och Cosmo** flyttas till `/sdcard/games/dos/<spel>/` med `game.ini` och `.opt` (hårdkodade optimeringar
   flyttas till mönster). Resultatet måste motsvara dagens perf-loggar.
4. **Nya DOS-spel** i samma kategori (först små real-mode-spel, t.ex. Crystal Caves och Captain Comic), för att
   visa att ett nytt spel fungerar utan ny firmware.
5. **Webbeditor** med hjälpschema.
6. **SCUMM-spelen** flyttas över ett i taget (Indy 3/4 klara i 0.32.3, övriga väntar; `engine=indy3|indy4` osv. i `game.ini`, spardata i `<mapp>/saves`); tills dess ligger de kvar i den fasta Äventyr-menyn.
7. **Chip's Challenge** och övriga inbyggda spel som `type=esp`.

## Öppna frågor och risker

- SCUMM/AGI/SCI-motorerna kan inte köras på värden; varje flyttat spel måste provas på enheten.
- `game.ini` får inte kunna peka utanför spelmappen (sökvägsregler ovan).
- Skanningstid vid många spel: cacha om listan blir lång.
- Fel i en `.opt` ska aldrig kunna orsaka felaktig körning: mönster matchas på bytes och faller tillbaka på
  interpretatorn.
- Kategorin `Äventyr` i dagens meny är fast; hur den slås ihop med en `games/adventure/`-kategori avgörs i steg 6.

## Skärmdump

Dubbelklicka på BOOT-knappen (GPIO35, inom 0,7 s) för att spara skärmen som /sdcard/screenshots/shot_NNNN.bmp. Skärmen blinkar till när filen är sparad. Bilden hämtas ur panelens framebuffer och har panelens egen storlek (480×800), så en liggande vy visas roterad i filen. Filen hämtas via webbens filhanterare. Fungerar i menyer och i spelläge; kräver SD-kort. Ej verifierat på hårdvara.
