#pragma once

namespace UiSolitaire {
void show();
bool running();
enum class Pref { DRAW, STYLE, SIDE };
const char *prefLabel(Pref pref);   // Current value as a button label
void togglePref(Pref pref);         // Switches the value and saves it
}
