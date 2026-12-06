// ui_settings.h - on-device settings: brightness, LED, dice animation time, default game,
// Wi-Fi / web address info and a live touch test. Changes are saved to NVS on "Spara".
#pragma once

#include <stdint.h>

namespace UiSettings {
void show();                 // Must run in the LVGL task or with Display::lock() held
// Game settings opened from inside a game: only that game's settings are listed and Save/Cancel/Back
// return through `back` (the game's own start screen) instead of the settings menu.
enum class Game : uint8_t { ALL, SUDOKU, SOLITAIRE, COLORSORT };
void showForGame(Game game, void (*back)());
bool toggleSound();          // Persists the status-bar mute toggle, keeping an open editor in sync
bool togglePowerSaving();    // Persists the battery long-press toggle, keeping an open editor in sync
void prepareForMenuNavigation(); // Stops settings timers and reverts unsaved live previews
void applyHardware();        // Applies brightness / LED settings from Config (any task)
// Applies Config's independent textSize and screenZoom using physical P4 reference sizes. Screens built
// afterwards use the new sizes; UiYatzy::showMenu() calls this before building the menu.
void applyTextSize();
uint8_t maxTextSize();       // Largest MyFonts::TextSize value supported by this panel
}
