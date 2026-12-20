#ifndef GUI_ERROR_H
#define GUI_ERROR_H

#include "common/str.h"

namespace GUI {
void displayErrorDialog(const char *text);
void displayErrorDialog(const Common::U32String &text);
}

#endif