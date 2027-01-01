// The equaliser after the amp and effects, and the guide that sets it. Plain C++17, no JUCE.
#pragma once
#include <complex>
#include <numeric>
#include "artists/PolyphiaEngine.h"   // for its filters

struct EqBand { const char* id; const char* freqId; const char* name; fo::Biquad::Type type; float lo, hi, freq, q; const char* tooMuch; const char* tooLittle; };
constexpr int eqBands = 5;
// Each band can only move within the range where its name holds.
inline const std::array<EqBand, eqBands> eqBand { {
    { "eqBody",   "eqBodyFreq",   "Body",   fo::Biquad::LowShelf,  80,   200,  130,  0.7f, "boomy", "thin" },
    { "eqWarmth", "eqWarmthFreq", "Warmth", fo::Biquad::Peak,      200,  500,  300,  1.0f, "muddy", "cold" },
    { "eqMids",   "eqMidsFreq",   "Mids",   fo::Biquad::Peak,      500,  1400, 800,  0.9f, "nasal", "hollow" },
    { "eqBite",   "eqBiteFreq",   "Bite",   fo::Biquad::Peak,      1400, 4000, 2500, 0.9f, "harsh", "blunt" },
    { "eqAir",    "eqAirFreq",    "Air",    fo::Biquad::HighShelf, 4000, 9000, 5500, 0.7f, "fizzy", "dark" } } };
constexpr float eqMaxGain = 12, lowCutOff = 20, highCutOff = 20000;   // a cut at its end stop is out of the circuit

struct EqSettings
{
    bool on = false; float lowCut = lowCutOff, highCut = highCutOff; std::array<float, eqBands> gain {}, freq { 130, 300, 800, 2500, 5500 };
    bool operator== (const EqSettings& o) const { return on == o.on && lowCut == o.lowCut && highCut == o.highCut && gain == o.gain && freq == o.freq; }
    bool operator!= (const EqSettings& o) const { return ! (*this == o); }
};

inline double magnitude (const fo::Biquad& b, double f, double fs)
{ const auto z = std::polar (1.0, -2 * fo::kPi * f / fs); return std::abs ((b.b0 + z * (b.b1 + z * b.b2)) / (1.0 + z * (b.a1 + z * b.a2))); }

// The filters for one set of settings. low and high say how far the two cuts are switched in, 0..1.
struct EqCurve
{
    std::array<fo::Biquad, eqBands> band; fo::Biquad cutLow, cutHigh; float low = 0, high = 0;
    void set (const EqSettings& s, double fs)
    {
        for (size_t i = 0; i < eqBands; ++i) band[i].set (eqBand[i].type, s.freq[i], eqBand[i].q, s.gain[i], fs);
        cutLow.set (fo::Biquad::HP, s.lowCut, 0.707, 0, fs); cutHigh.set (fo::Biquad::LP, s.highCut, 0.707, 0, fs);
    }
    void switchCuts (const EqSettings& s) { low = s.lowCut > lowCutOff + 0.5f ? 1.0f : 0.0f; high = s.highCut < highCutOff - 50 ? 1.0f : 0.0f; }
    double db (double f, double fs) const
    { double m = 1; for (auto& b : band) m *= magnitude (b, f, fs); m *= 1 + low * (magnitude (cutLow, f, fs) - 1); m *= 1 + high * (magnitude (cutHigh, f, fs) - 1); return 20 * std::log10 (m + 1e-9); }
    // Keeps the loudness of a typical guitar the same, so switching the EQ on and off compares tone and not volume.
    double levelMatch (double fs) const
    {
        double a = 0, b = 0; for (double f = 90; f < 9000; f *= 1.33) { const double w = f < 3000 ? 1 : 3000 * 3000 / (f * f); a += w; b += w * std::pow (10, db (f, fs) / 10); }
        return std::sqrt (a / b);
    }
};

class Eq
{
public:
    void prepare (double sampleRate) { fs = sampleRate; slow = (float) (1 - std::exp (-chunk / (0.012 * fs))); step = (float) (1 / (0.01 * fs)); reset(); }
    void reset() { first = true; pos = 0; clear(); }
    // Works in place. r may be null. Returns the output peak, or -1 when the EQ is off and nothing was touched.
    float process (float* l, float* r, int n, const EqSettings& want)
    {
        if (first) wet = want.on ? 1.0f : 0.0f;
        if (! want.on && wet == 0) { first = true; pos = 0; return -1; }
        float peak = 0;
        for (int i = 0; i < n; ++i)
        {
            if (pos == 0) update (want);
            if (++pos == chunk) pos = 0;
            wet += std::min (std::max ((want.on ? 1.0f : 0.0f) - wet, -step), step);
            level += 0.004f * (levelTo - level);
            l[i] = run (l[i], 0); peak = std::max (peak, std::abs (l[i]));
            if (r) { r[i] = run (r[i], 1); peak = std::max (peak, std::abs (r[i])); }
        }
        return peak;
    }
private:
    static constexpr int chunk = 8;
    void clear() { for (auto& c : mem) for (auto& m : c) m = {}; }
    void update (const EqSettings& want)
    {
        if (first) { now = mid = want; clear(); }
        else
        {
            if (settled && want == goal) return;
            // two steps in a row, so a jump also starts gently
            auto go = [this] (float& x, float& m, float t, float close) { m += slow * (t - m); x += slow * (m - x); if (std::abs (t - x) < close && std::abs (t - m) < close) x = m = t; else settled = false; };
            settled = true; go (now.lowCut, mid.lowCut, want.lowCut, 0.1f); go (now.highCut, mid.highCut, want.highCut, 5);
            for (size_t i = 0; i < eqBands; ++i) { go (now.gain[i], mid.gain[i], want.gain[i], 0.01f); go (now.freq[i], mid.freq[i], want.freq[i], 0.5f); }
        }
        const float a = curve.low, b = curve.high; curve.set (now, fs); curve.switchCuts (want);
        if (! first)
        {
            auto go = [this] (float from, float& to) { const float x = from + slow * (to - from); if (std::abs (to - x) > 0.001f) { to = x; settled = false; } };
            go (a, curve.low); go (b, curve.high);
        }
        else settled = true;
        levelTo = (float) curve.levelMatch (fs); if (first) level = levelTo;
        goal = want; first = false;
    }
    float run (float x, size_t c)
    {
        double y = x; auto& m = mem[c]; size_t k = 0;
        auto pass = [&] (const fo::Biquad& b) { auto& z = m[k++]; const double o = b.b0 * y + z[0]; z[0] = b.b1 * y - b.a1 * o + z[1]; z[1] = b.b2 * y - b.a2 * o; return o; };
        for (auto& b : curve.band) y = pass (b);
        y += curve.low * (pass (curve.cutLow) - y); y += curve.high * (pass (curve.cutHigh) - y);
        float o = (float) y * level; const float a = std::abs (o); if (a > 0.8f) o = std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), o);   // never above full scale
        return x + wet * (o - x);
    }
    double fs = 48000; EqSettings now, mid, goal; EqCurve curve; std::array<std::array<std::array<double, 2>, eqBands + 2>, 2> mem {};
    float wet = 0, slow = 1, step = 1, level = 1, levelTo = 1; bool first = true, settled = false; int pos = 0;
};

// How loud each part of the sound is, in dB per equal slice of an octave.
constexpr int eqPoints = 104;
inline double eqPointHz (int i) { return 40 * std::pow (2.0, i / 12.0); }   // 40 Hz to 15 kHz
using EqSpectrum = std::array<double, eqPoints>;
inline size_t eqWindow (double fs) { size_t n = 8192; while (n < 32768 && (double) n < fs * 0.16) n *= 2; return n; }

inline EqSpectrum eqSpectrum (const std::vector<float>& l, const std::vector<float>& r, double fs)   // both eqWindow (fs) long
{
    const size_t n = l.size(); std::vector<std::complex<double>> x (n);
    for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * fo::kPi * (double) i / (double) n); x[i] = { w * l[i], w * r[i] }; }
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (x[i], x[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const auto w = std::polar (1.0, -2 * fo::kPi / (double) len); std::complex<double> t = 1;
        for (size_t k = 0; k < len / 2; ++k, t *= w) for (size_t i = k; i < n; i += len) { const auto u = x[i], v = x[i + len / 2] * t; x[i] = u + v; x[i + len / 2] = u - v; }
    }
    // Left and right went in as one complex signal; their powers add up from the two mirrored halves.
    auto power = [&] (size_t k) { return (std::norm (x[k]) + std::norm (x[(n - k) % n])) / ((double) n * (double) n); };
    EqSpectrum out; const double bin = fs / (double) n;
    for (int i = 0; i < eqPoints; ++i)
    {
        const double f = eqPointHz (i), a = f * 0.9715 / bin, b = std::min (f * 1.0293 / bin, (double) n / 2 - 2); double p = 0; int c = 0;
        for (auto k = (size_t) std::ceil (a); k <= (size_t) b; ++k, ++c) p += power (k);
        if (c == 0) { const auto k = (size_t) (f / bin); const double t = f / bin - (double) k; p = (1 - t) * power (k) + t * power (k + 1); c = 1; }
        out[(size_t) i] = 10 * std::log10 (p / c * f / bin + 1e-14);
    }
    return out;
}

enum EqGoal { Alone, WithBand, Lead };

// Collects what is played, then suggests settings.
class EqListener
{
public:
    static constexpr double seconds = 8;
    void clear() { sum.fill (0); heard = 0; }
    bool add (const EqSpectrum& s, double lasted)   // false for silence
    {
        double total = 0; for (double d : s) total += std::pow (10, d / 10); if (total < 1e-4) return false;
        for (size_t i = 0; i < s.size(); ++i) sum[i] += std::pow (10, s[i] / 10);
        heard += lasted; return true;
    }
    // The long-term balance in dB, smoothed over about an octave, because single notes should not show.
    EqSpectrum balance() const
    {
        // The top of a guitar falls off steeply. Levelled out first, or the louder mids would spill over it and hide its real level.
        auto rise = [] (int i) { const double x = std::max (0.0, i - 54.0); return x * x / 60; }; EqSpectrum m; double total = 1e-12; for (double x : sum) total += x;
        for (int i = 0; i < eqPoints; ++i)
        { double a = 1e-14, b = 0; for (int j = std::max (0, i - 12); j <= std::min (eqPoints - 1, i + 12); ++j) { const double g = std::exp (-0.5 * std::pow ((j - i) / 4.5, 2)); a += g * sum[(size_t) j] / total * std::pow (10, rise (j) / 10); b += g; } m[(size_t) i] = 10 * std::log10 (a / b) - rise (i); }
        return m;
    }
    double progress() const { return std::min (1.0, heard / seconds); }
    EqSettings suggest (EqGoal, bool bassAdded = false) const;   // bassAdded: Thicken plays a bass, whose lows are wanted
private:
    EqSpectrum sum {}; double heard = 0;
};

// Compares the long-term balance with what this plugin's own sounds have in common: a clean and a driven curve, or anything between the two,
// whichever is closest, and leaning a little towards dark or bright to follow the sound. What still sticks out or is missing gets corrected,
// partly and within limits.
inline EqSettings EqListener::suggest (EqGoal goal, bool bassAdded) const
{
    // dB at 80 Hz and every half octave above. Averages of the sounds as played by the test guitar; the two goals are estimates on top.
    static constexpr double clean[]  = { -29.5, -26, -25.5, -24, -22, -19.5, -18, -16.5, -14.5, -14.5, -17.5, -22.5, -29.5, -39.5, -49.5 };
    static constexpr double driven[] = { -23, -21, -20, -19.5, -18.5, -18.5, -18.5, -18.5, -17.5, -16.5, -17, -20, -25, -34, -43 };
    static constexpr double band[]   = { -4, -3, -2, -1.5, -1, -0.5, 0, 0.5, 1, 1, 1.5, 1.5, 1, 0, 0 };
    static constexpr double lead[]   = { -7, -4.5, -3.5, -2.5, -1.5, -0.5, 1, 1.5, 2, 2, 2, 1.5, 1, 0, 0 };
    auto at = [] (const double* t, size_t i) { const double x = std::min (13.999, std::max (0.0, ((double) i - 12) / 6)); const auto k = (size_t) x; return t[k] + (x - (double) k) * (t[k + 1] - t[k]); };
    EqSettings out; out.on = true; out.lowCut = bassAdded ? lowCutOff : goal == Alone ? 40.0f : goal == WithBand ? 75.0f : 110.0f;
    if (heard <= 0) return out;
    const auto m = balance(); EqSpectrum d {}, w {}; double played = 0; const double top = *std::max_element (m.begin(), m.end());
    // Lows that were hardly played carry no information: a solo says nothing about them.
    for (size_t i = 0; i < eqPoints; ++i) { const double f = eqPointHz ((int) i); w[i] = f < (bassAdded ? 200 : 75) || f > 9000 ? 0.0 : f > 640 ? 1.0 : std::min (1.0, std::max (0.0, (m[i] - top + 34) / 12)); played += w[i]; }
    if (played < 12) return out;
    // The top is left out when deciding what kind of sound this is; otherwise fizz would pass for a driven sound.
    EqSpectrum v = w; for (size_t i = 78; i < eqPoints; ++i) v[i] = 0;
    double best = 1e9;
    for (double mix = 0; mix < 1.05; mix += 0.1)
    {
        EqSpectrum e; for (size_t i = 0; i < eqPoints; ++i) e[i] = m[i] - at (clean, i) - mix * (at (driven, i) - at (clean, i));
        // Points far off the line lose their say, so a boomy low end is not mistaken for a dark sound.
        double lean = 0, mean = 0, cost = 0; auto off = [&] (size_t i) { return e[i] - mean - lean * std::log2 (eqPointHz ((int) i) / 800); };
        for (int round = 0; round < 15; ++round)
        {
            double s0 = 0, s1 = 0, s2 = 0, y0 = 0, y1 = 0;
            for (size_t i = 0; i < eqPoints; ++i) { const double x = std::log2 (eqPointHz ((int) i) / 800), k = round == 0 ? v[i] : v[i] / (0.5 + std::abs (off (i))); s0 += k; s1 += k * x; s2 += k * x * x; y0 += k * e[i]; y1 += k * e[i] * x; }
            lean = std::min (0.4, std::max (-0.4, (s0 * y1 - s1 * y0) / (s0 * s2 - s1 * s1 + 1e-9))); mean = (y0 - lean * s1) / s0;
        }
        for (size_t i = 0; i < eqPoints; ++i) cost += v[i] * off (i) * off (i);
        if (cost < best) { best = cost; for (size_t i = 0; i < eqPoints; ++i) d[i] = off (i) - (goal == Alone ? 0 : at (goal == WithBand ? band : lead, i)); }
    }
    // Put each movable band where its range is furthest off, then find the gains that together flatten the rest.
    for (size_t b = 1; b < 4; ++b) { double far = 1; for (size_t i = 0; i < eqPoints; ++i) if (const double f = eqPointHz ((int) i); f >= eqBand[b].lo * 1.05 && f <= eqBand[b].hi * 0.95 && std::abs (d[i]) * w[i] > far) { far = std::abs (d[i]) * w[i]; out.freq[b] = (float) std::round (f); } }
    std::array<std::array<double, eqBands + 1>, eqBands> q {}; EqSettings one = out; one.gain.fill (1); EqCurve c; c.set (one, 48000);
    for (size_t i = 0; i < eqPoints; ++i)
    { std::array<double, eqBands> h; for (size_t b = 0; b < eqBands; ++b) h[b] = 20 * std::log10 (magnitude (c.band[b], eqPointHz ((int) i), 48000)); for (size_t a = 0; a < eqBands; ++a) { for (size_t b = 0; b < eqBands; ++b) q[a][b] += w[i] * h[a] * h[b]; q[a][eqBands] -= w[i] * h[a] * d[i]; } }
    for (size_t a = 0; a < eqBands; ++a) q[a][a] += 2.5;   // prefers small moves
    for (size_t a = 0; a < eqBands; ++a) for (size_t b = 0; b < eqBands; ++b) if (b != a) { const double k = q[b][a] / q[a][a]; for (size_t j = a; j <= eqBands; ++j) q[b][j] -= k * q[a][j]; }
    for (size_t a = 0; a < eqBands; ++a)
    { const double g = std::min (a == eqBands - 1 ? 3.0 : 4.0, std::max (-6.0, 0.8 * q[a][eqBands] / q[a][a])); out.gain[a] = std::abs (g) < 0.9 ? 0.0f : (float) (std::round (g * 2) / 2); if (a == 0 && bassAdded) out.gain[a] = 0; if (out.gain[a] == 0) out.freq[a] = eqBand[a].freq; }
    return out;
}

// "What bothers you?": one press moves the right bands a small step.
struct EqFix { const char* name; std::array<float, eqBands> step; const char* why; const char* limit; };
inline const std::array<EqFix, 8> eqFixes { {
    { "Boomy",  { -2, 0, 0, 0, 0 },         "Less Body: takes out low rumble and thump.",                  "Body is as low as helps. Try less BASS on the amp." },
    { "Muddy",  { 0, -2, 0, 0, 0 },         "Less Warmth: clears up the low mids, where chords blur.",     "Warmth is as low as helps. Try less amp GAIN or less reverb." },
    { "Nasal",  { 0, 0, -2, 0, 0 },         "Less Mids: takes out the honk, like a voice through a tube.", "Mids are as low as helps. Try less MID on the amp." },
    { "Harsh",  { 0, 0, 0, -2, 0 },         "Less Bite: softens the edge that hurts when it gets loud.",   "Bite is as low as helps. Try less TREBLE on the amp." },
    { "Fizzy",  { 0, 0, 0, 0, -2 },         "Less Air: calms the buzz on top of distortion.",              "Air is as low as helps. Try less amp GAIN." },
    { "Thin",   { 1.5f, 1.5f, 0, 0, 0 },    "More Body and Warmth: gives the notes weight.",               "Body and Warmth are as high as helps. Try the neck pickup." },
    { "Dull",   { 0, 0, 0, 1, 2 },          "More Air and a little Bite: opens up the top.",               "Air and Bite are as high as helps. Try the bridge pickup or fresh strings." },
    { "Buried", { -1, -1, 1, 1.5f, 0 },     "More Mids and Bite, less Body: steps out of a mix.",          "That is as far as tone helps. Try turning the guitar up." } } };
constexpr float eqFixLimit = 8;
inline bool applyFix (EqSettings& s, const EqFix& f)   // false when nothing could move any more
{
    bool moved = false; s.on = true;
    for (size_t i = 0; i < eqBands; ++i) if (f.step[i] != 0)
    { const float g = s.gain[i], t = f.step[i] < 0 ? std::min (g, std::max (-eqFixLimit, g + f.step[i])) : std::max (g, std::min (eqFixLimit, g + f.step[i])); moved = moved || t != g; s.gain[i] = t; }
    return moved;
}
