// Fills out a guitar that plays alone: a second take through a second copy of the rig, and a bass guitar an octave below.
// Both come from the dry guitar. The first take is never delayed, so playing feels the same with it on or off.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace thick
{
constexpr double pi = 3.14159265358979323846;
inline float coef (double ms, double fs) { return (float) (1 - std::exp (-1000.0 / (ms * fs))); }

struct LowPass     // 12 dB/octave
{
    double b = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (double f, double q, double fs) { const double w = 2 * pi * std::min (f / fs, 0.45), al = std::sin (w) / (2 * q), a0 = 1 + al; b = (1 - std::cos (w)) / 2 / a0; a1 = -2 * std::cos (w) / a0; a2 = (1 - al) / a0; }
    float operator() (float x) { const double y = b * x + z1; z1 = 2 * b * x - a1 * y + z2; z2 = b * x - a2 * y; return (float) y; }
    void reset() { z1 = z2 = 0; }
};
struct OnePole { float a = 1, z = 0; void set (double f, double fs) { a = (float) (1 - std::exp (-2 * pi * std::min (f / fs, 0.45))); } float lp (float x) { return z += a * (x - z); } float hp (float x) { return x - lp (x); } };

// Hears a new pick stroke within a millisecond or two.
struct Onset
{
    float fast = 0, slow = 0, fA = 1, fR = 1, sA = 1, sR = 1; int wait = 0, gap = 0;
    void prepare (double fs) { fA = coef (0.3, fs); fR = coef (15, fs); sA = coef (25, fs); sR = coef (60, fs); gap = (int) (0.065 * fs); fast = slow = 0; wait = 0; }
    bool operator() (float x)
    {
        const float a = std::abs (x); fast += (a > fast ? fA : fR) * (a - fast); const bool hit = wait == 0 && fast > 1.8f * slow + 0.004f;
        slow += (fast > slow ? sA : sR) * (fast - slow); if (hit) wait = gap; else if (wait > 0) --wait;
        return hit;
    }
};

// The same part played again: every stroke lands a little differently in time and strength, and the pitch wanders by a few cents.
class SecondTake
{
public:
    void prepare (double sr)
    {
        fs = sr; d.assign ((size_t) (0.05 * fs) + 8, 0.0f); w = 0; now = old = (float) (0.013 * fs); fade = 1; step = (float) (1 / (0.005 * fs)); level = aim = 1; levC = coef (4, fs);
        seed = 7; p1 = 0; p2 = 0.3; body.set (500, fs); bite.set (2200, fs); body.z = bite.z = 0;
    }
    float operator() (float x, bool stroke)
    {
        if (stroke && fade >= 1)      // the new timing is in place before the delayed stroke arrives
        {
            old = now; do now = (float) ((0.008 + 0.012 * random()) * fs); while (std::abs (now - old) < 0.0025 * fs);
            fade = 0; aim = (float) (0.89 + 0.22 * random());
        }
        d[(size_t) w] = x; if (++w == (int) d.size()) w = 0;
        p1 += 0.37 / fs; if (p1 >= 1) p1 -= 1;
        p2 += 0.83 / fs; if (p2 >= 1) p2 -= 1;
        const float drift = (float) (fs * (0.0009 * std::sin (2 * pi * p1) + 0.0003 * std::sin (2 * pi * p2)));
        float y = read (now + drift); if (fade < 1) { y = old == now ? y : read (old + drift) * (1 - fade) + y * fade; fade = std::min (1.0f, fade + step); }
        level += levC * (aim - level); y *= level;
        const float low = body.lp (y), high = y - bite.lp (y); return y - 0.14f * low + 0.16f * high;      // another guitar, slightly leaner
    }
private:
    double random() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / 16777216.0; }
    float read (float t) const { const int n = (int) d.size(), i = (int) t; const float f = t - (float) i; int a = w - 1 - i; if (a < 0) a += n; int b = a - 1; if (b < 0) b += n; return d[(size_t) a] + f * (d[(size_t) b] - d[(size_t) a]); }
    double fs = 48000, p1 = 0, p2 = 0; std::vector<float> d; int w = 0; float now = 0, old = 0, fade = 1, step = 0, level = 1, aim = 1, levC = 1; unsigned seed = 7; OnePole body, bite;
};

// A bass an octave under the lowest notes. It plays the lows back at half speed and, before it falls behind, skips ahead
// by whole periods of the waveform, which also works for power chords. High notes stay below its filter, so leads get no bass.
class Bass
{
public:
    void prepare (double sr)
    {
        fs = sr; every = std::max (1, (int) (fs / 3000)); rate = fs / every; d.assign (1024, 0.0f); total = 0; phase = 0; gain = 0;
        lag = old = (float) (0.002 * rate); fade = 1; step = (float) (1 / (0.006 * fs)); retry = 0;
        for (auto* f : { &in1, &in2, &out1, &out2, &grit }) f->reset();
        in1.set (85, 0.54, fs); in2.set (85, 1.31, fs); out1.set (400, 0.6, fs); out2.set (1100, 0.6, fs); grit.set (900, 0.7, fs); rumble.set (30, fs); under.set (140, fs); rumble.z = under.z = 0;
        env = 0; eA = coef (2, fs); eR = coef (90, fs); hear = 0; hR = coef (12, fs); hold = 0; gO = coef (2, fs); gC = coef (14, fs);
    }
    // x: the guitar after INPUT. Returns a bass of even strength, about 0.2 RMS while a low note rings.
    float operator() (float x, bool stroke, float gate, bool gateOff)
    {
        const float a = std::abs (x); hear += (a > hear ? 0.5f : hR) * (a - hear);
        if (hear > gate) hold = (int) (0.03 * fs); else if (hold > 0 && hear < gate * 0.6f) --hold;
        const float open = hold > 0 || gateOff ? 1.0f : 0.0f; gain += (open > gain ? gO : gC) * (open - gain);

        const float low = in2 (in1 (x));
        if (++phase >= every) { phase = 0; d[(size_t) (total++ & 1023)] = low; lag += 1; old += 1; }
        lag -= 0.5f / (float) every; old -= 0.5f / (float) every;
        if (stroke && fade >= 1 && lag > 0.008 * rate) jump ((float) (0.002 * rate));
        else if (fade >= 1 && lag > 0.030 * rate && --retry <= 0) { retry = (int) (0.002 * fs); splice(); }
        float y = read (lag);
        if (fade < 1) { y = read (old) * (1 - fade) + y * fade; fade = std::min (1.0f, fade + step); }

        // The unshifted lows are the bass's own second harmonic and arrive without delay, so they sharpen its attack.
        const float e = std::max (std::abs (y), std::abs (low)); env += (e > env ? eA : eR) * (e - env);
        y = (y + 0.8f * low) * 0.5f / (env + 0.012f);                 // evens out the notes, without lifting noise
        // The fundamental of a low bass is below most headphones and small speakers. Its overtones are what they play.
        const float warm = out1 (std::tanh (2.4f * y + 0.7f) - 0.604368f), edge = grit (std::tanh (7.0f * y + 0.5f) - 0.462117f);
        return gain * 0.36f * rumble.hp (out2 (warm + 0.35f * under.hp (edge)));
    }
private:
    void jump (float to) { old = lag; lag = to; fade = 0; }
    float at (int back) const { return d[(size_t) ((total - 1 - back) & 1023)]; }
    float read (float t) const      // t samples of the slow clock behind the newest one, cubic
    {
        t = std::min (std::max (t, 1.0f), 1000.0f); const int i = (int) t; const float f = t - (float) i, a = at (i - 1), b = at (i), c = at (i + 1), e = at (i + 2);
        return b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - e + f * (3 * (b - c) + e - a)));
    }
    void splice()      // skips by the longest stretch after which the waveform repeats, to a fraction of a sample so the pitch stays true
    {
        const int r = (int) lag, n = (int) (0.027 * rate), lo = (int) (0.009 * rate), hi = std::min (r - 3, (int) match.size() - 1); float best = 0;
        for (int j = lo; j <= hi; ++j)
        {
            float xy = 0, xx = 1e-9f, yy = 1e-9f; for (int k = 0; k < n; ++k) { const float a = at (r + k), b = at (r - j + k); xy += a * b; xx += a * a; yy += b * b; }
            match[(size_t) j] = xy / std::sqrt (xx * yy); best = std::max (best, match[(size_t) j]);
        }
        const bool late = lag > 0.06 * rate; if (best < 0.97f && ! late) return;
        for (int j = hi - 1; j > lo; --j)
        {
            const float a = match[(size_t) j - 1], b = match[(size_t) j], c = match[(size_t) j + 1]; if (b < best - 0.01f || b < a || b < c) continue;
            const float bend = a - 2 * b + c; old = lag; lag -= (float) j + (bend < -1e-9f ? 0.5f * (a - c) / bend : 0.0f); fade = 0; return;
        }
        if (late) jump ((float) (0.002 * rate));
    }
    double fs = 48000, rate = 3000; std::vector<float> d; std::array<float, 256> match {}; int every = 16, phase = 0, retry = 0, hold = 0; unsigned total = 0;
    float lag = 0, old = 0, fade = 1, step = 0, env = 0, eA = 1, eR = 1, hear = 0, hR = 1, gain = 0, gO = 1, gC = 1; LowPass in1, in2, out1, out2, grit; OnePole rumble, under;
};

// Mixes the parts. The artist's engine runs in between, on "first" for the left and on "second" for the right.
class Thicken
{
public:
    static constexpr int block = 256;
    std::array<float, block> inL {}, inR {}, second {}, low {}, sL {}, sR {};

    void prepare (double sr)
    { fs = sr; slowC = coef (15, fs); monoC = coef (200, fs); upC = coef (120, fs); downC = coef (500, fs); limR = coef (80, fs); limA = coef (0.3, fs); gD = gB = 0; reset(); }
    void reset() { onset.prepare (fs); take.prepare (fs); bass.prepare (fs); eL = eR = 0; mono = 0.5f; ref = 0.01f; duck = 1; }
    bool busy (float wantDouble, float wantBass) const { return wantDouble > 0 || wantBass > 0 || gD > 0 || gB > 0; }
    bool doubling (float wantDouble) const { return wantDouble > 0 || gD > 0; }

    void listen (const float* l, const float* r, int n, float input, float gateDb)
    {
        const float g = std::pow (10.0f, input * 0.05f), gate = std::pow (10.0f, gateDb * 0.05f);
        for (int i = 0; i < n; ++i)
        {
            float x = std::isfinite (l[i]) ? l[i] : 0.0f; inL[(size_t) i] = x;
            if (r != nullptr)           // like the engines: a guitar in one side of a stereo pair keeps its level
            {
                const float y = std::isfinite (r[i]) ? r[i] : 0.0f; inR[(size_t) i] = y; eL += monoC * (x * x - eL); eR += monoC * (y * y - eR);
                mono += monoC * ((std::min (eL, eR) < std::max (eL, eR) * 1e-4f ? 1.0f : 0.5f) - mono); x = (x + y) * mono;
            }
            const float v = std::min (std::max (x * g, -8.0f), 8.0f); const bool stroke = onset (v);
            second[(size_t) i] = take (x, stroke); low[(size_t) i] = bass (v, stroke, gate, gateDb <= -89.5f);
        }
    }
    // l, r: the first take, replaced by the mix. r may be null. sL and sR hold the second take when doubling. Returns the peak.
    float mix (float* l, float* r, int n, float wantDouble, float wantBass)
    {
        float peak = 0;
        for (int i = 0; i < n; ++i)
        {
            gD += slowC * (wantDouble - gD); gB += slowC * (wantBass - gB);
            if (std::abs (gD - wantDouble) < 1e-4f) gD = wantDouble;
            if (std::abs (gB - wantBass) < 1e-4f) gB = wantBass;
            const float a = l[i];
            // The bass follows the loudness of the chosen sound, so it sits right with every artist and OUTPUT setting.
            const float e = a * a; if (e > ref * 0.003f || ref > 0.01f) ref += (e > ref ? upC : downC) * (e - ref);
            const float b = 5.0f * std::sqrt (ref) * bassLevel * gB * low[(size_t) i];
            float x = a, y = r != nullptr ? r[i] : a;
            if (r != nullptr && gD > 0) { const float t = gD * (float) pi * 0.5f; y = std::cos (t) * y + 1.08f * std::sin (t) * sR[(size_t) i]; }
            x += b; y += b;
            const float p = std::max (std::abs (x), std::abs (y)), need = p > 0.8f ? 0.8f / p : 1.0f; duck += (need < duck ? limA : limR) * (need - duck);
            x = limit (x * duck); y = limit (y * duck); l[i] = x; if (r != nullptr) r[i] = y;
            peak = std::max (peak, std::max (std::abs (x), std::abs (y)));
        }
        return peak;
    }
private:
    static constexpr float bassLevel = 2.0f;
    static float limit (float x) { const float a = std::abs (x); return a <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x); }
    double fs = 48000; Onset onset; SecondTake take; Bass bass;
    float gD = 0, gB = 0, slowC = 1, monoC = 1, upC = 1, downC = 1, limA = 1, limR = 1, eL = 0, eR = 0, mono = 0.5f, ref = 0.01f, duck = 1;
};
} // namespace thick
