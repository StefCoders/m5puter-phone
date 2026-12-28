#include "theme.h"

namespace theme {
//            bg        surface   raised    text      muted     faint     accent    accent2   onAccent  good      bad
const Theme kThemes[] = {
    {"Midnight", 0x0B0D14, 0x171A25, 0x252A3B, 0xF2F4FA, 0x98A0B8, 0x4A5168, 0x7C8CFF, 0xC07CFF, 0x0B0D14, 0x5FD6A0, 0xFF7A85},
    {"Ember",    0x120C0A, 0x211714, 0x35241E, 0xFBF1EC, 0xB59C91, 0x614C43, 0xFF8A5C, 0xFFC46B, 0x1A0E09, 0x8FD67A, 0xFF6B7A},
    {"Lagoon",   0x07110F, 0x10201D, 0x1A322D, 0xEAF7F3, 0x8BADA4, 0x3F5A53, 0x45D6B5, 0x5BB6FF, 0x04130F, 0x7BE08A, 0xFF7F7F},
    {"Graphite", 0x000000, 0x161616, 0x2A2A2A, 0xFFFFFF, 0xA0A0A0, 0x555555, 0xFFFFFF, 0x8E8E8E, 0x000000, 0xCFCFCF, 0xFF8080},
    {"Paper",    0xF6F3EC, 0xFFFFFF, 0xE6E0D3, 0x1E1C18, 0x6B665B, 0xB3AC9D, 0x2F5DDB, 0x8A4FD8, 0xFFFFFF, 0x1E8A55, 0xC8323F},
};
const int kCount = sizeof kThemes / sizeof *kThemes;
const Theme* current = &kThemes[0];
void set(int i) { if (i >= 0 && i < kCount) current = &kThemes[i]; }
int index() { return current - kThemes; }
uint32_t mix(uint32_t a, uint32_t b, int p) {
    uint32_t o = 0;
    for (int s = 0; s < 24; s += 8) o |= (uint32_t)(((a >> s & 255) * (100 - p) + (b >> s & 255) * p) / 100) << s;
    return o;
}
}
