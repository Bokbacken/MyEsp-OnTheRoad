#pragma once
#include <cstddef>

namespace UiSolitaire {
void show();
bool running();
enum class Pref { DRAW, STYLE, SIDE };
const char *prefLabel(Pref pref);   // Current value as a button label
void togglePref(Pref pref);         // Switches the value for the chosen player (or the guest default) and saves it
void appliesTo(char *out, size_t cap);   // "Applies to: ..." line for the settings page
}
