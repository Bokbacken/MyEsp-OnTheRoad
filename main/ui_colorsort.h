#pragma once
#include <cstddef>

namespace UiColorSort {
void show();
bool running();
const char *patternsLabel();   // Current pattern setting as a button label
void appliesTo(char *out, size_t cap);   // "Applies to: ..." line for the settings page
void togglePatterns();         // Cycles marks on the colours (off, symbols, stripes) and saves it
}
