#pragma once

namespace UiColorSort {
void show();
bool running();
const char *patternsLabel();   // Current pattern setting as a button label
void togglePatterns();         // Cycles marks on the colours (off, symbols, stripes) and saves it
}
