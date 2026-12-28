// IR protocol encoders and a built-in code library. No hardware here, so the
// waveforms are unit-tested on a PC; the device just transmits the durations.
#pragma once
#include <stdint.h>
#include <string>
#include <vector>

enum class IrProto : uint8_t { Nec, Samsung, Sony, Rc5 };

struct IrCode {
    IrProto proto;
    uint16_t addr;
    uint16_t cmd;
};

// A pulse train in microseconds: mark, space, mark, space, ... (starts on a mark).
struct IrSignal {
    std::vector<uint16_t> us;
    int carrierHz = 38000;
    int repeats = 1;            // whole-frame repeats (Sony and RC5 want several)
    uint16_t gapUs = 0;         // quiet time added between repeats
};

namespace ir {
IrSignal encode(const IrCode& c);

// A named button for a brand remote.
struct Button { const char* label; IrCode code; };
struct Remote { const char* brand; const Button* buttons; int count; };
const Remote* remotes(int& count);

// Power codes swept one after another by the "turn TVs off" tool.
const IrCode* powerCodes(int& count);
const char* protoName(IrProto p);
}
