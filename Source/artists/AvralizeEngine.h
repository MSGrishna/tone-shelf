// Eight Hours - guitar signal chain. Plain C++17, no JUCE, so it can be tested offline.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace eh
{
constexpr double kPi = 3.14159265358979323846;
inline float dbToLin (float db) { return std::pow (10.0f, db * 0.05f); }

enum AmpType { Glass, Crunch, Modern };
enum CabType { Open212, Tight412, NoCab };
enum WideMode { Double, Chorus };

struct Params
{
    float input = 0, gate = -70; bool humbucker = false;                  // dB, dB
    bool compOn = true;    float squeeze = 0.45f, compLevel = 0;          // 0..1, dB
    bool thumpOn = false;  float pop = 0.5f, scoop = 0.5f;
    bool boostOn = false;  float tight = 0.5f, drive = 0.15f, tone = 0.55f, level = 0.6f;
    int ampType = Glass;   float ampGain = 0.25f, bass = 0.5f, mid = 0.5f, treble = 0.5f, presence = 0.5f, depth = 0.4f;
    int cabType = Open212; float mic = 0.5f;
    bool wideOn = false;   float width = 0.5f, rate = 0.3f; int wideMode = Double;
    bool tapeOn = false;   float wobble = 0.35f, age = 0.4f;
    bool pulseOn = false;  float pulseDepth = 0.8f, pulseLength = 0.5f, pulseBeats = 0.25f;
    bool delayOn = false;  float delayMix = 0.2f, delayRepeat = 0.3f, delayBeats = 0.75f;
    bool revOn = true;     float revMix = 0.15f, revSize = 0.35f, revTone = 0.6f;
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

// Triode-style gain stages, three-band tone and a sagging power stage, voiced three ways.
// Glass: bright, high headroom. Crunch: thick and touch sensitive. Modern: one more stage, trimmed lows, a lot more gain.
class Amp
{
public:
    void prepare (double f)
    {
        fs = f; in.set (35, fs); c2.set (25, fs); pres.set (3600, fs); sagEnv.set (8, fs); bright.set (1600, fs); m0.set (11000, fs); reset();
    }
    void reset()
    {
        for (auto* p : { &in, &c0, &c1, &c2, &m0, &miller, &m2, &pres, &sagEnv, &bright }) p->reset();
        for (auto* b : { &lo, &md, &hi, &res }) b->reset();
        for (auto* t : { &t0, &t1, &t2, &t3 }) t->reset();
    }
    void set (int type, float gain, float bass, float mid, float treble, float presence, float depth)
    {
        struct Voice { double c0, c1, mil, m2; float g0, g1, r1, g2, r2, bias, bright, drive, sag; double lf, mf, hf, lo, mo, res, resMin, resMax; };
        static constexpr Voice voices[3] = {
            { 20, 60, 15000, 16000, 0,    0.16f, 60, 1.0f, 1.4f, 0.12f, 0.45f, 0.85f, 0.35f, 150, 650, 2300, 0, 0.0, 100, 0, 9 },
            { 20, 95, 10000, 11000, 0,    0.9f,  30, 1.3f, 1.8f, 0.25f, 0.2f,  1.3f,  0.7f,  170, 620, 2000, 1.5, 1.5, 105, 0, 10 },
            { 85, 130, 9500, 8500, 3.0f,  1.1f,  26, 3.4f, 2.0f, 0.18f, 0.0f,  1.25f, 0.22f, 150, 560, 2400, 5, -1.0, 88, 3, 13 } };
        const Voice& v = voices[type]; modern = type == Modern;
        c0.set (v.c0, fs); c1.set (v.c1, fs); miller.set (v.mil, fs); m2.set (v.m2, fs);
        g0 = v.g0; g1 = v.g1 * std::pow (v.r1, gain); g2 = v.g2 + v.r2 * gain;
        bias = v.bias; bias0 = std::tanh (bias); brightAmt = v.bright * (1 - gain); drive = v.drive; sagAmt = v.sag;
        makeup = type == Glass ? std::min (3.0f, 1.15f / std::pow (g1 * g2, 0.8f)) : type == Crunch ? 1.2f / std::pow (1.0f + g1 * 0.5f, 0.45f) : 0.85f;
        lo.set (Biquad::LowShelf, v.lf, 0.6, (bass - 0.5) * 20 + v.lo, fs);
        md.set (Biquad::Peak, v.mf, 0.55, (mid - 0.5) * 20 + v.mo, fs);
        hi.set (Biquad::HighShelf, v.hf, 0.6, (treble - 0.5) * 20, fs);
        res.set (Biquad::Peak, v.res, 0.75, v.resMin + depth * v.resMax, fs); presAmt = 1.1f * presence * presence;
    }
    float operator() (float x)
    {
        x = in.hp (x); x += brightAmt * bright.hp (x);
        if (modern) x = m0.lp (t0 (c0.hp (x) * g0));
        x = miller.lp (t1 (x * g1 + bias) - bias0);
        x = m2.lp (t2 (c1.hp (x) * g2 + 0.35f) - 0.336376f) * makeup;
        x = md (hi (lo (c2.hp (x))));
        const float sag = 1.0f / (1.0f + sagAmt * sagEnv.lp (std::abs (x)));
        const float p = res (t3 (x * drive * sag));
        return p + presAmt * pres.hp (p);
    }
private:
    SmoothTanh t0, t1, t2, t3; bool modern = false;
    double fs = 1; float g0 = 1, g1 = 1, g2 = 1, bias = 0, bias0 = 0, makeup = 1, drive = 1, sagAmt = 0, brightAmt = 0, presAmt = 0;
    OnePole in, c0, c1, c2, m0, miller, m2, pres, sagEnv, bright; Biquad lo, hi, md, res;
};

// Speaker and microphone as a chain of resonances. mic: 0 = edge of the cone (dark), 1 = centre (bright).
struct Cab
{
    std::array<Biquad, 9> f; bool off = false;
    void reset() { for (auto& b : f) b.reset(); }
    void set (int type, double mic, double fs)
    {
        using B = Biquad; off = type == NoCab; const double m = mic - 0.5;
        if (type == Open212)
        {
            f[0].set (B::HP, 80, 0.8, 0, fs);          f[1].set (B::Peak, 115, 1.0, 1.5, fs);  f[2].set (B::Peak, 420, 0.8, -2, fs);
            f[3].set (B::Peak, 1150, 1.4, -1, fs);     f[4].set (B::Peak, 2700, 0.9, 1.2 + 3 * m, fs); f[5].set (B::Peak, 3900, 3.5, -2, fs);
            f[6].set (B::Peak, 5300, 1.4, 2.5 + 5 * m, fs); f[7].set (B::HighShelf, 6500, 0.7, 6 * m, fs); f[8].set (B::LP, 8800 * std::pow (1.7, m), 0.75, 0, fs);
        }
        else
        {
            f[0].set (B::HP, 62, 0.9, 0, fs);          f[1].set (B::Peak, 112, 1.2, 2.5, fs);  f[2].set (B::Peak, 390, 0.9, -4, fs);
            f[3].set (B::Peak, 1500, 1.2, 1, fs);      f[4].set (B::Peak, 2500, 1.3, 4 + 4 * m, fs); f[5].set (B::Peak, 3600, 4, -4, fs);
            f[6].set (B::Peak, 4700, 2.2, 3.5 + 6 * m, fs); f[7].set (B::LP, 6300 * std::pow (1.9, m), 0.85, 0, fs); f[8].set (B::LP, 8200 * std::pow (1.6, m), 0.6, 0, fs);
        }
    }
    float operator() (float x) { if (! off) for (auto& b : f) x = b (x); return x; }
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
        fs = sampleRate; const double os = fs * 4; osFs = os;
        od.prepare (os); amp.prepare (os); rev.prepare (fs);
        for (auto& d : dly) d.prepare ((int) (fs * 2.6));
        for (auto& f : dlyLp) f.set (4500, fs);
        for (auto& f : dlyHp) f.set (200, fs);
        wide.prepare ((int) (fs * 0.06)); tape.prepare ((int) (fs * 0.05));
        hbLow.set (Biquad::LowShelf, 260, 0.7, -5, fs); hbHigh.set (Biquad::HighShelf, 2600, 0.7, 4.5, fs);
        dbl1.set (Biquad::Peak, 620, 1.1, -1.5, fs); dbl2.set (Biquad::Peak, 2900, 1.2, 1.5, fs);   // the "second take" sounds slightly different
        smooth = (float) (1 - std::exp (-chunk / (0.02 * fs)));
        reset();
    }

    void reset()
    {
        for (auto* h : { &up1, &up2, &dn1, &dn2 }) h->reset();
        od.reset(); amp.reset(); cab.reset(); rev.reset(); wide.clear(); tape.clear();
        for (auto& d : dly) d.clear();
        for (auto& f : dlyLp) f.reset();
        for (auto& f : dlyHp) f.reset();
        for (auto* b : { &hbLow, &hbHigh, &th1, &th2, &th3, &tightHp, &dbl1, &dbl2 }) b->reset();
        ageLp.reset(); ageLp2.reset(); ageHp.reset();
        env = compEnv = envF = envS = 0; gateG = pGate = pulseG = 1; eL = eR = 0; mono = 0.5f; first = true; inPk = outPk = 0; hold = 0; swap = swap1 = 1;
        lfo = lfo2 = wow = flut = beat = 0; dTime = 0; pos = 0;
    }

    // in: 1 or 2 channels; outL/outR may alias the inputs. outR may be null. ppq < 0: no song position, free-running pulse.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const Params& p, double bpm, double ppq = -1)
    {
        inPk = outPk = 0; bpm = std::max (20.0, bpm); stereoOut = outR != nullptr;
        const float want = (float) (fs * std::min (2.5, 60.0 / bpm * p.delayBeats));
        if (ppq >= 0) beat = ppq;
        beatInc = bpm / 60.0 / fs;
        for (int i = 0; i < n; ++i)
        {
            if (pos == 0) update (p);
            if (++pos == chunk) pos = 0;
            if (dTime == 0) dTime = want;
            dTime += dtC * (want - dTime);
            beat += beatInc;
            float l, r;
            tick (inL[i], inR ? inR[i] : inL[i], inR != nullptr, l, r, p);
            if (outR) { outL[i] = l; outR[i] = r; } else outL[i] = 0.5f * (l + r);
        }
        if (beat > 1e6) beat = std::fmod (beat, 48.0);
        meter = { inPk, outPk };
    }

private:
    static constexpr int chunk = 16;
    enum { sIn, sHb, sComp, sSqz, sCompLvl, sPop, sScoop, sBoost, sTight, sDrive, sTone, sLevel, sGain, sBass, sMid, sTreb, sPres, sDepth, sMic,
           sWide, sRate, sTape, sWob, sAge, sPulse, sLen, sDly, sRep, sRev, sSize, sRTone, sOut, sN };

    void update (const Params& p)
    {
        auto on = [] (bool b, float v = 1.0f) { return b ? v : 0.0f; };
        const float t[sN] = { dbToLin (p.input), on (p.humbucker), on (p.compOn), p.squeeze, dbToLin (p.compLevel), on (p.thumpOn, p.pop), on (p.thumpOn, p.scoop),
            on (p.boostOn), p.tight, p.drive, p.tone, p.level, p.ampGain, p.bass, p.mid, p.treble, p.presence, p.depth, p.mic,
            on (p.wideOn && stereoOut, p.width), p.rate, on (p.tapeOn), p.wobble, p.age, on (p.pulseOn, p.pulseDepth), p.pulseLength,
            on (p.delayOn, p.delayMix), p.delayRepeat, on (p.revOn, p.revMix), p.revSize, p.revTone, dbToLin (p.output) };
        bool moved = first;
        for (int i = 0; i < sN; ++i)
            if (s[i] != t[i])
            {
                moved = true;
                s[i] = first || std::abs (t[i] - s[i]) < 1e-5f ? t[i] : s[i] + smooth * (t[i] - s[i]);
            }
        // Switching a circuit fades out, swaps and fades back in, so it never clicks.
        want = p.ampType != ampT || p.cabType != cabT || p.wideMode != wMode ? 0.0f : 1.0f;
        if (first || (want == 0 && swap < 0.002f))
        {
            ampT = p.ampType; cabT = p.cabType; wMode = p.wideMode; want = 1; moved = true;
            od.reset(); amp.reset(); cab.reset(); wide.clear();
        }
        // The Modern amp amplifies noise far more, so the gate opens a little later and shuts much faster there.
        const bool mod = ampT == Modern;
        gateLin = dbToLin (p.gate + (mod ? 8.0f : 0.0f)); holdN = (int) (fs * (mod ? 0.016 : 0.045)); gClose = coefMs (mod ? 9.0f : 60.0f);
        first = false;
        if (! moved) return;
        od.set (s[sDrive], s[sTone]); tightHp.set (Biquad::HP, 45 * std::pow (8.0, (double) s[sTight]), 0.65, 0, osFs);
        amp.set (ampT, s[sGain], s[sBass], s[sMid], s[sTreb], s[sPres], s[sDepth]); cab.set (cabT, s[sMic], fs); rev.set (s[sSize], s[sRTone]);
        th1.set (Biquad::Peak, 105, 0.8, 4 * s[sScoop], fs); th2.set (Biquad::Peak, 520, 0.6, -7 * s[sScoop], fs); th3.set (Biquad::HighShelf, 2600, 0.7, 5 * s[sScoop], fs);
        ageLp.set (14000 * std::pow (0.12, (double) s[sAge]), fs); ageLp2.set (16000 * std::pow (0.16, (double) s[sAge]), fs); ageHp.set (30 * std::pow (9.0, (double) s[sAge]), fs);
        boostLevel = 0.15f + 3.2f * s[sLevel] * s[sLevel];
        attC = coefMs (4); relC = coefMs (110); gOpen = coefMs (0.5f); envRel = coefMs (12); monoC = coefMs (200);
        fAtt = coefMs (0.4f); fRel = coefMs (30); sAtt = coefMs (22); swC = coefMs (3); dtC = coefMs (120); plC = coefMs (1.5f);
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

        // gate: listens to the clean guitar, acts before and after the amp
        const float ax = std::abs (x);
        env += (ax > env ? 0.5f : envRel) * (ax - env);
        if (env > gateLin) hold = holdN; else if (hold > 0 && env < gateLin * 0.6f) --hold;
        const bool open = hold > 0 || p.gate <= -89.5f;
        gateG += (open ? gOpen : gClose) * ((open ? 1.0f : 0.0f) - gateG);
        x *= gateG;

        x += s[sHb] * (hbHigh (hbLow (x)) - x);

        { // compressor
            const float a = std::abs (x);
            compEnv += (a > compEnv ? attC : relC) * (a - compEnv);
            const float thr = 0.12f * std::pow (0.08f, s[sSqz]);
            const float over = compEnv / thr;
            const float g = std::pow (1.0f + over * over, -0.5f * 0.75f) * std::pow (0.12f / thr, 0.55f) * 1.35f * s[sCompLvl];
            x *= 1.0f + s[sComp] * (g - 1.0f);
        }
        x = th3 (th2 (th1 (x)));
        { // pop: lift the first few milliseconds of each note
            const float a = std::abs (x);
            envF += (a > envF ? fAtt : fRel) * (a - envF); envS += (envF > envS ? sAtt : fRel) * (envF - envS);
            const float k = envF > 1e-5f ? std::max (0.0f, (envF - envS) / envF) : 0.0f;
            x *= 1.0f + 1.8f * s[sPop] * k * k;
        }

        // non-linear stages at 4x
        float a[2], b[4], c[2];
        up1.up (x, a[0], a[1]); up2.up (a[0], b[0], b[1]); up2.up (a[1], b[2], b[3]);
        for (float& q : b)
        {
            float v = q * 3.0f;                                      // full scale = 3 V at the guitar jack
            if (s[sBoost] > 0) v += s[sBoost] * (od (tightHp (v)) * boostLevel - v);
            q = amp (v);
        }
        c[0] = dn2.down (b[0], b[1]); c[1] = dn2.down (b[2], b[3]);
        x = cab (dn1.down (c[0], c[1])) * (ampT == Glass ? 0.45f : ampT == Crunch ? 0.28f : 0.2f);

        pGate += (open ? gOpen : gClose) * ((open ? 1.0f : 0.0f) - pGate);
        if (ampT == Modern) x *= pGate;
        swap1 += swC * (want - swap1); swap += swC * (swap1 - swap);
        x *= swap;

        // worn tape: slow pitch drift, faded highs and lows, soft saturation
        tape.push (x);
        if (s[sTape] > 0)
        {
            wow += 0.55 / fs; if (wow >= 1) wow -= 1;
            flut += 5.3 / fs; if (flut >= 1) flut -= 1;
            const double w = s[sWob] * s[sWob];
            const double d = 1.0 + w * (4.2 * (1 + std::sin (2 * kPi * wow)) * 0.9 + 0.5 * std::sin (2 * kPi * wow * 3) + 0.07 * std::sin (2 * kPi * flut) + 0.6);
            float y = tape.read ((float) (d * fs * 0.001));
            y = ageHp.hp (ageLp2.lp (ageLp.lp (y)));
            const float g = 1 + 3 * s[sAge]; y = std::tanh (y * g) / g * (1 + 0.7f * s[sAge]);
            x += s[sTape] * (y - x);
        }
        // pulse: chops the sound in time with the song
        {
            const double ph = beat / p.pulseBeats, fr = ph - std::floor (ph);
            pulseG += plC * ((fr < 0.15 + 0.75 * s[sLen] ? 1.0f : 1.0f - s[sPulse]) - pulseG);
            x *= pulseG;
        }

        // width: a drifting second take on the right, or a two-voice chorus
        float yL = x, yR = x;
        const double rt = 0.05 + 2.2 * s[sRate] * s[sRate];
        lfo += rt / fs; if (lfo >= 1) lfo -= 1;
        lfo2 += rt * 0.618 / fs; if (lfo2 >= 1) lfo2 -= 1;
        wide.push (x);
        if (s[sWide] > 0)
        {
            const float k = (float) fs * 0.001f, w = s[sWide], m = (float) std::sin (2 * kPi * lfo);
            if (wMode == Double)
            {
                const float m2 = (float) std::sin (2 * kPi * lfo2), dev = 0.5f / (float) (1 + rt);
                yR = (1 - w) * x + w * 1.04f * dbl2 (dbl1 (wide.read ((17.0f + dev * (1.6f * m + 1.1f * m2)) * k)));
            }
            else
            {
                const float dv = (float) (1.3 / (1 + rt));
                const float cL = wide.read ((7.0f + dv * m) * k), cR = wide.read ((10.5f - dv * m) * k);
                yL = (1 - 0.3f * w) * x + 0.8f * w * cL; yR = (1 - 0.3f * w) * x + 0.8f * w * cR;
            }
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

    double fs = 48000, osFs = 192000, lfo = 0, lfo2 = 0, wow = 0, flut = 0, beat = 0, beatInc = 0; float s[sN] {}; bool first = true, stereoOut = true; int pos = 0;
    HalfBand up1 { 0.04 }, up2 { 0.2 }, dn1 { 0.04 }, dn2 { 0.2 };
    Screamer od; Amp amp; Cab cab; Reverb rev;
    std::array<DelayLine, 2> dly; std::array<OnePole, 2> dlyLp, dlyHp; DelayLine wide, tape; OnePole ageLp, ageLp2, ageHp;
    Biquad hbLow, hbHigh, th1, th2, th3, tightHp, dbl1, dbl2;
    float smooth = 1, env = 0, compEnv = 0, envF = 0, envS = 0, gateG = 1, pGate = 1, pulseG = 1, gateLin = 0, eL = 0, eR = 0, mono = 0.5f, inPk = 0, outPk = 0, swap = 1, swap1 = 1, want = 1, dTime = 0;
    float boostLevel = 1, attC = 1, relC = 1, gOpen = 1, gClose = 1, envRel = 1, monoC = 1, fAtt = 1, fRel = 1, sAtt = 1, swC = 1, dtC = 0, plC = 1;
    int hold = 0, holdN = 0, ampT = 0, cabT = 0, wMode = 0;
};
} // namespace eh
