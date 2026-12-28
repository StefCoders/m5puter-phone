#pragma once
#include <stdint.h>

struct Theme {
    const char* name;
    uint32_t bg, surface, raised;       // background, cards, selected rows
    uint32_t text, muted, faint;
    uint32_t accent, accent2, onAccent; // accent2 ends the gradients
    uint32_t good, bad;
};

namespace theme {
extern const Theme kThemes[];
extern const int kCount;
extern const Theme* current;
void set(int index);
int index();
uint32_t mix(uint32_t a, uint32_t b, int percentB);
}
#define TH (*theme::current)
