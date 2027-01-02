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

// A BIOS tick delay: `push es; mov ax,40h; mov es,ax; mov ax,es:[6Ch]; pop es; mov bx,ax; sub ax,[last]; cmp al,[limit]; jb back`.
// While fewer than [limit] ticks have passed since [last], emulated time jumps to the next 18.2 Hz tick.
struct TickWaitLoop {
    std::vector<uint8_t> bytes, mask;
    int lastAt = 0, limitAt = 0;        // indices in bytes of the 16-bit offsets of [last] and [limit]
    std::vector<int> ipAt;
};

// A game-timer delay (id Software's WaitTicks): the loop waits while `(word [counter] - word [last]) < limit`, where the
// timer ISR advances [counter]. While that holds with nothing pending, emulated time jumps to the next timer tick.
struct CounterWaitLoop {
    std::vector<uint8_t> bytes, mask;
    int counterAt = 0, lastAt = 0, limitAt = 0;   // indices of the two 16-bit offsets and of the 8-bit limit
    std::vector<int> ipAt;
};

struct OptFile {
    std::vector<CounterWaitLoop> counterLoops;
    std::vector<TickWaitLoop> tickLoops;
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
