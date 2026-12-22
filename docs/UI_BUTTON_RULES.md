# UI button placement rules

Owner decisions: minimum touch target 44 px at 100 % zoom, scaled with UI zoom (85/100/115 %); Wi-Fi "Avbryt" stays as is (different function); Karaoke back moves top-left; Keen/TIM side-column back buttons are landscape exceptions. Menus and sub-menus follow the same rule (0.30.28: back in the header, never at the bottom of a list). Implemented in 0.30.27 via `Theme::backButton` for Sudoku, Solitaire, Color Sort, Hitori, Chips, Touch test, Yatzy player centre, Supernova, Settings, Karaoke; Loom, Sky, Multiplayer, Update/OTA remain.

Status: draft. No code follows these rules yet. The survey below was done by
reading `main/ui_*.cpp`; sizes and positions are taken from the call sites and
have not been measured on the device. Screens marked "unchecked" still need a
closer read before the rules are finalised.

## Survey of current placement

| Screen | File | Back / exit | Notes |
|---|---|---|---|
| Settings pages | `ui_settings.cpp` | Header, left, `LV_SYMBOL_LEFT`, `buttonWMin() x buttonH()` | Save/Cancel at the bottom |
| Wi-Fi | `ui_wifi.cpp` | "Cancel" bottom-right | Rescan bottom-left |
| Clock set | `ui_clock.cpp` | "Cancel" with close icon, 146x44 | Dialog |
| Supernova list / web | `ui_supernova.cpp` | Header, left, 44x36 icon | Wi-Fi/remote button next to title; sort/filter bars under the header |
| Yatzy game | `ui_yatzy.cpp` | Header, left, 44x36 icon | Result "Menu" button at the bottom |
| Yatzy menus (players, pick, history) | `ui_yatzy.cpp` | Text "Back" in a footer or row, bottom | Several variants (`LV_PCT(47)`, auto width) |
| Sudoku / Solitaire / Color Sort / Hitori / Chips / Touch test | `ui_<game>.cpp` | Header, left, 32x32 icon at (6,6) | Prompts use 110x40 text "Back" |
| Keen | `ui_keen.cpp` | Side column, top, `colW x 48` | Landscape; also acts as exit |
| TIM | `ui_tim.cpp` | Side column, top-left, `colW x 72` | Landscape; restart and Esc stacked below |
| Karaoke | `ui_karaoke.cpp` | Top-right, square `buttonH` | Sheet close also top-right |
| Loom / Sky (adventures) | `ui_loom.cpp`, `ui_sky.cpp` | In-game icon; dialog back top-right | Unchecked: exact in-game position |
| Multiplayer | `ui_multiplayer.cpp` | Text + left icon | Unchecked: placement |
| Update / OTA | `ui_update.cpp`, `ui_ota.cpp` | No back on the status screen; OTA overlay has a close symbol | Unchecked |

Main findings:

- There is no shared helper; each screen builds its own `Theme::button`.
- Top-left is the majority position, but icon sizes differ (32x32, 44x36,
  `buttonWMin() x buttonH()`, `colW x 48/72`).
- Dialogs and prompts mix top-right close, bottom-right Cancel and bottom text
  "Back".
- Karaoke is the only game with back at the top-right.

## Proposed rules

1. **Back is top-left.** One helper, `Theme::backButton(parent)`, creates the
   `LV_SYMBOL_LEFT` button at the top-left of the header with a minimum touch
   target of 44x44 px (the visual icon may be smaller). Every full screen uses
   it.
2. **If the screen has a menu, back stays top-left and the menu button is
   top-right.** Menu content (help, settings, new game) goes behind it rather
   than being scattered across the screen.
3. **Top-right is for secondary actions and status** (menu, help, battery,
   clock). Never the only way out.
4. **Bottom row is for the screen's main actions** (Save/Cancel, New game,
   Undo). Cancel is left of Save.
5. **Modal dialogs** use a footer with the dismiss action (Cancel/Close);
   confirmations are right-most. A dialog does not need a header back button.
6. **Landscape / side-column games** (Keen, TIM) may keep their back button at
   the top of the left column. This is a documented exception: the 480x800
   header does not exist in landscape.
7. **Exceptions must be recorded** in the table above with a reason.

## Migration plan (after owner approval)

1. Add `Theme::backButton` and a minimum-size metric in `ui_metrics`.
2. Switch screens one at a time, starting with Supernova, Yatzy and the
   32x32 games; verify that the game board still fits with the larger target.
3. Move Karaoke's back to the top-left (its menu/status go top-right).
4. Review Yatzy's footer "Back" variants and the Wi-Fi Cancel button.
5. Record owner-confirmed device results in `docs/ADVENTURE_TODO.md`.

## Open questions

- Is 44 px the right minimum touch size on this panel, or should it follow
  `UiMetrics::buttonH()`?
- Should the Wi-Fi "Cancel" stay at the bottom (flow action) or become a
  top-left back?
- Karaoke: is top-right back intentional (thumb reach in the car mount)?
