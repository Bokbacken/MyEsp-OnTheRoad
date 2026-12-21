#pragma once
#include "esp_attr.h"
#ifndef EXT_RAM_ATTR
#ifdef EXT_RAM_BSS_ATTR
#define EXT_RAM_ATTR EXT_RAM_BSS_ATTR
#else
#define EXT_RAM_ATTR
#endif
#endif
