# Patiens (Klondike)

Pastime under Fritid. Engine: `main/solitaire_game.*` (host test `tests/test_solitaire.cpp`), UI: `main/ui_solitaire.cpp`.

## Play

- Tap the stock to draw (1 or 3 cards, chosen under Settings > Game settings for the next deal).
- Tap a face-up card to select it, then tap a column or foundation to move. Tapping the selected card again sends it to the foundation.
- Drag a card or a run of cards with a finger; drop on a column or in the top row for a foundation (fixed order: hearts, spades, diamonds, clubs).
- Buttons: undo, hint (press again within 5 s to execute), auto-fill to the foundations.
- The game is saved in NVS (`solitaire`/`game`) every 30 s, on leaving and on a win; settings in `solitaire`/`prefs`.
- The screen stays awake while a game is in progress.

## Auto-finish

När ingen kolumn har nedvända kort frågar spelet en gång per giv om resten ska
lösas automatiskt (`Game::canAutoFinish`). Upload-knappen startar samma sak.
Ett steg var 120 ms: kort till färdighögen, annars dra/återvinn ur högen
(`Game::autoFinishStep`). Stannar om en hel runda i högen inte ger något
(då visas ett meddelande). Räknas inte som hjälp; vinsten registreras som vanligt.

## Game settings

Settings > Game settings > Solitaire holds foundation side, card style and draw count; they are saved at once in `solitaire`/`prefs` (4 bytes; the older 3-byte form still loads).
Foundations right (default): stock and waste on the left. Foundations left: the top row is mirrored (stock and waste on the right, waste fans leftwards), so a right-handed player's hand does not cover the waste.

## Card styles

- Classic (default): corner index with suit, real pip layouts, J/Q/K figures drawn from primitives. Colours are standard red/black.
- Simple: large rank and one large suit symbol for small screens.

Only the top card of each pile shows its full face; overlapped cards show rank and suit in the corner.

## Status

Engine host-tested. UI is build-verified only; layout on 320x480 and P4 screens and drag behaviour are not yet verified on hardware.
