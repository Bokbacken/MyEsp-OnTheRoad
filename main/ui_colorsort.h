#pragma once

namespace UiColorSort {
void show();
bool running();
const char *patternsLabel();   // Current pattern setting as a button label
void togglePatterns();         // Switches pattern marks on the colours and saves it
}
