# Färgsortering

Tidsfördriv under Tidsfördriv-menyn (v0.26.78). Källor: `main/colorsort_game.*` (motor), `main/ui_colorsort.*` (UI), `tests/test_colorsort.cpp` (värdtest).

## Regler
- Varje rör rymmer 4 lager. Tryck på ett rör och sedan på målet.
- Man får hälla om målet är tomt eller har samma färg överst och det finns plats. Hela den översta färgföljden flyttas så långt det finns plats.
- Vunnet när varje rör är tomt eller helt av en färg.

## Nivåer
Lätt 4 färger + 2 tomma rör, Medel 6+2, Svår 8+2, Expert 10+3 (max 13 rör, två rader över 7).

## Funktioner
- Ångra (upp till 256 drag), ledtråd (`?`; tryck igen inom 5 s för att utföra), "Inga drag"-text, starta om pusslet, nästa pussel.
- Spelet sparas i NVS (namnrymd `colorsort`) var 30:e sekund, vid utgång och vid vinst; ett skadat sparat spel avvisas.
- Skärmsläckaren väntar medan ett pussel pågår.

## Motor
Givar skapas av ett frö och kontrolleras med en iterativ djupet-först-sökning (hashad tillståndstabell, max 160 drag). Ledtråden sparar hela lösningen så upprepade ledtrådar följer en väg.

## Status
Byggverifierad och värdtestad; inte provad på enhet.