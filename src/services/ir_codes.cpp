#include "ir_codes.h"

namespace ir {
const char* protoName(IrProto p) {
    switch (p) { case IrProto::Nec: return "NEC"; case IrProto::Samsung: return "Samsung"; case IrProto::Sony: return "Sony SIRC"; case IrProto::Rc5: return "RC-5"; }
    return "";
}

static void bits(std::vector<uint16_t>& v, uint32_t data, int n, uint16_t mark, uint16_t zero, uint16_t one) {
    for (int i = 0; i < n; i++) { v.push_back(mark); v.push_back((data >> i & 1) ? one : zero); }   // LSB first
}
static IrSignal nec(uint16_t addr, uint16_t cmd) {
    IrSignal s; s.carrierHz = 38000;
    uint8_t b[4];
    if (addr <= 0xFF) { b[0] = addr; b[1] = ~addr; }        // standard: address and its complement
    else { b[0] = addr & 0xFF; b[1] = addr >> 8; }          // extended: full 16-bit address
    b[2] = cmd; b[3] = ~cmd;
    s.us = {9000, 4500};
    for (uint8_t byte : b) bits(s.us, byte, 8, 560, 560, 1690);
    s.us.push_back(560);                                    // final mark
    return s;
}
static IrSignal samsung(uint16_t addr, uint16_t cmd) {
    IrSignal s; s.carrierHz = 38000;
    s.us = {4500, 4500};
    bits(s.us, addr, 8, 560, 560, 1690);
    bits(s.us, addr, 8, 560, 560, 1690);
    bits(s.us, cmd, 8, 560, 560, 1690);
    bits(s.us, (uint8_t)~cmd, 8, 560, 560, 1690);
    s.us.push_back(560);
    return s;
}
static IrSignal sony(uint16_t addr, uint16_t cmd) {
    IrSignal s; s.carrierHz = 40000; s.repeats = 3; s.gapUs = 10000;
    s.us = {2400, 600};                                     // header
    for (int i = 0; i < 7; i++) { s.us.push_back((cmd >> i & 1) ? 1200 : 600); s.us.push_back(600); }
    for (int i = 0; i < 5; i++) { s.us.push_back((addr >> i & 1) ? 1200 : 600); s.us.push_back(600); }
    s.us.pop_back();                                        // ends on a mark
    return s;
}
static IrSignal rc5(uint16_t addr, uint16_t cmd) {
    IrSignal s; s.carrierHz = 36000; s.repeats = 2; s.gapUs = 40000;
    static bool toggle = false; toggle = !toggle;
    // 14 Manchester bits: two start 1s, toggle, 5 address, 6 command. Each half-bit is 889 us.
    uint16_t frame = (0b11 << 12) | (toggle << 11) | ((addr & 0x1F) << 6) | (cmd & 0x3F);
    std::vector<uint8_t> level;                             // the modulated signal, half-bit by half-bit
    for (int i = 13; i >= 0; i--) { int b = frame >> i & 1; level.push_back(!b); level.push_back(b); }
    // Collapse equal neighbours into mark/space runs. The line idles low, so a leading space is dropped.
    size_t i = 0;
    while (i < level.size() && level[i] == 0) i++;
    while (i < level.size()) {
        uint8_t cur = level[i];
        int run = 0;
        while (i < level.size() && level[i] == cur) { run++; i++; }
        s.us.push_back(run * 889);
    }
    return s;
}
IrSignal encode(const IrCode& c) {
    switch (c.proto) {
        case IrProto::Nec: return nec(c.addr, c.cmd);
        case IrProto::Samsung: return samsung(c.addr, c.cmd);
        case IrProto::Sony: return sony(c.addr, c.cmd);
        case IrProto::Rc5: return rc5(c.addr, c.cmd);
    }
    return {};
}

// --- Brand remotes. Codes are the widely published ones; the sweep below is the catch-all. ---
#define N IrProto::Nec
#define SS IrProto::Samsung
#define SY IrProto::Sony
#define R5 IrProto::Rc5
static const Button samsungBtns[] = {
    {"Power", {SS, 0x07, 0x02}}, {"Source", {SS, 0x07, 0x01}}, {"Vol +", {SS, 0x07, 0x07}}, {"Vol -", {SS, 0x07, 0x0B}},
    {"Mute", {SS, 0x07, 0x0F}}, {"Ch +", {SS, 0x07, 0x12}}, {"Ch -", {SS, 0x07, 0x10}}, {"Menu", {SS, 0x07, 0x1A}},
    {"Up", {SS, 0x07, 0x60}}, {"Down", {SS, 0x07, 0x61}}, {"Left", {SS, 0x07, 0x65}}, {"Right", {SS, 0x07, 0x62}},
    {"Enter", {SS, 0x07, 0x68}}, {"Return", {SS, 0x07, 0x58}}, {"Home", {SS, 0x07, 0x79}}, {"Exit", {SS, 0x07, 0x2D}},
};
static const Button lgBtns[] = {
    {"Power", {N, 0x04, 0x08}}, {"Input", {N, 0x04, 0x0B}}, {"Vol +", {N, 0x04, 0x02}}, {"Vol -", {N, 0x04, 0x03}},
    {"Mute", {N, 0x04, 0x09}}, {"Ch +", {N, 0x04, 0x00}}, {"Ch -", {N, 0x04, 0x01}}, {"Menu", {N, 0x04, 0x43}},
    {"Up", {N, 0x04, 0x40}}, {"Down", {N, 0x04, 0x41}}, {"Left", {N, 0x04, 0x07}}, {"Right", {N, 0x04, 0x06}},
    {"OK", {N, 0x04, 0x44}}, {"Back", {N, 0x04, 0x28}}, {"Home", {N, 0x04, 0x7C}}, {"Exit", {N, 0x04, 0x5B}},
};
static const Button sonyBtns[] = {
    {"Power", {SY, 0x01, 0x15}}, {"Input", {SY, 0x01, 0x25}}, {"Vol +", {SY, 0x01, 0x12}}, {"Vol -", {SY, 0x01, 0x13}},
    {"Mute", {SY, 0x01, 0x14}}, {"Ch +", {SY, 0x01, 0x10}}, {"Ch -", {SY, 0x01, 0x11}}, {"Home", {SY, 0x01, 0x60}},
    {"Up", {SY, 0x01, 0x74}}, {"Down", {SY, 0x01, 0x75}}, {"Left", {SY, 0x01, 0x34}}, {"Right", {SY, 0x01, 0x33}},
    {"Enter", {SY, 0x01, 0x65}}, {"Return", {SY, 0x01, 0x63}}, {"Menu", {SY, 0x01, 0x64}}, {"Mute", {SY, 0x01, 0x14}},
};
static const Button philipsBtns[] = {
    {"Power", {R5, 0x00, 0x0C}}, {"Vol +", {R5, 0x00, 0x10}}, {"Vol -", {R5, 0x00, 0x11}}, {"Mute", {R5, 0x00, 0x0D}},
    {"Ch +", {R5, 0x00, 0x20}}, {"Ch -", {R5, 0x00, 0x21}}, {"Menu", {R5, 0x00, 0x52}}, {"OK", {R5, 0x00, 0x57}},
    {"Up", {R5, 0x00, 0x58}}, {"Down", {R5, 0x00, 0x59}}, {"Left", {R5, 0x00, 0x55}}, {"Right", {R5, 0x00, 0x56}},
    {"1", {R5, 0x00, 0x01}}, {"2", {R5, 0x00, 0x02}}, {"3", {R5, 0x00, 0x03}}, {"Back", {R5, 0x00, 0x0A}},
};
static const Remote kRemotes[] = {
    {"Samsung TV", samsungBtns, 16}, {"LG TV", lgBtns, 16}, {"Sony TV", sonyBtns, 16}, {"Philips TV", philipsBtns, 16},
};
const Remote* remotes(int& n) { n = sizeof kRemotes / sizeof *kRemotes; return kRemotes; }

// Power codes for the sweep: common TV brands across the four protocols.
static const IrCode kPower[] = {
    {SS, 0x07, 0x02},                                    // Samsung
    {N, 0x04, 0x08}, {N, 0x20DF, 0x10},                  // LG (NEC, two common addresses)
    {SY, 0x01, 0x15},                                    // Sony
    {R5, 0x00, 0x0C},                                    // Philips / RC5
    {N, 0x00, 0x00}, {N, 0x40, 0x0A}, {N, 0x08, 0x0C},   // Vizio / generic NEC sets
    {N, 0x02, 0x3D}, {N, 0x7F80, 0x11},                  // Toshiba, generic
    {N, 0x10, 0x90}, {N, 0x04FB, 0x08},                  // Hisense, TCL
    {N, 0x01, 0xA8}, {N, 0x84, 0x0E},                    // Sharp, Panasonic-NEC fallback
    {SY, 0x01, 0xA90},                                   // Sony (15-bit style fallback)
    {N, 0x3434, 0x10}, {N, 0x866B, 0x12},                // Insignia, Element
    {SS, 0x07, 0x98}, {N, 0x04, 0xC5},                   // Samsung alt, LG alt
    {N, 0xBF00, 0x4D}, {N, 0x40BF, 0x12},                // JVC, generic
};
const IrCode* powerCodes(int& n) { n = sizeof kPower / sizeof *kPower; return kPower; }
}
