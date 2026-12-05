# Färgsortering

Tidsfördriv under Tidsfördriv-menyn (v0.26.78, lås från v0.26.80). Källor: `main/colorsort_game.*` (motor), `main/ui_colorsort.*` (UI), `tests/test_colorsort.cpp` (värdtest).

## Regler
- Varje rör rymmer 4 lager. Tryck på ett rör och sedan på målet.
- Man får hälla om målet är tomt eller har samma färg överst och det finns plats. Hela den översta färgföljden flyttas så långt det finns plats.
- Ett färdigt rör (4 av samma färg) är klart och kan inte väljas eller hällas i/från igen.
- Låsta rör (hänglås, dolt innehåll) kan varken hällas från eller i. Färglås (ramfärg): öppnas när något rör i den färgen är färdigt. Rörlås (vita prickar): öppnas när röret med lika många prickar är färdigt. Ett lås kan alltså hålla en färg som behövs för att öppna ett annat.
- Mottagarrör (färgad topp): kan bara hällas ur; tar bara emot toppens färg och bara medan det inte innehåller något annat. Startinnehållet är slumpat.
- Vunnet när varje rör är tomt eller helt av en färg.

## Nivåer
Lätt 4 färger + 2 tomma rör, Medel 6+2, Svår 8+2, Expert 10+3 (max 13 rör, två rader över 7), Låsta 8+2 med 2 färglås, Låst expert 10+3 med 2 färglås + 2 rörlås. Mottagare 8+2 med 3 mottagare, Mästare 10+3 med 1 färglås, 1 rörlås och 2 mottagare. Lås och mottagare läggs på fyllda rör; en färglåsfärg ligger aldrig i det låsta röret självt. Låsta rör behandlas som fasta positioner i tillståndshashen (inga rörbyten).

## Funktioner
- Ångra (upp till 256 drag), ledtråd (`?`; tryck igen inom 5 s för att utföra), "Inga drag"-text, starta om pusslet, nästa pussel.
- Spelet sparas i NVS (namnrymd `colorsort`) var 30:e sekund, vid utgång och vid vinst; ett skadat sparat spel avvisas.
- Skärmsläckaren väntar medan ett pussel pågår.

## Motor
Givar skapas av ett frö och kontrolleras med en iterativ djupet-först-sökning (hashad tillståndstabell, max 160 drag). Ledtråden sparar hela lösningen så upprepade ledtrådar följer en väg.

## Status
Byggverifierad och värdtestad; inte provad på enhet.