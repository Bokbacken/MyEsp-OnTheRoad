# Färgsortering

Tidsfördriv under Tidsfördriv-menyn (v0.26.78, lås från v0.26.80). Källor: `main/colorsort_game.*` (motor), `main/ui_colorsort.*` (UI), `tests/test_colorsort.cpp` (värdtest).

## Regler
- Varje rör rymmer 4 lager. Tryck på ett rör och sedan på målet.
- Man får hälla om målet är tomt eller har samma färg överst och det finns plats. Hela den översta färgföljden flyttas så långt det finns plats.
- Ett färdigt rör (4 av samma färg) är klart och kan inte väljas eller hällas i/från igen. Undantag: dess färg får hällas i en mottagare med samma färg (så ett misstag inte låser mottagaren).
- Låsta rör (hänglås, dolt innehåll) kan varken hällas från eller i. Färglås (ramfärg): öppnas när något rör i den färgen är färdigt. Rörlås (vita prickar): öppnas när röret med lika många prickar är färdigt. Ett lås kan alltså hålla en färg som behövs för att öppna ett annat.
- Mottagarrör (färgad topp): kan bara hällas ur; tar bara emot toppens färg och bara medan det inte innehåller något annat. Startinnehållet är slumpat.
- Vunnet när varje rör är tomt eller helt av en färg.

## Nivåer
Lätt 4 färger + 2 tomma rör, Medel 6+2, Svår 8+2, Expert 10+3 (max 13 rör, två rader över 7), Låsta 8+2 med 2 färglås, Låst expert 10+3 med 2 färglås + 2 rörlås. Mottagare 8+2 med 3 mottagare, Mästare 10+3 med 1 färglås, 1 rörlås och 2 mottagare. Lås och mottagare läggs på fyllda rör; en färglåsfärg ligger aldrig i det låsta röret självt. Låsta rör behandlas som fasta positioner i tillståndshashen (inga rörbyten).

## Poäng, nivåer och spelare
- Spelaren väljs när man går in: gäst, ny spelare (sparas i det gemensamma spelarregistret, samma som Yatzy/Äventyr) eller en registrerad spelare. "Spelare"-knappen i nivåmenyn byter.
- Poäng per vunnen bana: `100 x (nivå+1) - 15 per ledtråd - 3 per ångra`, aldrig under en femtedel. Ledtråd räknas när den visas. Poäng ges en gång per bana; "Ny bana" efter låst läge och omstart ger inga extra poäng.
- Nivå n öppnas vid 0 / 300 / 800 / 1500 / 2500 / 4000 / 6000 / 8500 / 11500 / 15000 poäng (`ColorSort::unlockPoints`). Gäst har alla nivåer öppna och sparar inga poäng.
- Poäng och antal vinster per nivå sparas per spelar-id i `/ffat/colorsort_scores.bin` (atomisk skrivning, max 200 spelare). Det pågående spelet sparas fortfarande i en enda NVS-blob (version 3, med spelar-id, ledtrådar och ångra) och kan återupptas bara av samma spelare.
- Låst läge: efter varje drag söker `Game::dead()` uttömmande (max 3000 noder). Bevisat ouppnåeligt läge visar "Ny bana" eller "Ångra". Nådd sökgräns räknas som inte låst.
- Prickarna för rörlås ritas ovanför både det låsta röret och nyckelröret, så de syns från start.

## Dimma, kassa och träning
- Nivå 9 (Dimma: 8+2, 5 dimrör) och 10 (Dimmig mästare: 10+3, 1 färglås, 1 rörlås, 2 mottagare, 5 dimrör). I ett dimrör (vanligt rör utan lås, bland de första) syns bara översta färgföljden; lager under visas som `?` (`Game::hiddenLayers`, härleds ur läget, inget extra sparas). Lösaren påverkas inte.
- Kassa = intjänade poäng minus köp (`Progress::points`/`spent`). Nivåer öppnas på intjänat, så köp låser inte nivåer. Man kan samla kassa genom att spela enkla banor.
- Knappen `+` köper ett extra tomt rör (`Game::addTube`, max 2, aldrig över 14 rör). Pris `extraTubeCost` = 50 x (nivå+1), dubbelt för varje tidigare. Ångra och ledtråd kostar som förut (poängavdrag).
- Träning (knapp i nivåmenyn för registrerade spelare): nya pussel ger ingen poäng och extra rör är gratis. Gäst har alltid gratis hjälp. Träningsflaggan sparas med spelet.
- `colorsort_scores.bin` har nytt format (magic CSB2); gamla filer (CSB1) konverteras vid inläsning. Sparat spel version 4 (version 3 läses fortfarande).
- Planerat härnäst: blockerade flaskor (öppnas av färdig färg eller antal drag) och stjärnor för få drag.

## Funktioner
- Ångra (upp till 256 drag), ledtråd (`?`; tryck igen inom 5 s för att utföra), "Inga drag"-text, starta om pusslet, nästa pussel.
- Spelet sparas i NVS (namnrymd `colorsort`) var 30:e sekund, vid utgång och vid vinst; ett skadat sparat spel avvisas.
- Skärmsläckaren väntar medan ett pussel pågår.

## Färgpalett och mönster

- Paletten bygger på Okabe-Ito (färgblindsäker, 8 färger) med ljusare blå för mörk bakgrund, plus lila, brun och ljusgrå: vermillion, orange, gul, ljusgrå, grön, himmelsblå, blå, lila, rosa, brun (`COLORS[]` i `ui_colorsort.cpp`).
- Forskning och färdiga set (Okabe-Ito 8, Kelly 22, Brewer/Tableau ca 10) ger att ca 6-8 färger är säkra enbart på färg; därför har varje färg utom den första ett eget mönster (punkt, ring, streck, två punkter, plus, ränder, ruta, tre punkter, två rutor) som ritas i varje lager, på mottagarens lock och på färglåset. Mönstren byter mellan mörkt och vitt efter färgens ljushet.
- Under Spelinställningar > Färgsortering växlar färgmärken mellan av, symboler (standard) och ränder (NVS `colorsort`/`prefs`, 0/1/2). Ränder: färg 1-5 är släta, 6-10 har 1 px svarta linjer var 4:e pixel (liggande, stående eller diagonalt så att närliggande nyanser skiljer sig). Spelmotorn och sparade spel påverkas inte.

## Motor
Givar skapas av ett frö och kontrolleras med en iterativ djupet-först-sökning (hashad tillståndstabell, max 160 drag). Ledtråden sparar hela lösningen så upprepade ledtrådar följer en väg.

## Status
Motor, poäng och värdtester är byggverifierade; poäng, spelarval, mottagarregeln, låst läge och synliga prickar är inte provade på enhet (v0.26.82).