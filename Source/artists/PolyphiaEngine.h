// Forty One - guitar signal chain. Plain C++17, no JUCE, so it can be tested offline.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace fo
{
constexpr double kPi = 3.14159265358979323846;
inline float dbToLin (float db) { return std::pow (10.0f, db * 0.05f); }

enum DriveType { Overdrive, Distortion, Fuzz };
enum AmpType { Boutique, Orange };
enum VoiceSet { OctaveUp, FifthOctave, OctavesBoth, FourthOctave };

struct Params
{
    float input = 0, gate = -80; bool humbucker = false;              // dB, dB
    bool compOn = true;    float squeeze = 0.5f, compLevel = 0;       // 0..1, dB
    bool twangOn = true;   float quack = 0.5f, snap = 0.4f;
    bool voiceOn = false;  float voiceMix = 0.4f, vowel = 0.4f; int voiceSet = OctaveUp;
    bool driveOn = false;  float drive = 0.35f, tone = 0.55f, level = 0.5f; int driveType = Overdrive;
    int ampType = Boutique; float ampGain = 0.25f, bass = 0.5f, mid = 0.52f, treble = 0.52f, sparkle = 0.5f;
    bool wideOn = false;   float width = 0.4f, rate = 0.3f;
    bool delayOn = false;  float delayMix = 0.2f, delayRepeat = 0.3f, delayBeats = 0.75f;
    bool revOn = true;     float revMix = 0.16f, revSize = 0.35f, revTone = 0.65f;
    float output = 0;
};

struct OnePole            // lowpass; hp() returns the complement
{
    float a = 1, z = 0;
    void set (double fc, double fs) { a = (float) (1.0 - std::exp (-2.0 * kPi * std::min (fc, fs * 0.45) / fs)); }
    float lp (float x) { z += a * (x - z); return z; }
    float hp (float x) { return x - lp (x); }
    void reset() { z = 0; }
};

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    enum Type { LP, HP, Peak, LowShelf, HighShelf };
    void set (Type t, double f, double q, double db, double fs)
    {
        const double w = 2 * kPi * std::min (f, fs * 0.45) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        const double A = std::pow (10.0, db / 40), s = 2 * std::sqrt (A) * al;
        double a0 = 1;
        switch (t)
        {
            case LP:   b0 = b2 = (1 - c) / 2; b1 = 1 - c;    a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
            case HP:   b0 = b2 = (1 + c) / 2; b1 = -(1 + c); a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
            case Peak: b0 = 1 + al * A; b1 = a1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a2 = 1 - al / A; break;
            case LowShelf:
                b0 = A * ((A + 1) - (A - 1) * c + s); b1 = 2 * A * ((A - 1) - (A + 1) * c); b2 = A * ((A + 1) - (A - 1) * c - s);
                a0 = (A + 1) + (A - 1) * c + s; a1 = -2 * ((A - 1) + (A + 1) * c); a2 = (A + 1) + (A - 1) * c - s; break;
            case HighShelf:
                b0 = A * ((A + 1) + (A - 1) * c + s); b1 = -2 * A * ((A - 1) + (A + 1) * c); b2 = A * ((A + 1) + (A - 1) * c - s);
                a0 = (A + 1) - (A - 1) * c + s; a1 = 2 * ((A - 1) - (A + 1) * c); a2 = (A + 1) - (A - 1) * c - s; break;
        }
        b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;
    }
    float operator() (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    void reset() { z1 = z2 = 0; }
};

// 2x polyphase IIR half-band (elliptic design, minimum-phase style: no latency to report)
class HalfBand
{
public:
    static constexpr int N = 8;
    explicit HalfBand (double transition)
    {
        double k = std::tan ((1 - transition * 2) * kPi / 4); k *= k;
        const double kk = std::pow (1 - k * k, 0.25), e = 0.5 * (1 - kk) / (1 + kk), e4 = e * e * e * e;
        const double q = e * (1 + e4 * (2 + e4 * (15 + 150 * e4)));
        const int order = N * 2 + 1;
        for (int n = 0; n < N; ++n)
        {
            const double c = n + 1;
            double num = 0, den = 0.5;
            for (int i = 0; i < 12; ++i) num += std::pow (q, i * (i + 1.0)) * std::sin ((2 * i + 1) * c * kPi / order) * (i % 2 ? -1 : 1);
            for (int i = 1; i < 12; ++i) den += std::pow (q, (double) i * i) * std::cos (2 * i * c * kPi / order) * (i % 2 ? -1 : 1);
            const double ww = num * std::pow (q, 0.25) / den, w2 = ww * ww;
            const double x = std::sqrt ((1 - w2 * k) * (1 - w2 / k)) / (1 + w2);
            coef[(size_t) n] = (float) ((1 - x) / (1 + x));
        }
    }
    void reset() { x1.fill (0); y1.fill (0); }
    void up (float in, float& o0, float& o1) { o0 = path (in, 0); o1 = path (in, 1); }
    float down (float i0, float i1) { return 0.5f * (path (i1, 0) + path (i0, 1)); }
private:
    float path (float s, int start)
    {
        for (int i = start; i < N; i += 2)
        {
            const auto n = (size_t) i;
            const float y = (s - y1[n]) * coef[n] + x1[n];
            x1[n] = s; y1[n] = y; s = y;
        }
        return s;
    }
    std::array<float, N> coef {}, x1 {}, y1 {};
};

struct DelayLine
{
    std::vector<float> d; int w = 0;
    void prepare (int n) { d.assign ((size_t) std::max (4, n), 0.0f); w = 0; }
    void clear() { std::fill (d.begin(), d.end(), 0.0f); }
    void push (float x) { d[(size_t) w] = x; if (++w == (int) d.size()) w = 0; }
    float read (float delay) const     // delay >= 1, in samples behind the next write
    {
        const int n = (int) d.size();
        delay = std::min (std::max (delay, 1.0f), (float) n - 2.0f);
        const int i = (int) delay; const float f = delay - (float) i;
        int a = w - i; if (a < 0) a += n;
        int b = a - 1; if (b < 0) b += n;
        return d[(size_t) a] + f * (d[(size_t) b] - d[(size_t) a]);
    }
};

// tanh with first-order antiderivative anti-aliasing
struct SmoothTanh
{
    double x1 = 0, f1 = 0;
    static double logCosh (double x) { x = std::abs (x); return x + std::log1p (std::exp (-2 * x)) - 0.69314718055994531; }
    float operator() (float in)
    {
        const double x = in, f = logCosh (x), d = x - x1;
        const double y = std::abs (d) > 1e-4 ? (f - f1) / d : std::tanh (0.5 * (x + x1));
        x1 = x; f1 = f; return (float) y;
    }
    void reset() { x1 = f1 = 0; }
};

// Tube Screamer clipping stage: op-amp with antiparallel diodes in the feedback loop, solved per sample.
class Screamer
{
public:
    void prepare (double fs) { T = 1.0 / fs; hp.set (720, fs); toneLp.set (723, fs); dc.set (15, fs); reset(); }
    void reset() { v = 0; hp.reset(); toneLp.reset(); dc.reset(); }
    void set (float drive, float tone) { R = 51e3 + 500e3 * std::pow ((double) drive, 1.6); hi = 0.06f + 1.1f * tone * tone; }
    float operator() (float x)         // volts in, volts out
    {
        constexpr double C = 51e-12, Is = 2.52e-9, Vt = 0.0453;
        const double i = hp.hp (x) / 4700.0, g = C / T + 1 / R, rhs = i + C / T * v;
        double u = std::abs (rhs / g) < 0.3 ? rhs / g : std::copysign (Vt * std::asinh (std::abs (rhs) / (2 * Is)), rhs);
        for (int n = 0; n < 8; ++n)
        {
            const double ep = std::exp (u / Vt), em = 1 / ep;
            const double d = (g * u + Is * (ep - em) - rhs) / (g + Is / Vt * (ep + em));
            u -= std::min (std::max (d, -0.1), 0.1);
            if (std::abs (d) < 1e-6) break;
        }
        v = u;
        const float y = dc.hp (x + (float) u), lo = toneLp.lp (y);
        return lo + hi * (y - lo);
    }
private:
    double T = 1, R = 1e5, v = 0; float hi = 1; OnePole hp, toneLp, dc;
};

// Hard op-amp clipping into a pair of diodes, followed by a dark-to-open filter.
class HardClip
{
public:
    void prepare (double f) { fs = f; hp.set (105, fs); reset(); }
    void reset() { hp.reset(); slew.reset(); lp.reset(); sat.reset(); }
    void set (float drive, float tone)
    {
        g = 6.0f * std::pow (90.0f, drive); slew.set (14000.0 * std::pow (0.35, (double) drive), fs);
        lp.set (900.0 * std::pow (11.0, (double) tone), fs);
    }
    float operator() (float x) { return lp.lp (0.75f * sat (slew.lp (hp.hp (x)) * g)); }
private:
    double fs = 1; float g = 1; OnePole hp, slew, lp; SmoothTanh sat;
};

// Two cascaded clipping stages with a scooped tone control.
class FuzzBox
{
public:
    void prepare (double f) { fs = f; in.set (70, fs); c.set (45, fs); l1.set (4200, fs); lo.set (420, fs); hi.set (1150, fs); reset(); }
    void reset() { for (auto* p : { &in, &c, &l1, &lo, &hi }) p->reset(); a.reset(); b.reset(); }
    void set (float drive, float t) { g = 4.0f * std::pow (50.0f, drive); tone = t; }
    float operator() (float x)
    {
        const float y = 0.8f * b (5.0f * c.hp (l1.lp (a (in.hp (x) * g + 0.2f))));
        return 1.5f * ((1 - tone) * lo.lp (y) + tone * hi.hp (y));
    }
private:
    double fs = 1; float g = 1, tone = 0.5f; OnePole in, c, l1, lo, hi; SmoothTanh a, b;
};

// Two triode stages, three-band tone and a sagging power stage, voiced two ways:
// Boutique = glassy, high headroom, bright at low gain. Orange = thick, much more gain.
class Amp
{
public:
    void prepare (double f)
    {
        fs = f; in.set (40, fs); c2.set (25, fs); pres.set (4200, fs); sagEnv.set (6, fs); bright.set (1600, fs); reset();
    }
    void reset() { for (auto* p : { &in, &c1, &c2, &miller, &pres, &sagEnv, &bright }) p->reset(); lo.reset(); hi.reset(); md.reset(); t1.reset(); t2.reset(); t3.reset(); }
    void set (int type, float gain, float bass, float mid, float treble)
    {
        const bool b = type == Boutique;
        c1.set (b ? 60 : 80, fs); miller.set (b ? 15000 : 8500, fs);
        g1 = b ? 0.16f * std::pow (60.0f, gain) : 1.6f * std::pow (40.0f, gain);
        bias = b ? 0.12f : 0.25f; bias0 = std::tanh (bias);
        g2 = b ? 1.0f + 1.4f * gain : 1.6f + 2.8f * gain;
        brightAmt = b ? 0.5f * (1 - gain) : 0.0f;
        makeup = b ? 1.15f / std::pow (g1 * g2, 0.8f) : 1.1f / std::pow (1.0f + gain * 3.0f, 0.8f);
        if (b) makeup = std::min (makeup, 3.0f);
        drive = b ? 0.9f : 1.6f; sagAmt = b ? 0.35f : 0.9f;
        lo.set (Biquad::LowShelf, b ? 150 : 180, 0.6, (bass - 0.5) * 22, fs);
        md.set (Biquad::Peak, b ? 700 : 600, 0.6, (mid - 0.5) * 20 + (b ? 0 : 2), fs);
        hi.set (Biquad::HighShelf, b ? 2300 : 1900, 0.6, (treble - 0.5) * 22, fs);
    }
    float operator() (float x)
    {
        x = in.hp (x); x += brightAmt * bright.hp (x);
        x = miller.lp (t1 (x * g1 + bias) - bias0);
        x = (t2 (c1.hp (x) * g2 + 0.35f) - 0.336376f) * makeup;
        x = md (hi (lo (c2.hp (x))));
        const float sag = 1.0f / (1.0f + sagAmt * sagEnv.lp (std::abs (x)));
        const float p = t3 (x * drive * sag);
        return p + 0.25f * pres.hp (p);
    }
private:
    SmoothTanh t1, t2, t3;
    double fs = 1; float g1 = 1, g2 = 1, bias = 0, bias0 = 0, makeup = 1, drive = 1, sagAmt = 0, brightAmt = 0;
    OnePole in, c1, c2, miller, pres, sagEnv, bright; Biquad lo, hi, md;
};

// Pitch shifter that reads a delay line faster or slower, and jumps back to a matching spot in the waveform.
class Shifter
{
public:
    void prepare (double f, double grainSeconds = 0.045)     // shorter grains lag less but track low notes less smoothly
    {
        fs = f; d.prepare ((int) (fs * 0.16)); grain = (int) (fs * grainSeconds); xf = (int) (fs * 0.009); base = (float) (fs * 0.002);
        range = (int) (fs * 0.0135); reset();
    }
    void reset() { d.clear(); cur = old = start(); age = 0; fade = 0; }
    void set (double semis) { ratio = (float) std::pow (2.0, semis / 12); }
    float operator() (float x)
    {
        d.push (x);
        const float step = 1 - ratio;
        cur += step;
        float y = d.read (cur);
        if (fade > 0) { old += step; const float g = (float) fade / (float) xf; y += g * (d.read (old) - y); --fade; }
        if (++age >= grain) { old = cur; cur = match (old); age = 0; fade = xf; }
        return y;
    }
private:
    float start() const { return base + std::max (0.0f, (ratio - 1) * (float) (grain + xf)); }
    float match (float ref) const
    {
        const float s0 = start(); float best = -2, at = s0; const int hop = std::max (1, (int) (fs / 12000));
        std::array<float, 96> r; double er = 1e-9;
        for (size_t k = 0; k < r.size(); ++k) { r[k] = d.read (ref + (float) ((int) k * hop)); er += r[k] * r[k]; }
        for (int c = 0; c < range; c += std::max (1, hop / 2))
        {
            double num = 0, e = 1e-9;
            for (size_t k = 0; k < r.size(); ++k) { const float v = d.read (s0 + (float) (c + (int) k * hop)); num += v * r[k]; e += v * v; }
            const float q = (float) (num / std::sqrt (e * er));
            if (q > best + 0.002f) { best = q; at = s0 + (float) c; }
        }
        return at;
    }
    double fs = 1; DelayLine d; float ratio = 1, cur = 1, old = 1, base = 1; int grain = 1, xf = 1, range = 1, age = 0, fade = 0;
};

// Three vocal resonances that morph from "oo" through "ah" to "ee".
struct Vowel
{
    std::array<Biquad, 3> f;
    void reset() { for (auto& b : f) b.reset(); }
    void set (float v, double fs)
    {
        static constexpr double t[3][3] = { { 320, 800, 2300 }, { 750, 1200, 2600 }, { 300, 2250, 3000 } };
        const int i = v < 0.5f ? 0 : 1; const double m = v * 2 - i;
        for (int k = 0; k < 3; ++k) f[(size_t) k].set (Biquad::Peak, t[i][k] * std::pow (t[i + 1][k] / t[i][k], m), 3.5, k == 0 ? 11 : 13, fs);
    }
    float operator() (float x) { return 0.4f * f[2] (f[1] (f[0] (x))); }
};

class Reverb                                      // 8-line feedback delay network, stereo out
{
public:
    void prepare (double f)
    {
        fs = f;
        for (size_t i = 0; i < 8; ++i) { line[i].prepare ((int) (fs * 0.16)); damp[i].reset(); cut[i].reset(); cut[i].set (110, fs); }
        for (size_t i = 0; i < 4; ++i) ap[i].prepare ((int) (fs * apMs[i] * 0.001) + 4);
        pre.prepare ((int) (fs * 0.06)); ph = 0;
    }
    void reset() { for (auto& l : line) l.clear(); for (auto& l : ap) l.clear(); pre.clear(); for (auto& d : damp) d.reset(); for (auto& c : cut) c.reset(); }
    void set (float size, float tone)
    {
        const double rt = 0.35 * std::pow (14.0, (double) size), scale = 0.45 + 0.55 * size;
        preS = (float) (fs * (0.004 + 0.028 * size));
        for (size_t i = 0; i < 8; ++i)
        {
            const double ms = lineMs[i] * scale;
            len[i] = (float) (fs * ms * 0.001);
            fb[i] = (float) std::pow (10.0, -3.0 * ms * 0.001 / rt);
            damp[i].set (1400.0 * std::pow (8.0, (double) tone), fs);
        }
        norm = (float) (0.62 * std::sqrt (0.9 / (0.35 + rt * 0.55)));
    }
    void operator() (float x, float& l, float& r)
    {
        const float p = pre.read (preS); pre.push (x); x = p;
        for (size_t i = 0; i < 4; ++i)
        {
            const float d = ap[i].read ((float) (fs * apMs[i] * 0.001));
            const float w = x - 0.62f * d; ap[i].push (w); x = d + 0.62f * w;
        }
        ph += 0.6 / fs; if (ph >= 1) ph -= 1;
        const float m = (float) (std::sin (2 * kPi * ph) * fs * 0.00025);
        std::array<float, 8> v; float sum = 0;
        for (size_t i = 0; i < 8; ++i)
        {
            v[i] = cut[i].hp (damp[i].lp (line[i].read (len[i] + (i % 2 ? m : -m)))) * fb[i];
            sum += v[i];
        }
        l = norm * (v[0] - v[2] + v[4] - v[6]); r = norm * (v[1] - v[3] + v[5] - v[7]);
        for (size_t i = 0; i < 8; ++i) line[i].push (v[(i + 1) % 8] - 0.25f * sum + ((i & 2) ? -x : x) * 0.5f);
    }
private:
    static constexpr double lineMs[8] = { 41.3, 47.9, 56.3, 64.1, 73.7, 83.9, 97.1, 109.7 };
    static constexpr double apMs[4] = { 3.1, 4.7, 7.9, 11.3 };
    double fs = 1, ph = 0; float preS = 1, norm = 1;
    std::array<DelayLine, 8> line; std::array<DelayLine, 4> ap; DelayLine pre;
    std::array<OnePole, 8> damp, cut; std::array<float, 8> len {}, fb {};
};

class Engine
{
public:
    std::array<float, 2> meter { 0, 0 };          // input / output block peaks

    void prepare (double sampleRate)
    {
        fs = sampleRate; const double os = fs * 4;
        od.prepare (os); hc.prepare (os); fz.prepare (os); amp.prepare (os); rev.prepare (fs);
        for (auto& v : shift) v.prepare (fs);
        for (auto& d : dly) d.prepare ((int) (fs * 2.6));
        for (auto& f : dlyLp) f.set (4800, fs);
        for (auto& f : dlyHp) f.set (180, fs);
        chorus.prepare ((int) (fs * 0.05));
        hbLow.set (Biquad::LowShelf, 260, 0.7, -5, fs); hbHigh.set (Biquad::HighShelf, 2600, 0.7, 4.5, fs);
        // Boutique: open-backed cab with extended top. Orange: closed-back cab with a stronger low end and earlier roll-off.
        cab[0][0].set (Biquad::HP, 85, 0.8, 0, fs);       cab[1][0].set (Biquad::HP, 75, 1.0, 0, fs);
        cab[0][1].set (Biquad::Peak, 120, 1.0, 1.5, fs);  cab[1][1].set (Biquad::Peak, 115, 1.0, 4.5, fs);
        cab[0][2].set (Biquad::Peak, 430, 0.8, -0.5, fs); cab[1][2].set (Biquad::Peak, 420, 0.8, -3, fs);
        cab[0][3].set (Biquad::Peak, 2800, 0.9, 2.5, fs);   cab[1][3].set (Biquad::Peak, 2500, 1.1, 5, fs);
        cab[0][4].set (Biquad::Peak, 5400, 1.2, 2.5, fs); cab[1][4].set (Biquad::LP, 5000, 0.9, 0, fs);
        cab[0][5].set (Biquad::LP, 8500, 0.75, 0, fs);    cab[1][5].set (Biquad::LP, 5800, 0.6, 0, fs);
        smooth = (float) (1 - std::exp (-chunk / (0.02 * fs)));
        reset();
    }

    void reset()
    {
        for (auto* h : { &up1, &up2, &dn1, &dn2 }) h->reset();
        od.reset(); hc.reset(); fz.reset(); amp.reset(); rev.reset(); chorus.clear();
        for (auto& v : shift) v.reset();
        for (auto& v : vow) v.reset();
        for (auto& d : dly) d.clear();
        for (auto& f : dlyLp) f.reset();
        for (auto& f : dlyHp) f.reset();
        for (auto& c : cab) for (auto& b : c) b.reset();
        for (auto* b : { &hbLow, &hbHigh, &quack1, &quack2, &quack3, &spark }) b->reset();
        env = compEnv = envF = envS = 0; gateG = 1; eL = eR = 0; mono = 0.5f; first = true; inPk = outPk = 0; hold = 0; swap = swap1 = 1; lfo = 0; dTime = 0;
    }

    // in: 1 or 2 channels; outL/outR may alias the inputs. outR may be null.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const Params& p, double bpm)
    {
        inPk = outPk = 0;
        const float want = (float) (fs * std::min (2.5, 60.0 / std::max (20.0, bpm) * p.delayBeats));
        for (int i = 0; i < n; ++i)
        {
            if (pos == 0) update (p);
            if (++pos == chunk) pos = 0;
            if (dTime == 0) dTime = want;
            dTime += dtC * (want - dTime);
            float l, r;
            tick (inL[i], inR ? inR[i] : inL[i], inR != nullptr, l, r, p);
            if (outR) { outL[i] = l; outR[i] = r; } else outL[i] = 0.5f * (l + r);
        }
        meter = { inPk, outPk };
    }

private:
    static constexpr int chunk = 16;
    enum { sIn, sHb, sComp, sSqz, sCompLvl, sQuack, sSnap, sVoice, sVowel, sDrvOn, sDrive, sTone, sLevel, sGain, sBass, sMid, sTreb, sSpark,
           sWide, sRate, sDly, sRep, sRev, sSize, sRTone, sOut, sN };

    void update (const Params& p)
    {
        auto on = [] (bool b, float v = 1.0f) { return b ? v : 0.0f; };
        const float t[sN] = { dbToLin (p.input), on (p.humbucker), on (p.compOn), p.squeeze, dbToLin (p.compLevel), on (p.twangOn, p.quack), on (p.twangOn, p.snap),
            on (p.voiceOn, p.voiceMix), p.vowel, on (p.driveOn), p.drive, p.tone, p.level, p.ampGain, p.bass, p.mid, p.treble, p.sparkle,
            on (p.wideOn, p.width), p.rate, on (p.delayOn, p.delayMix), p.delayRepeat, on (p.revOn, p.revMix), p.revSize, p.revTone, dbToLin (p.output) };
        bool moved = first;
        for (int i = 0; i < sN; ++i)
            if (s[i] != t[i])
            {
                moved = true;
                s[i] = first || std::abs (t[i] - s[i]) < 1e-5f ? t[i] : s[i] + smooth * (t[i] - s[i]);
            }
        gateLin = dbToLin (p.gate);
        // Switching a circuit fades out, swaps and fades back in, so it never clicks.
        want = p.driveType != drv || p.ampType != ampT || p.voiceSet != vset ? 0.0f : 1.0f;
        if (first || (want == 0 && swap < 0.002f))
        {
            drv = p.driveType; ampT = p.ampType; vset = p.voiceSet; want = 1; moved = true;
            od.reset(); hc.reset(); fz.reset(); amp.reset(); for (auto& c : cab) for (auto& b : c) b.reset();
            static constexpr double st[4][2] = { { 12.05, 11.94 }, { 7.0, 12.0 }, { -12.0, 12.0 }, { 5.0, 12.0 } };
            for (size_t i = 0; i < 2; ++i) { shift[i].set (st[vset][i]); shift[i].reset(); }
        }
        first = false;
        if (! moved) return;
        od.set (s[sDrive], s[sTone]); hc.set (s[sDrive], s[sTone]); fz.set (s[sDrive], s[sTone]);
        amp.set (ampT, s[sGain], s[sBass], s[sMid], s[sTreb]); rev.set (s[sSize], s[sRTone]);
        for (auto& v : vow) v.set (s[sVowel], fs);
        // Two single coils together: less body and low mid, a bump where the pick attack sits
        quack1.set (Biquad::LowShelf, 200, 0.7, -2.5 * s[sQuack], fs); quack2.set (Biquad::Peak, 620, 0.9, -5 * s[sQuack], fs); quack3.set (Biquad::Peak, 3100, 0.8, 5 * s[sQuack], fs);
        spark.set (Biquad::HighShelf, 3200, 0.7, 14 * (s[sSpark] - 0.35), fs);
        drvLevel = 0.1f + 1.9f * s[sLevel] * s[sLevel];
        attC = coefMs (3); relC = coefMs (120); gOpen = coefMs (1.0f); gClose = coefMs (60); envRel = coefMs (25); monoC = coefMs (200);
        fAtt = coefMs (0.4f); fRel = coefMs (30); sAtt = coefMs (22); swC = coefMs (3); dtC = coefMs (120);
    }
    float coefMs (float ms) const { return (float) (1 - std::exp (-1000.0 / (ms * fs))); }

    void tick (float l, float r, bool stereo, float& oL, float& oR, const Params& p)
    {
        if (! std::isfinite (l)) l = 0;
        if (! std::isfinite (r)) r = 0;
        // A guitar plugged into one side of a stereo pair keeps its full level.
        float x = l;
        if (stereo)
        {
            eL += monoC * (l * l - eL); eR += monoC * (r * r - eR);
            const float hiE = std::max (eL, eR), loE = std::min (eL, eR);
            mono += monoC * ((loE < hiE * 1e-4f ? 1.0f : 0.5f) - mono);
            x = (l + r) * mono;
        }
        x *= s[sIn];
        inPk = std::max (inPk, std::abs (x));
        x = std::min (std::max (x, -8.0f), 8.0f);

        // gate
        const float ax = std::abs (x);
        env += (ax > env ? 0.5f : envRel) * (ax - env);
        if (env > gateLin) hold = (int) (fs * 0.04); else if (hold > 0 && env < gateLin * 0.6f) --hold;
        const bool open = hold > 0 || p.gate <= -89.5f;
        gateG += (open ? gOpen : gClose) * ((open ? 1.0f : 0.0f) - gateG);
        x *= gateG;

        x += s[sHb] * (hbHigh (hbLow (x)) - x);
        x = quack3 (quack2 (quack1 (x)));

        { // compressor
            const float a = std::abs (x);
            compEnv += (a > compEnv ? attC : relC) * (a - compEnv);
            const float thr = 0.12f * std::pow (0.08f, s[sSqz]);
            const float over = compEnv / thr;
            const float g = std::pow (1.0f + over * over, -0.5f * 0.75f) * std::pow (0.12f / thr, 0.55f) * 1.35f * s[sCompLvl];
            x *= 1.0f + s[sComp] * (g - 1.0f);
        }
        { // snap: lift the first few milliseconds of each note
            const float a = std::abs (x);
            envF += (a > envF ? fAtt : fRel) * (a - envF); envS += (envF > envS ? sAtt : fRel) * (envF - envS);
            const float k = envF > 1e-5f ? std::max (0.0f, (envF - envS) / envF) : 0.0f;
            x *= 1.0f + 1.6f * s[sSnap] * k * k;
        }

        float vL = 0, vR = 0;
        if (s[sVoice] > 0) { vL = vow[0] (shift[0] (x)); vR = vow[1] (shift[1] (x)); }

        // non-linear stages at 4x
        float a[2], b[4], c[2];
        up1.up (x, a[0], a[1]); up2.up (a[0], b[0], b[1]); up2.up (a[1], b[2], b[3]);
        for (float& q : b)
        {
            float v = q * 3.0f;                                      // full scale = 3 V at the guitar jack
            if (s[sDrvOn] > 0)
            {
                const float w = drv == Overdrive ? od (v) : drv == Distortion ? 0.8f * hc (v) : 0.7f * fz (v);
                v += s[sDrvOn] * (w * drvLevel - v);
            }
            q = amp (v);
        }
        c[0] = dn2.down (b[0], b[1]); c[1] = dn2.down (b[2], b[3]);
        x = dn1.down (c[0], c[1]);
        for (auto& q : cab[(size_t) ampT]) x = q (x);
        x = (ampT == Boutique ? 0.45f : 0.2f) * spark (x);

        swap1 += swC * (want - swap1); swap += swC * (swap1 - swap);
        x *= swap;
        const float vm = 0.9f * s[sVoice] * swap;
        float yL = x + vm * (vL + 0.25f * vR), yR = x + vm * (vR + 0.25f * vL);

        // widener: two slowly drifting short copies, opposite sides
        lfo += (0.08 + 2.4 * s[sRate] * s[sRate]) / fs; if (lfo >= 1) lfo -= 1;
        chorus.push (x);
        if (s[sWide] > 0)
        {
            const float m = (float) std::sin (2 * kPi * lfo), k = (float) fs * 0.001f, w = 0.75f * s[sWide];
            const float cL = chorus.read ((9.0f + 1.4f * m) * k), cR = chorus.read ((13.5f - 1.4f * m) * k);
            yL = (1 - 0.3f * s[sWide]) * yL + w * cL; yR = (1 - 0.3f * s[sWide]) * yR + w * cR;
        }

        // ping-pong delay
        const float dL = dly[0].read (dTime), dR = dly[1].read (dTime), rep = 0.85f * s[sRep];
        dly[0].push (dlyHp[0].hp (dlyLp[0].lp (0.5f * (yL + yR) + rep * dR)));
        dly[1].push (dlyHp[1].hp (dlyLp[1].lp (dL)));
        yL += s[sDly] * dL; yR += s[sDly] * dR;

        float rl, rr; rev (0.5f * (yL + yR), rl, rr);
        const float mix = s[sRev], dry = 1.0f - 0.45f * mix * mix;
        oL = limit ((dry * yL + mix * 1.25f * rl) * s[sOut]); oR = limit ((dry * yR + mix * 1.25f * rr) * s[sOut]);
        outPk = std::max (outPk, std::max (std::abs (oL), std::abs (oR)));
    }
    static float limit (float x)                                     // transparent below 0.8, never above 1
    {
        const float a = std::abs (x);
        return a <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x);
    }

    double fs = 48000, lfo = 0; float s[sN] {}; bool first = true; int pos = 0;
    HalfBand up1 { 0.04 }, up2 { 0.2 }, dn1 { 0.04 }, dn2 { 0.2 };
    Screamer od; HardClip hc; FuzzBox fz; Amp amp; Reverb rev; std::array<Shifter, 2> shift; std::array<Vowel, 2> vow;
    std::array<DelayLine, 2> dly; std::array<OnePole, 2> dlyLp, dlyHp; DelayLine chorus;
    Biquad hbLow, hbHigh, quack1, quack2, quack3, spark; std::array<std::array<Biquad, 6>, 2> cab;
    float smooth = 1, env = 0, compEnv = 0, envF = 0, envS = 0, gateG = 1, gateLin = 0, eL = 0, eR = 0, mono = 0.5f, inPk = 0, outPk = 0, swap = 1, swap1 = 1, want = 1, dTime = 0;
    float drvLevel = 1, attC = 1, relC = 1, gOpen = 1, gClose = 1, envRel = 1, monoC = 1, fAtt = 1, fRel = 1, sAtt = 1, swC = 1, dtC = 0;
    int hold = 0, drv = 0, ampT = 0, vset = 0;
};
} // namespace fo
