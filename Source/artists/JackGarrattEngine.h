// Fifteen Days - guitar signal chain. Plain C++17, no JUCE, so it can be tested offline.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace fd
{
constexpr double kPi = 3.14159265358979323846;
inline float dbToLin (float db) { return std::pow (10.0f, db * 0.05f); }

struct Params
{
    float input = 0, gate = -80; bool humbucker = false;             // dB, dB
    bool compOn = false;  float compAmount = 0.5f, compLevel = 0;     // 0..1, dB
    bool slapOn = false;  float slapTime = 22, slapMix = 0.35f;       // ms, 0..1
    bool octOn = false;   float octSub = 0.6f, octDry = 0.8f;
    bool driveOn = true;  float drive = 0.2f, tone = 0.8f, level = 0.6f;
    bool boostOn = false; float boostGain = 0.4f, boostFilter = 0.6f, boostLevel = 0.5f;
    float blend = 0, ampGain = 0.35f, bass = 0.5f, treble = 0.5f;     // blend: 0 = DI, 1 = amp
    bool pumpOn = false;  float pumpDepth = 0.6f, pumpDrift = 0, pumpBeats = 1;
    bool revOn = true;    float revMix = 0.25f, revSize = 0.4f, revTone = 0.5f;
    float output = 0;
};

struct Transport { double bpm = 120, ppq = 0; bool playing = false; };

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

// Moog-style drive: soft OTA-ish saturation into a slightly resonant 4-pole lowpass.
class FilterDrive
{
public:
    void prepare (double f) { fs = f; reset(); }
    void reset() { for (auto& s : z) s = 0; sat.reset(); dc.reset(); dc.set (20, fs); }
    void set (float drive, float filter)
    {
        gain = 2.0f * std::pow (60.0f, drive);
        g = (float) (1 - std::exp (-2 * kPi * 350.0 * std::pow (26.0, (double) filter) / fs));
    }
    float operator() (float x)
    {
        float s = dc.hp (sat (x * gain + 0.15f)) - 0.9f * z[3];
        for (auto& p : z) { p += g * (std::tanh (s) - p); s = p; }
        return 1.5f * z[3];
    }
private:
    double fs = 1; float gain = 1, g = 1; std::array<float, 4> z {}; OnePole dc; SmoothTanh sat;
};

// Two-knob (bass / treble) British valve amp: two asymmetric triode stages, tone, sagging power stage.
class Amp
{
public:
    void prepare (double f) { fs = f; in.set (40, fs); c1.set (90, fs); c2.set (25, fs); miller.set (9000, fs); pres.set (4200, fs); sagEnv.set (6, fs); reset(); }
    void reset() { for (auto* p : { &in, &c1, &c2, &miller, &pres, &sagEnv }) p->reset(); lo.reset(); hi.reset(); mid.reset(); t1.reset(); t2.reset(); t3.reset(); }
    void set (float gain, float bass, float treble)
    {
        g1 = 1.5f * std::pow (22.0f, gain); g2 = 1.4f + 2.2f * gain;
        makeup = 1.5f / std::pow (1.0f + gain * 3.0f, 0.8f);
        lo.set (Biquad::LowShelf, 180, 0.6, (bass - 0.5) * 22, fs);
        hi.set (Biquad::HighShelf, 1900, 0.6, (treble - 0.5) * 22, fs);
        mid.set (Biquad::Peak, 650, 0.7, 2.0, fs);
    }
    float operator() (float x)
    {
        x = miller.lp (t1 (in.hp (x) * g1 + 0.25f) - 0.244919f);
        x = (t2 (c1.hp (x) * g2 + 0.35f) - 0.336376f) * makeup;
        x = mid (hi (lo (c2.hp (x))));
        const float sag = 1.0f / (1.0f + 0.9f * sagEnv.lp (std::abs (x)));
        const float p = t3 (x * 1.6f * sag);
        return p + 0.25f * pres.hp (p);
    }
private:
    SmoothTanh t1, t2, t3;
    double fs = 1; float g1 = 1, g2 = 1, makeup = 1;
    OnePole in, c1, c2, miller, pres, sagEnv; Biquad lo, hi, mid;
};

// Monophonic octave-down: a flip-flop driven by the filtered note inverts the signal every other cycle.
class Octaver
{
public:
    void prepare (double f)
    {
        fs = f; a.set (Biquad::LP, 260, 0.7, 0, fs); b.set (Biquad::LP, 260, 0.7, 0, fs);
        h.set (Biquad::HP, 65, 0.7, 0, fs); o1.set (Biquad::LP, 320, 0.7, 0, fs); o2.set (Biquad::LP, 420, 0.7, 0, fs);
        rel = (float) std::exp (-1 / (0.03 * fs)); ec = (float) (1 - std::exp (-1 / (0.02 * fs))); reset();
    }
    void reset() { for (auto* q : { &a, &b, &h, &o1, &o2 }) q->reset(); pk = nk = ex = et = 0; armed = false; flip = 1; sm = 1; }
    float operator() (float x)
    {
        const float t = b (a (h (x)));
        pk = std::max (t, pk * rel); nk = std::max (-t, nk * rel);
        if (t < -0.6f * nk && nk > 1e-5f) armed = true;
        if (armed && t > 0.6f * pk && pk > 1e-5f) { armed = false; flip = -flip; }
        sm += 0.08f * (flip - sm);
        // the tracking filter weakens high notes, so bring the sub back to the level of the note that was played
        ex += ec * (x * x - ex); et += ec * (t * t - et);
        const float make = std::min (40.0f, std::sqrt ((ex + 1e-12f) / (et + 1e-10f)));
        return 1.7f * o2 (o1 (t * sm * make));
    }
private:
    double fs = 1; Biquad a, b, h, o1, o2; float pk = 0, nk = 0, rel = 0, ex = 0, et = 0, ec = 0, flip = 1, sm = 1; bool armed = false;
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
        ts.prepare (os); mf.prepare (os); amp.prepare (os); oct.prepare (fs); rev.prepare (fs);
        slap.prepare ((int) (fs * 0.16)); slapLp.set (3800, fs); slapHp.set (90, fs);
        hbLow.set (Biquad::LowShelf, 260, 0.7, -5, fs); hbHigh.set (Biquad::HighShelf, 2600, 0.7, 4.5, fs);
        // DI voice: clean desk/interface input, "in the box"
        di[0].set (Biquad::HP, 75, 0.7, 0, fs); di[1].set (Biquad::Peak, 480, 0.8, -2.5, fs);
        di[2].set (Biquad::Peak, 2600, 0.8, 1.5, fs); di[3].set (Biquad::LP, 9500, 0.6, 0, fs);
        // 2x12 cabinet (first six) followed by a dynamic vocal mic (last three)
        cab[0].set (Biquad::HP, 78, 1.0, 0, fs);      cab[1].set (Biquad::Peak, 125, 1.1, 3, fs);
        cab[2].set (Biquad::Peak, 420, 0.8, -3, fs);  cab[3].set (Biquad::Peak, 2500, 1.1, 5, fs);
        cab[4].set (Biquad::LP, 5000, 0.9, 0, fs);    cab[5].set (Biquad::LP, 5600, 0.6, 0, fs);
        cab[6].set (Biquad::HP, 55, 0.6, 0, fs);      cab[7].set (Biquad::Peak, 5200, 1.0, 2.5, fs);
        cab[8].set (Biquad::Peak, 950, 1.2, -1, fs);
        smooth = (float) (1 - std::exp (-chunk / (0.02 * fs)));
        reset();
    }

    void reset()
    {
        for (auto* h : { &up1, &up2, &dn1, &dn2, &dn3, &dn4 }) h->reset();
        ts.reset(); mf.reset(); amp.reset(); oct.reset(); rev.reset(); slap.clear(); slapLp.reset(); slapHp.reset();
        hbLow.reset(); hbHigh.reset(); for (auto& b : di) b.reset(); for (auto& b : cab) b.reset();
        env = compEnv = 0; gateG = 1; pumpG = 1; eL = eR = 0; mono = 0.5f; first = true; freePpq = 0; lastBeat = -1; offs = 0; inPk = outPk = 0; hold = 0;
    }

    // in: 1 or 2 channels; outL/outR may alias the inputs. outR may be null.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const Params& p, const Transport& tr)
    {
        inPk = outPk = 0;
        double ppq = tr.playing ? tr.ppq : freePpq;
        const double inc = tr.bpm / 60.0 / fs;
        for (int i = 0; i < n; i += chunk)
        {
            const int m = std::min (chunk, n - i);
            update (p);
            for (int j = i; j < i + m; ++j, ppq += inc)
            {
                float l, r;
                tick (inL[j], inR ? inR[j] : inL[j], inR != nullptr, l, r, p, ppq, tr.bpm);
                if (outR) { outL[j] = l; outR[j] = r; } else outL[j] = 0.5f * (l + r);
            }
        }
        freePpq = ppq;
        meter = { inPk, outPk };
    }

private:
    static constexpr int chunk = 16;
    enum { sIn, sHb, sComp, sCompAmt, sCompLvl, sSlap, sSlapT, sSlapMix, sOct, sSub, sDry, sTs, sDrive, sTone, sLevel,
           sMf, sMfG, sMfF, sMfL, sBlend, sGain, sBass, sTreb, sPump, sRev, sSize, sRTone, sOut, sN };

    void update (const Params& p)
    {
        auto on = [] (bool b) { return b ? 1.0f : 0.0f; };
        const float t[sN] = { dbToLin (p.input), on (p.humbucker), on (p.compOn), p.compAmount, dbToLin (p.compLevel), on (p.slapOn), p.slapTime, p.slapMix,
            on (p.octOn), p.octSub, p.octDry, on (p.driveOn), p.drive, p.tone, p.level, on (p.boostOn), p.boostGain, p.boostFilter, p.boostLevel,
            p.blend, p.ampGain, p.bass, p.treble, p.pumpOn ? p.pumpDepth : 0.0f, p.revOn ? p.revMix : 0.0f, p.revSize, p.revTone, dbToLin (p.output) };
        bool moved = first;
        for (int i = 0; i < sN; ++i)
            if (s[i] != t[i])
            {
                moved = true;
                s[i] = first || std::abs (t[i] - s[i]) < 1e-5f ? t[i] : s[i] + smooth * (t[i] - s[i]);
            }
        first = false;
        gateLin = dbToLin (p.gate);
        if (! moved) return;
        ts.set (s[sDrive], s[sTone]); mf.set (s[sMfG], s[sMfF]); amp.set (s[sGain], s[sBass], s[sTreb]); rev.set (s[sSize], s[sRTone]);
        tsLevel = 0.1f + 1.9f * s[sLevel] * s[sLevel];
        mfLevel = 2.0f * s[sMfL] * s[sMfL];
        diW = std::cos (s[sBlend] * (float) kPi * 0.5f); ampW = std::sin (s[sBlend] * (float) kPi * 0.5f);
        attC = coefMs (4); relC = coefMs (140); gOpen = coefMs (1.5f); gClose = coefMs (90); envRel = coefMs (25); monoC = coefMs (200); pumpC = coefMs (4);
    }
    float coefMs (float ms) const { return (float) (1 - std::exp (-1000.0 / (ms * fs))); }

    void tick (float l, float r, bool stereo, float& oL, float& oR, const Params& p, double ppq, double)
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

        // gate
        const float ax = std::abs (x);
        env += (ax > env ? 0.5f : envRel) * (ax - env);
        if (env > gateLin) hold = (int) (fs * 0.05); else if (hold > 0 && env < gateLin * 0.6f) --hold;
        const bool open = hold > 0 || p.gate <= -89.5f;
        gateG += (open ? gOpen : gClose) * ((open ? 1.0f : 0.0f) - gateG);
        x *= gateG;

        x += s[sHb] * (hbHigh (hbLow (x)) - x);

        { // short slapback with softened top (Hum Debugger behaviour as he describes it)
            const float w = slapHp.hp (slapLp.lp (slap.read (s[sSlapT] * 0.001f * (float) fs)));
            slap.push (x);
            x += s[sSlap] * s[sSlapMix] * (1.1f * w - 0.25f * x);
        }
        { // compressor
            const float a = std::abs (x);
            compEnv += (a > compEnv ? attC : relC) * (a - compEnv);
            const float thr = 0.12f * std::pow (0.08f, s[sCompAmt]);
            const float over = compEnv / thr;
            const float g = std::pow (1.0f + over * over, -0.5f * 0.75f) * std::pow (0.12f / thr, 0.55f) * 1.35f * s[sCompLvl];
            x *= 1.0f + s[sComp] * (g - 1.0f);
        }
        { const float sub = oct (x); x += s[sOct] * (s[sDry] * x + 1.6f * s[sSub] * sub - x); }

        // non-linear stages at 4x
        float a[2], b[4], c[2], d[4], e[2];
        up1.up (x, a[0], a[1]); up2.up (a[0], b[0], b[1]); up2.up (a[1], b[2], b[3]);
        for (int k = 0; k < 4; ++k)
        {
            float v = b[k] * 3.0f;                                   // full scale = 3 V at the guitar jack
            v += s[sTs] * (ts (v) * tsLevel - v);
            v += s[sMf] * (mf (v) * mfLevel - v);
            b[k] = 0.62f * std::tanh (v * 0.85f);                    // DI: channel input softly rounding peaks
            d[k] = amp (v);
        }
        c[0] = dn2.down (b[0], b[1]); c[1] = dn2.down (b[2], b[3]); float yD = dn1.down (c[0], c[1]);
        e[0] = dn4.down (d[0], d[1]); e[1] = dn4.down (d[2], d[3]); float yA = dn3.down (e[0], e[1]);
        for (auto& q : di) yD = q (yD);
        for (auto& q : cab) yA = q (yA);
        x = 1.5f * diW * yD + 0.2f * ampW * yA;

        float rl, rr; rev (x, rl, rr);
        const float mix = s[sRev], dry = 1.0f - 0.45f * mix * mix;
        oL = dry * x + mix * 1.25f * rl; oR = dry * x + mix * 1.25f * rr;

        // tempo-synced ducking; drift pushes each duck off the grid
        const double beat = ppq / p.pumpBeats, idx = std::floor (beat);
        if (idx != lastBeat) { lastBeat = idx; rng = rng * 1664525u + 1013904223u; offs = (float) (rng >> 8) / 16777216.0f * 0.3f * p.pumpDrift; }
        const float ph = std::max (0.0f, (float) (beat - idx) - offs) / (1.0f - offs);
        const float rec = std::min (1.0f, ph / 0.75f), shape = rec * rec * (3 - 2 * rec);
        pumpG += pumpC * ((1.0f - s[sPump] * (1.0f - shape)) - pumpG);
        const float g = pumpG * s[sOut];
        oL = limit (oL * g); oR = limit (oR * g);
        outPk = std::max (outPk, std::max (std::abs (oL), std::abs (oR)));
    }
    static float limit (float x)                                     // transparent below 0.8, never above 1
    {
        const float a = std::abs (x);
        return a <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x);
    }

    double fs = 48000, freePpq = 0, lastBeat = -1; float s[sN] {}; bool first = true;
    HalfBand up1 { 0.04 }, up2 { 0.2 }, dn1 { 0.04 }, dn2 { 0.2 }, dn3 { 0.04 }, dn4 { 0.2 };
    Screamer ts; FilterDrive mf; Amp amp; Octaver oct; Reverb rev; DelayLine slap; OnePole slapLp, slapHp;
    Biquad hbLow, hbHigh; std::array<Biquad, 4> di; std::array<Biquad, 9> cab;
    float smooth = 1, env = 0, compEnv = 0, gateG = 1, gateLin = 0, pumpG = 1, eL = 0, eR = 0, mono = 0.5f, offs = 0, inPk = 0, outPk = 0;
    float tsLevel = 1, mfLevel = 1, diW = 1, ampW = 0, attC = 1, relC = 1, gOpen = 1, gClose = 1, envRel = 1, monoC = 1, pumpC = 1;
    int hold = 0; std::uint32_t rng = 1;
};
} // namespace fd
