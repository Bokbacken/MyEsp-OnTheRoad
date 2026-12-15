#pragma once
#include <stdint.h>

namespace MyOta {
struct BoardIdentity {
    uint32_t magic;
    char name[12];
};
constexpr uint32_t BOARD_MAGIC = 0x4252544f;
constexpr const char *boardName()
{
    return "P4_43";
}
}
