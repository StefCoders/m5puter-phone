#include "eq.h"
#include <math.h>

namespace eq {
const char* const bandName[3] = {"Bass", "Mid", "Treble"};
static const float kCenter[3] = {110.0f, 1100.0f, 6500.0f};
static const float kStepDb = 1.5f;

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1 = 0, z2 = 0;
    inline float step(float x) {                 // transposed direct form II
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};
static Biquad band[3];
static int gains[3] = {0, 0, 0};
static int builtRate = 0;
static bool on = false;

static void shelf(Biquad& q, float f, float db, float sr, bool high) {
    float A = powf(10.0f, db / 40.0f), w = 2 * (float)M_PI * f / sr, c = cosf(w), s = sinf(w);
    float alpha = s / 2 * sqrtf((A + 1 / A) * (1 / 0.9f - 1) + 2);
    float ap = 2 * sqrtf(A) * alpha, sign = high ? 1 : -1;
    float a0 = (A + 1) - sign * (A - 1) * c + ap;
    q.b0 = A * ((A + 1) + sign * (A - 1) * c + ap) / a0;
    q.b1 = sign * -2 * A * ((A - 1) + sign * (A + 1) * c) / a0;
    q.b2 = A * ((A + 1) + sign * (A - 1) * c - ap) / a0;
    q.a1 = sign * 2 * ((A - 1) - sign * (A + 1) * c) / a0;
    q.a2 = ((A + 1) - sign * (A - 1) * c - ap) / a0;
}
static void peak(Biquad& q, float f, float db, float sr) {
    float A = powf(10.0f, db / 40.0f), w = 2 * (float)M_PI * f / sr, c = cosf(w), s = sinf(w);
    float alpha = s / (2 * 0.9f);
    float a0 = 1 + alpha / A;
    q.b0 = (1 + alpha * A) / a0;
    q.b1 = -2 * c / a0;
    q.b2 = (1 - alpha * A) / a0;
    q.a1 = -2 * c / a0;
    q.a2 = (1 - alpha / A) / a0;
}
static void build(int sr) {
    for (int i = 0; i < 3; i++) {
        float db = gains[i] * kStepDb;
        if (i == 0) shelf(band[i], kCenter[i], db, sr, false);
        else if (i == 2) shelf(band[i], kCenter[i], db, sr, true);
        else peak(band[i], kCenter[i], db, sr);
    }
    builtRate = sr;
}
void setGains(int b, int m, int t) {
    auto cl = [](int v) { return v < -8 ? -8 : v > 8 ? 8 : v; };
    gains[0] = cl(b); gains[1] = cl(m); gains[2] = cl(t);
    on = gains[0] || gains[1] || gains[2];
    builtRate = 0;                               // rebuilt on next process
}
int gain(int b) { return gains[b]; }
bool active() { return on; }
void reset() { for (auto& q : band) q.z1 = q.z2 = 0; }
void process(int16_t* s, int n, int sr) {
    if (!on || sr <= 0) return;
    if (sr != builtRate) build(sr);
    for (int i = 0; i < n; i++) {
        float x = s[i];
        for (auto& q : band) x = q.step(x);
        s[i] = x > 32767 ? 32767 : x < -32768 ? -32768 : (int16_t)lrintf(x);
    }
}
}
