// VOX AC30 - modelled stage by stage in volts, from the JMI circuit: ECC83 input stage, Normal and Top Boost channels,
// long-tailed pair with the Cut control, four cathode-biased EL84 without negative feedback, open 2x12. Plain C++17, no JUCE.
#pragma once
#include "JackGarrattEngine.h"   // shared building blocks: filters, half-bands, delay line, anti-aliased tanh

namespace vx
{
using fd::kPi; using fd::dbToLin; using fd::OnePole; using fd::Biquad; using fd::HalfBand; using fd::DelayLine; using fd::SmoothTanh;

// The defaults are the first sound in presets.json: projects saved before this amp existed open it with them.
struct Params
{
    float input = 0, gate = -70; bool humbucker = false;
    bool boostOn = false; float boost = 0.5f; int range = 0;                       // 0 treble, 1 mid, 2 full
    int channel = 1; float normal = 0.4f, top = 0.22f, treble = 0.55f, bass = 0.45f, cut = 0.35f, master = 0.6f;   // 0 normal, 1 top boost, 2 both
    bool tremOn = false; float speed = 5, depth = 0.6f; int tremMode = 0;          // Hz; 0 tremolo, 1 vibrato
    int speaker = 0; float mic = 0.5f;                                             // 0 Alnico Blue, 1 Greenback, 2 off
    bool echoOn = false; float echoMix = 0.3f, echoRepeat = 0.3f, echoBeats = 0.75f;
    bool revOn = true; float revLevel = 0.22f, revTone = 0.5f;
    float output = -1.9f;
};

struct Triode      // volts in, volts out; gain falls off at the headroom, unevenly for the two halves of the wave
{
    SmoothTanh t; float h = 1, b = 0, off = 0, g = 1;
    void set (float gain, float headroom, float bias) { h = 1 / headroom; b = bias; off = std::tanh (b); g = gain * headroom / (1 - off * off); }
    float operator() (float x) { return g * (t (x * h + b) - off); }
};

// Passive treble/bass network, solved as a circuit: 56 pF, 22 nF, 22 nF, 100k slope, two 1M pots, 10k to ground.
class ToneStack
{
public:
    void prepare (double fs) { for (size_t i = 0; i < 3; ++i) gc[i] = 2 * cap[i] * fs; reset(); }
    void reset() { q.fill (0); }
    void set (double treble, double bass)
    {
        t = treble;
        const double ga = 1 / 1e6, gs = 1 / 100e3, gb = 1 / (200 + 1e6 * bass * bass * bass), gm = 1 / 10e3;      // log taper on bass
        // nodes: 0 treble pot top, 1 slope resistor, 2 treble pot bottom, 3 top of the 10k
        double m[4][8] = { { gc[0] + ga, 0, -ga, 0, 1, 0, 0, 0 }, { 0, gs + gc[1] + gc[2], -gc[1], -gc[2], 0, 1, 0, 0 },
                           { -ga, -gc[1], ga + gc[1] + gb, -gb, 0, 0, 1, 0 }, { 0, -gc[2], -gb, gb + gc[2] + gm, 0, 0, 0, 1 } };
        for (int i = 0; i < 4; ++i)
        {
            const double d = 1 / m[i][i]; for (auto& x : m[i]) x *= d;
            for (int r = 0; r < 4; ++r) if (r != i) { const double f = m[r][i]; for (int c = 0; c < 8; ++c) m[r][c] -= f * m[i][c]; }
        }
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 4; ++c) inv[r][c] = m[r][c + 4];
    }
    float operator() (float in)
    {
        const double x = in, j[4] = { gc[0] * x - q[0], x / 100e3 + q[1] + q[2], -q[1], -q[2] }; double v[4];
        for (int r = 0; r < 4; ++r) v[r] = inv[r][0] * j[0] + inv[r][1] * j[1] + inv[r][2] * j[2] + inv[r][3] * j[3];
        q[0] = 2 * gc[0] * (x - v[0]) - q[0]; q[1] = 2 * gc[1] * (v[1] - v[2]) - q[1]; q[2] = 2 * gc[2] * (v[1] - v[3]) - q[2];
        return (float) (v[2] + t * (v[0] - v[2]));
    }
private:
    static constexpr double cap[3] = { 56e-12, 22e-9, 22e-9 };
    double inv[4][4] {}, t = 0.5; std::array<double, 3> gc {}, q {};
};

// Push-pull EL84s. They share a cathode resistor, so hard playing raises the bias and the amp squeezes and blooms.
class PowerStage
{
public:
    void prepare (double fs) { avg.set (6, fs); sag.set (4, fs); reset(); }
    void reset() { avg.reset(); sag.reset(); out.reset(); avg.z = 2 * idle; }
    float operator() (float g)
    {
        const float vk = 10 + 0.3f * std::max (0.0f, avg.z - 2 * idle);
        const float a = current (g - vk), b = current (-g - vk); avg.lp (a + b);
        const float y = (a - b) / 62; sag.lp (std::abs (y));
        return out (1.15f * y / (1 + 0.25f * sag.z));
    }
private:
    static float soft (float x) { return x > 12 ? x : std::log1p (std::exp (x)); }
    static float current (float v)
    {
        v -= 0.9f * soft (v / 1.2f) * 1.2f;                 // the grid conducts above 0 V and holds the signal down
        const float u = 1.5f * soft ((v + 17) / 1.5f); return u * std::sqrt (u);
    }
    static constexpr float idle = 18.6f; OnePole avg, sag; SmoothTanh out;
};

class Spring       // two springs: a chirping chain of all-pass filters inside a feedback loop
{
public:
    void prepare (double f)
    {
        fs = f; k = std::max (1, (int) std::lround (fs / 8600)); for (size_t s = 0; s < 2; ++s) { line[s].prepare ((int) (fs * 0.06)); mem[s].assign ((size_t) (sections * k), 0.0f); }
        in.set (Biquad::HP, 160, 0.7, 0, fs); for (auto& c : cut) c.set (90, fs); reset();
    }
    void reset() { pos = 0; for (size_t s = 0; s < 2; ++s) { line[s].clear(); std::fill (mem[s].begin(), mem[s].end(), 0.0f); damp[s].reset(); cut[s].reset(); } in.reset(); }
    void set (float tone) { for (auto& d : damp) d.set (1300 * std::pow (5.0, (double) tone), fs); }
    void operator() (float x, float& l, float& r)
    {
        x = in (x); float o[2];
        for (size_t s = 0; s < 2; ++s)
        {
            const float back = cut[s].hp (damp[s].lp (line[s].read ((float) (fs * (s ? 0.0413 : 0.0337)))));
            float y = x - 0.74f * back; float* m = mem[s].data() + pos;
            for (int i = 0; i < sections; ++i, m += k) { const float w = y - 0.62f * *m; y = 0.62f * w + *m; *m = w; }
            line[s].push (y); o[s] = back;
        }
        if (++pos == k) pos = 0;
        l = o[0] + 0.45f * o[1]; r = o[1] + 0.45f * o[0];
    }
private:
    static constexpr int sections = 56; double fs = 1; int k = 1, pos = 0; Biquad in;
    std::array<DelayLine, 2> line; std::array<std::vector<float>, 2> mem; std::array<OnePole, 2> damp, cut;
};

class Engine
{
public:
    std::array<float, 2> meter { 0, 0 };

    void prepare (double sampleRate)
    {
        fs = sampleRate; const double os = fs * 4;
        v1.set (55, 1.4f, 0.18f); v2.set (30, 2.7f, 0.25f); pi.set (25, 2.4f, 0.06f); ge.set (1, 3.5f, 0.35f);
        c1.set (140, os); miller.set (14000, os); cP.set (12, os); gDc.set (20, os); stack.prepare (os); power.prepare (os); osRate = os;
        hbLow.set (Biquad::LowShelf, 260, 0.7, -5, fs); hbHigh.set (Biquad::HighShelf, 2600, 0.7, 4.5, fs);
        // Without feedback the amp follows the speaker's impedance: a bump at its resonance and a rise at the top.
        load[0].set (Biquad::HP, 45, 0.7, 0, fs); load[1].set (Biquad::Peak, 82, 1.2, 2, fs); load[2].set (Biquad::HighShelf, 2600, 0.6, 2.5, fs);
        auto& b = cab[0]; b[0].set (Biquad::HP, 82, 0.9, 0, fs); b[1].set (Biquad::Peak, 430, 0.8, -1, fs); b[2].set (Biquad::Peak, 1100, 1.5, 0.5, fs);
        b[3].set (Biquad::Peak, 2300, 1.3, 3.5, fs); b[4].set (Biquad::Peak, 3900, 2, 2.5, fs); b[5].set (Biquad::LP, 5600, 0.9, 0, fs); b[6].set (Biquad::LP, 7200, 0.7, 0, fs);
        auto& g = cab[1]; g[0].set (Biquad::HP, 78, 0.9, 0, fs); g[1].set (Biquad::Peak, 130, 1, 2, fs); g[2].set (Biquad::Peak, 420, 0.9, -1, fs);
        g[3].set (Biquad::Peak, 1500, 1, 1.5, fs); g[4].set (Biquad::Peak, 2700, 1.4, 3, fs); g[5].set (Biquad::LP, 4700, 0.8, 0, fs); g[6].set (Biquad::LP, 5600, 0.7, 0, fs);
        vib.prepare ((int) (fs * 0.02)); echo.prepare ((int) (fs * 2.6)); echoLp.set (2900, fs); echoHp.set (140, fs); spring.prepare (fs);
        smooth = (float) (1 - std::exp (-chunk / (0.02 * fs)));
        gOpen = coef (1.5f); gClose = coef (90); envRel = coef (25); monoC = coef (200); reset();
    }

    void reset()
    {
        for (auto* h : { &up1, &up2, &dn1, &dn2 }) h->reset();
        for (auto* t : { &v1, &v2, &pi, &ge }) t->t.reset();
        for (auto* o : { &c1, &miller, &cP, &gDc, &rangeHp, &bright, &cutLp, &echoLp, &echoHp }) o->reset();
        for (auto* q : { &hbLow, &hbHigh, &micEq }) q->reset(); for (auto& q : load) q.reset(); for (auto& c : cab) for (auto& q : c) q.reset();
        stack.reset(); power.reset(); vib.clear(); echo.clear(); spring.reset();
        env = eL = eR = 0; gateG = 1; mono = 0.5f; hold = 0; lfo = 0; first = true;
    }

    // in: 1 or 2 channels; outL/outR may alias the inputs. outR may be null.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const Params& p, double bpm)
    {
        meter = { 0, 0 };
        for (int i = 0; i < n; i += chunk)
        {
            const int m = std::min (chunk, n - i); update (p, bpm);
            for (int j = i; j < i + m; ++j)
            {
                float l, r; tick (inL[j], inR ? inR[j] : inL[j], inR != nullptr, l, r, p);
                if (outR) { outL[j] = l; outR[j] = r; } else outL[j] = 0.5f * (l + r);
            }
        }
    }

private:
    static constexpr int chunk = 16;
    enum { sIn, sHb, sBoost, sBGain, sRange, sNorm, sTop, sNVol, sTVol, sTreble, sBass, sCut, sMaster, sTrem, sVib, sSpeed, sBlue, sGreen, sDirect, sMic, sEcho, sRepeat, sTime, sRev, sRTone, sOut, sN };
    float coef (float ms) const { return (float) (1 - std::exp (-1000.0 / (ms * fs))); }
    static float taper (float x) { return (std::pow (50.0f, x) - 1) / 49; }        // audio pot

    void update (const Params& p, double bpm)
    {
        auto on = [] (bool b) { return b ? 1.0f : 0.0f; };
        const float t[sN] = { dbToLin (p.input), on (p.humbucker), on (p.boostOn), p.boost, p.range == 0 ? std::log (2300.0f) : p.range == 1 ? std::log (700.0f) : std::log (70.0f),
            on (p.channel != 1), on (p.channel != 0), p.normal, p.top, p.treble, p.bass, p.cut, p.master,
            p.tremOn && p.tremMode == 0 ? p.depth : 0.0f, p.tremOn && p.tremMode == 1 ? p.depth : 0.0f, p.speed, on (p.speaker == 0), on (p.speaker == 1), on (p.speaker == 2), p.mic,
            p.echoOn ? p.echoMix : 0.0f, p.echoRepeat, (float) std::min (2.5, p.echoBeats * 60 / std::max (20.0, bpm)), p.revOn ? p.revLevel : 0.0f, p.revTone, dbToLin (p.output) };
        bool moved = first;
        for (int i = 0; i < sN; ++i) if (s[i] != t[i]) { moved = true; s[i] = first || std::abs (t[i] - s[i]) < 1e-5f ? t[i] : s[i] + smooth * (t[i] - s[i]); }
        first = false; gateLin = dbToLin (p.gate);
        if (! moved) return;
        rangeHp.set (std::exp (s[sRange]), osRate); boostG = 1.5f * std::pow (16.0f, s[sBGain]);
        nVol = taper (s[sNVol]); tVol = taper (s[sTVol]);
        const double r = std::max (1e3, 500e3 * tVol * (1.0 - tVol)); bright.set (1 / (2 * kPi * r * 100e-12), osRate);     // 100 pF across the volume pot
        stack.set (s[sTreble], s[sBass]);
        const double rp = 250e3 * std::pow (1.0 - s[sCut], 2.2); cutHi = (float) (rp / (rp + 130e3)); cutLp.set (1 / (2 * kPi * (rp + 130e3) * 4.7e-9), osRate);   // 250k and 4.7 nF between the phase inverter's plates
        master = taper (s[sMaster]);
        micEq.set (Biquad::HighShelf, 2300, 0.6, (s[sMic] - 0.5) * 14, fs); spring.set (s[sRTone]);
    }

    float amp (float v)
    {
        v += s[sBoost] * (gDc.hp (ge (rangeHp.hp (v) * boostG)) - v);              // germanium treble booster
        v = miller.lp (v1 (v));
        const float n = nVol * v, c = c1.hp (v), t = stack (v2 (tVol * c + (1 - tVol) * bright.hp (c) * barelyOpen()));
        float x = 0.6f * (s[sNorm] * n + s[sTop] * t) * tremG;
        x = pi (cP.hp (x));
        const float lo = cutLp.lp (x); x = lo + cutHi * (x - lo);
        return power (x * master);
    }
    float barelyOpen() const { return std::min (1.0f, s[sTVol] * 20); }                // silent at zero despite the bright cap

    void tick (float l, float r, bool stereo, float& oL, float& oR, const Params& p)
    {
        if (! std::isfinite (l)) l = 0;
        if (! std::isfinite (r)) r = 0;
        float x = l;
        if (stereo)        // a guitar plugged into one side of a stereo pair keeps its full level
        {
            eL += monoC * (l * l - eL); eR += monoC * (r * r - eR); const float hi = std::max (eL, eR), lo = std::min (eL, eR);
            mono += monoC * ((lo < hi * 1e-4f ? 1.0f : 0.5f) - mono); x = (l + r) * mono;
        }
        x *= s[sIn]; const float ax = std::abs (x); meter[0] = std::max (meter[0], ax);
        env += (ax > env ? 0.5f : envRel) * (ax - env);
        if (env > gateLin) hold = (int) (fs * 0.05); else if (hold > 0 && env < gateLin * 0.6f) --hold;
        const bool open = hold > 0 || p.gate <= -89.5f; gateG += (open ? gOpen : gClose) * ((open ? 1.0f : 0.0f) - gateG); x *= gateG;
        x += s[sHb] * (hbHigh (hbLow (x)) - x);

        lfo += s[sSpeed] / fs; if (lfo >= 1) lfo -= 1;
        const float w = (float) std::sin (2 * kPi * lfo); tremG = 1 - s[sTrem] * (0.5f + 0.5f * w);
        vib.push (x); const float von = std::min (1.0f, s[sVib] * 20);             // no delay at all while it is off
        if (von > 0) x += von * (vib.read ((float) (fs * (0.002 + 0.0009 * s[sVib] * w * 5 / std::max (2.0f, s[sSpeed])))) - x);

        float a[2], b[4]; up1.up (x * 3.0f, a[0], a[1]); up2.up (a[0], b[0], b[1]); up2.up (a[1], b[2], b[3]);      // full scale = 3 V at the jack
        for (auto& v : b) v = amp (v);
        a[0] = dn2.down (b[0], b[1]); a[1] = dn2.down (b[2], b[3]); x = dn1.down (a[0], a[1]);
        for (auto& q : load) x = q (x);
        float blue = x, green = x; for (auto& q : cab[0]) blue = q (blue); for (auto& q : cab[1]) green = q (green);
        x = 0.35f * (micEq (s[sBlue] * blue + s[sGreen] * green) + s[sDirect] * 0.8f * x);

        const float e = echoHp.hp (echoLp.lp (echo.read (std::max (1.0f, s[sTime] * (float) fs)))); echo.push (std::tanh (x + 0.85f * s[sRepeat] * e));
        x += s[sEcho] * e;
        float rl, rr; spring (x, rl, rr); const float g = s[sOut], wet = 1.6f * s[sRev] * s[sRev] + 0.15f * s[sRev];
        oL = limit ((x + wet * rl) * g); oR = limit ((x + wet * rr) * g);
        meter[1] = std::max (meter[1], std::max (std::abs (oL), std::abs (oR)));
    }
    static float limit (float x) { const float a = std::abs (x); return a <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x); }

    double fs = 48000, osRate = 192000, lfo = 0; float s[sN] {}; bool first = true;
    HalfBand up1 { 0.04 }, up2 { 0.2 }, dn1 { 0.04 }, dn2 { 0.2 };
    Triode v1, v2, pi, ge; ToneStack stack; PowerStage power; Spring spring; DelayLine vib, echo;
    OnePole c1, miller, cP, gDc, rangeHp, bright, cutLp, echoLp, echoHp; Biquad hbLow, hbHigh, micEq; std::array<Biquad, 3> load; std::array<std::array<Biquad, 7>, 2> cab;
    float smooth = 1, boostG = 1, nVol = 0, tVol = 0, cutHi = 1, master = 1, tremG = 1, env = 0, gateG = 1, gateLin = 0, eL = 0, eR = 0, mono = 0.5f, gOpen = 1, gClose = 1, envRel = 1, monoC = 1; int hold = 0;
};
} // namespace vx
