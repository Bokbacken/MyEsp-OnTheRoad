#pragma once
// .opt optimisation file (JSON, see docs/GAME_LIBRARY.md). Patterns are matched on bytes, so a wrong pattern can only
// be inert, never change what the program does.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace otr_dos {

// A timer wait loop: `cx` + 65536 * `dx` rounds of `perRound` instructions that ends early when the byte at DS:[word at
// match[flagAt]] becomes `value` (set by the timer ISR). While it spins with nothing pending, emulated time jumps ahead.
struct WaitFlagLoop {
    std::vector<uint8_t> bytes, mask;   // mask 0 = wildcard byte
    int flagAt = 0;                     // index in bytes of the 16-bit flag offset
    uint8_t value = 0xFF;
    int perRound = 4;
    std::vector<int> ipAt;              // byte offsets inside `bytes` where IP may rest
};

struct OptFile {
    int format = 0;
    std::vector<WaitFlagLoop> loops;
    int ignored = 0;                    // patterns of unknown type or invalid fields
    std::string error;                  // empty when the file is usable
};

constexpr int kOptMaxFormat = 1;

// Parses `.opt` text. A file with a newer `format`, or malformed JSON, yields a non-empty error and no patterns.
bool parseOpt(const char *text, size_t len, OptFile &out);

// The loop used by fix=idle (Lemmings and Oh No! More Lemmings).
WaitFlagLoop lemmingsWaitLoop();

}  // namespace otr_dos
