// Billy Talent - guitar signal chain. Plain C++17, no JUCE. Filters, oversampling, octaver, second amp and reverb come from the other engines.
#pragma once
#include "AvralizeEngine.h"
#include "JackGarrattEngine.h"

namespace bt
{
using eh::Biquad; using eh::DelayLine; using eh::HalfBand; using eh::OnePole; using eh::SmoothTanh; using eh::dbToLin; using eh::kPi;

enum AmpType { Blonde, Custom };
enum CabType { Closed412, Open212, NoCab };
enum DriveType { Open, Squashed };
enum OctaveMode { Down, Up };

// The defaults are the first sound in presets.json: projects saved before this artist existed open the tab with them.
struct Params
{
    float input = 0, gate = -70; bool humbucker = false;                  // dB, dB
    bool fuzzOn = false;   float fuzz = 0.6f, wool = 0.5f, octave = 0.5f, fuzzLevel = 0.5f; int octMode = Down;
    bool driveOn = false;  float drive = 0.35f, tone = 0.5f, level = 0.5f; int driveType = Open;
    int ampType = Custom;  float gain = 0.42f, bass = 0.48f, mid = 0.45f, treble = 0.62f, bite = 0.5f, push = 0.6f;
    int cabType = Closed412; float mic = 0.5f;
    bool bodyOn = true;    float body = 0.35f, bodyGain = 0.35f, bodyTone = 0.4f;
    bool tremOn = false;   float speed = 5, depth = 0.5f;                 // Hz
    bool delayOn = false;  float delayMix = 0.2f, delayRepeat = 0.3f, delayBeats = 0.75f;
    bool revOn = true;     float revMix = 0.08f, revSize = 0.25f, revTone = 0.55f;
    float output = -4.6f;
};

// Two-transistor bass fuzz: keeps all the lows, nearly square, and sputters out as the note dies. The Up octave rectifies the string signal in front of it.
class Woolly
{
public:
    void prepare (double f) { fs = f; in.set (45, fs); lp.set (2600, fs); mid.set (30, fs); dc.set (25, fs); rect.set (60, fs); low.set (380, fs); high.set (1300, fs); reset(); }
    void reset() { for (auto* p : { &in, &lp, &mid, &dc, &rect, &low, &high }) p->reset(); a.reset(); b.reset(); }
    void set (float fuzz, float wool) { g = 5.0f * std::pow (30.0f, fuzz); lowG = 0.35f + 1.3f * wool; highG = 1.25f - 0.95f * wool; }
    float operator() (float x, float up)
    {
        x = lp.lp (in.hp (x)); x += up * (2.4f * rect.hp (std::abs (x)) - 0.6f * x);
        const float y = dc.hp (b (4.0f * mid.hp (a (x * g + 0.3f)) - 0.35f));
        const float lo = low.lp (y), hi = high.hp (y); return lowG * lo + 0.75f * (y - lo - hi) + highG * hi;
    }
private:
    double fs = 1; float g = 1, lowG = 1, highG = 1; OnePole in, lp, mid, dc, rect, low, high; SmoothTanh a, b;
};

// Open: the clean guitar stays underneath a mid-heavy clipped copy. Squashed: a compressor into distortion, for solos.
class Pedal
{
public:
    void prepare (double f) { fs = f; band.set (230, fs); top.set (3200, fs); split.set (1100, fs); dc.set (20, fs); att = c (3); rel = c (120); reset(); }
    void reset() { for (auto* p : { &band, &top, &split, &dc }) p->reset(); sat.reset(); env = 0; }
    void set (int t, float drive, float tone) { type = t; d = drive; g = type == Open ? 2.0f * std::pow (20.0f, drive) : 5.0f * std::pow (14.0f, drive); hi = 0.25f * std::pow (9.0f, tone); }
    float operator() (float x)
    {
        float y;
        if (type == Open) y = (1 - 0.6f * d) * x + 0.7f * top.lp (sat (band.hp (x) * g));
        else { const float a = std::abs (x); env += (a > env ? att : rel) * (a - env); y = 1.1f * top.lp (sat (band.hp (x) * g * 0.35f / (0.06f + env))); y *= std::min (1.0f, env * 25); }
        y = dc.hp (y); const float lo = split.lp (y); return lo + hi * (y - lo);
    }
private:
    float c (float ms) const { return (float) (1 - std::exp (-1000.0 / (ms * fs))); }
    double fs = 1; int type = Open; float d = 0, g = 1, hi = 1, env = 0, att = 1, rel = 1; OnePole band, top, split, dc; SmoothTanh sat;
};

// Valve amp whose bite comes from the power stage: modest preamp gain, tone controls, then PUSH into the output valves.
// Blonde is an early-sixties American combo with lots of headroom; Custom is a hand-built British-style head, brighter and tighter.
class Amp
{
public:
    void prepare (double f) { fs = f; in.set (35, fs); dc.set (28, fs); dc2.set (20, fs); sagEnv.set (7, fs); reset(); }
    void reset()
    {
        for (auto* p : { &in, &c1, &miller, &m2, &bright, &dc, &dc2, &pres, &sagEnv }) p->reset();
        for (auto* b : { &lo, &md, &hi }) b->reset();
        for (auto* t : { &t0, &t1, &t2, &t3 }) t->reset();
    }
    void set (int type, float gain, float bass, float mid, float treble, float bite, float push)
    {
        const bool cu = type == Custom;
        c1.set (cu ? 85 : 40, fs); miller.set (cu ? 12500 : 14000, fs); m2.set (cu ? 10500 : 12000, fs); bright.set (cu ? 1300 : 1900, fs); pres.set (cu ? 2900 : 3800, fs);
        g1 = (cu ? 0.6f : 0.22f) * std::pow (cu ? 40.0f : 20.0f, gain); g2 = cu ? 2.0f : 1.0f; brightAmt = (cu ? 0.9f : 0.4f) * (1 - gain);
        makeup = (cu ? 0.95f : 1.0f) / std::pow (std::min (1.0f, g1 * g2 * 0.35f) + 0.02f, 0.8f);
        drive = 0.3f * std::pow (cu ? 14.0f : 8.0f, push); level = 1.0f / std::pow (drive + 0.15f, 0.55f); sagAmt = cu ? 0.35f : 0.8f;
        lo.set (Biquad::LowShelf, cu ? 160 : 140, 0.6, (bass - 0.5) * 20, fs); md.set (Biquad::Peak, cu ? 720 : 480, 0.6, (mid - 0.5) * 20 - (cu ? 0.5 : 2.5), fs);
        hi.set (Biquad::HighShelf, 2100, 0.6, (treble - 0.5) * 20, fs); presAmt = (cu ? 1.3f : 0.9f) * bite * bite;
    }
    float operator() (float x)
    {
        x = in.hp (x); x += brightAmt * bright.hp (x);
        x = miller.lp (t0 (x * g1 + 0.15f) - 0.148885f);
        x = m2.lp (t1 (c1.hp (x) * g2 + 0.3f) - 0.291313f) * makeup;
        x = md (hi (lo (dc.hp (x)))) * drive / (1.0f + sagAmt * sagEnv.z);
        x = t3 (1.25f * t2 (x + 0.04f)); sagEnv.lp (std::abs (x));
        x = dc2.hp (x) * level; return x + presAmt * pres.hp (x);
    }
private:
    SmoothTanh t0, t1, t2, t3; double fs = 1; float g1 = 1, g2 = 1, makeup = 1, drive = 1, level = 1, brightAmt = 0, presAmt = 0, sagAmt = 0;
    OnePole in, c1, miller, m2, bright, dc, dc2, pres, sagEnv; Biquad lo, md, hi;
};

// Closed 4x12 with a strong upper-mid bark, or the open 2x12. mic: 0 = edge of the cone (dark), 1 = centre (bright).
struct Cab
{
    std::array<Biquad, 8> f; eh::Cab open; int type = Closed412;
    void reset() { for (auto& b : f) b.reset(); open.reset(); }
    void set (int t, double mic, double fs)
    {
        using B = Biquad; type = t; const double m = mic - 0.5;
        if (t == Open212) { open.set (eh::Open212, mic, fs); return; }
        f[0].set (B::HP, 60, 0.9, 0, fs);       f[1].set (B::Peak, 105, 1.0, 3, fs); f[2].set (B::Peak, 450, 0.9, -2.5, fs); f[3].set (B::Peak, 1700, 1.1, 2, fs);
        f[4].set (B::Peak, 2900, 1.3, 4 + 4 * m, fs); f[5].set (B::Peak, 4600, 2.0, 2.5 + 6 * m, fs); f[6].set (B::LP, 6400 * std::pow (1.9, m), 0.8, 0, fs); f[7].set (B::LP, 8600 * std::pow (1.6, m), 0.6, 0, fs);
    }
    float operator() (float x) { if (type == Open212) return open (x); if (type == Closed412) for (auto& b : f) x = b (x); return x; }
};

class Engine
{
public:
    std::array<float, 2> meter { 0, 0 };          // input / output block peaks

    void prepare (double sampleRate)
    {
        fs = sampleRate; osFs = fs * 4;
        oct.prepare (fs); woolly.prepare (osFs); pedal.prepare (osFs); amp.prepare (osFs); second.prepare (osFs); rev.prepare (fs);
        for (auto& d : dly) d.prepare ((int) (fs * 2.6));
        for (auto& f : dlyLp) f.set (4200, fs);
        for (auto& f : dlyHp) f.set (200, fs);
        hbLow.set (Biquad::LowShelf, 260, 0.7, -5, fs); hbHigh.set (Biquad::HighShelf, 2600, 0.7, 4.5, fs);
        smooth = (float) (1 - std::exp (-chunk / (0.02 * fs)));
        gOpen = coefMs (0.5f); envRel = coefMs (12); monoC = coefMs (200); swC = coefMs (3); dtC = coefMs (120); reset();
    }
    void reset()
    {
        for (auto* h : { &up1, &up2, &dn1, &dn2 }) h->reset();
        oct.reset(); woolly.reset(); pedal.reset(); amp.reset(); second.reset(); bodyLp.reset(); cab.reset(); rev.reset();
        for (auto& d : dly) d.clear();
        for (auto& f : dlyLp) f.reset();
        for (auto& f : dlyHp) f.reset();
        hbLow.reset(); hbHigh.reset();
        env = eL = eR = 0; gateG = pGate = 1; mono = 0.5f; first = true; inPk = outPk = 0; hold = 0; swap = swap1 = 1; dTime = 0; lfo = 0; pos = 0;
    }
    // in: 1 or 2 channels; outL/outR may alias the inputs. outR may be null.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const Params& p, double bpm)
    {
        inPk = outPk = 0; const float wantD = (float) (fs * std::min (2.5, 60.0 / std::max (20.0, bpm) * p.delayBeats));
        for (int i = 0; i < n; ++i)
        {
            if (pos == 0) update (p);
            if (++pos == chunk) pos = 0;
            if (dTime == 0) dTime = wantD;
            dTime += dtC * (wantD - dTime);
            float l, r; tick (inL[i], inR ? inR[i] : inL[i], inR != nullptr, l, r, p);
            if (outR) { outL[i] = l; outR[i] = r; } else outL[i] = 0.5f * (l + r);
        }
        meter = { inPk, outPk };
    }

private:
    static constexpr int chunk = 16;
    enum { sIn, sHb, sFuzzOn, sFuzz, sWool, sSub, sUp, sFLevel, sDrv, sDrive, sTone, sLevel, sGain, sBass, sMid, sTreb, sBite, sPush, sMic, sBody, sBGain, sBTone, sSpeed, sDepth, sDly, sRep, sRev, sSize, sRTone, sOut, sN };

    void update (const Params& p)
    {
        auto on = [] (bool b, float v = 1.0f) { return b ? v : 0.0f; };
        const float t[sN] = { dbToLin (p.input), on (p.humbucker), on (p.fuzzOn), p.fuzz, p.wool, on (p.fuzzOn && p.octMode == Down, p.octave), on (p.octMode == Up, p.octave), p.fuzzLevel,
            on (p.driveOn), p.drive, p.tone, p.level, p.gain, p.bass, p.mid, p.treble, p.bite, p.push, p.mic, on (p.bodyOn, p.body), p.bodyGain, p.bodyTone, p.speed, on (p.tremOn, p.depth),
            on (p.delayOn, p.delayMix), p.delayRepeat, on (p.revOn, p.revMix), p.revSize, p.revTone, dbToLin (p.output) };
        bool moved = first;
        for (int i = 0; i < sN; ++i) if (s[i] != t[i]) { moved = true; s[i] = first || std::abs (t[i] - s[i]) < 1e-5f ? t[i] : s[i] + smooth * (t[i] - s[i]); }
        // Switching a circuit fades out, swaps and fades back in, so it never clicks.
        want = p.ampType != ampT || p.cabType != cabT || p.driveType != drvT ? 0.0f : 1.0f;
        if (first || (want == 0 && swap < 0.002f))
        {
            ampT = p.ampType; cabT = p.cabType; drvT = p.driveType; want = 1; moved = true;
            woolly.reset(); pedal.reset(); amp.reset(); second.reset(); cab.reset();
        }
        first = false; if (! moved && p.gate == gateWas) return;
        gateWas = p.gate; const bool dirty = p.fuzzOn || (p.driveOn && p.driveType == Squashed);     // these lift hiss the most
        gateLin = dbToLin (p.gate + (dirty ? 8.0f : ampT == Custom ? 4.0f : 0.0f)); holdN = (int) (fs * (ampT == Custom ? 0.02 : 0.045)); gClose = coefMs (ampT == Custom ? 14.0f : 60.0f);
        woolly.set (s[sFuzz], s[sWool]); pedal.set (drvT, s[sDrive], s[sTone]); amp.set (ampT, s[sGain], s[sBass], s[sMid], s[sTreb], s[sBite], s[sPush]);
        second.set (eh::Crunch, s[sBGain], 0.7f, 0.5f, 0.45f, 0.2f, 0.45f); bodyLp.set (500 * std::pow (12.0, (double) s[sBTone]), osFs);
        cab.set (cabT, s[sMic], fs); rev.set (s[sSize], s[sRTone]); fuzzLevel = 1.6f * s[sFLevel] * s[sFLevel]; driveLevel = 0.15f + 3.2f * s[sLevel] * s[sLevel];
    }
    float coefMs (float ms) const { return (float) (1 - std::exp (-1000.0 / (ms * fs))); }

    void tick (float l, float r, bool stereo, float& oL, float& oR, const Params& p)
    {
        if (! std::isfinite (l)) l = 0;
        if (! std::isfinite (r)) r = 0;
        float x = l;                                                     // a guitar plugged into one side of a stereo pair keeps its full level
        if (stereo)
        {
            eL += monoC * (l * l - eL); eR += monoC * (r * r - eR);
            const float hiE = std::max (eL, eR), loE = std::min (eL, eR);
            mono += monoC * ((loE < hiE * 1e-4f ? 1.0f : 0.5f) - mono); x = (l + r) * mono;
        }
        x *= s[sIn]; inPk = std::max (inPk, std::abs (x)); x = std::min (std::max (x, -8.0f), 8.0f);

        // gate: listens to the clean guitar, acts before and after the amp
        const float ax = std::abs (x); env += (ax > env ? 0.5f : envRel) * (ax - env);
        if (env > gateLin) hold = holdN; else if (hold > 0 && env < gateLin * 0.6f) --hold;
        const bool open = hold > 0 || p.gate <= -89.5f; gateG += (open ? gOpen : gClose) * ((open ? 1.0f : 0.0f) - gateG); x *= gateG;
        x += s[sHb] * (hbHigh (hbLow (x)) - x);
        const float sub = oct (x); x = (1 - 0.6f * s[sSub]) * x + 2.2f * s[sSub] * sub;

        float a[2], b[4], c[2];                                          // non-linear stages at 4x
        up1.up (x, a[0], a[1]); up2.up (a[0], b[0], b[1]); up2.up (a[1], b[2], b[3]);
        for (float& q : b)
        {
            float v = q * 3.0f;                                          // full scale = 3 V at the guitar jack
            if (s[sFuzzOn] > 0) v += s[sFuzzOn] * (woolly (v, s[sUp]) * fuzzLevel - v);
            if (s[sDrv] > 0) v += s[sDrv] * (pedal (v) * driveLevel - v);
            q = amp (v);
            if (s[sBody] > 0) q = (1 - 0.45f * s[sBody]) * q + 0.9f * s[sBody] * bodyLp.lp (second (v));
        }
        c[0] = dn2.down (b[0], b[1]); c[1] = dn2.down (b[2], b[3]);
        x = 0.3f * cab (dn1.down (c[0], c[1]));
        pGate += (open ? gOpen : gClose) * ((open ? 1.0f : 0.0f) - pGate); if (ampT == Custom) x *= pGate;
        swap1 += swC * (want - swap1); swap += swC * (swap1 - swap); x *= swap;
        lfo += s[sSpeed] / fs; if (lfo >= 1) lfo -= 1;
        x *= 1 - s[sDepth] * (0.5f - 0.5f * (float) std::sin (2 * kPi * lfo));

        // ping-pong delay
        const float dL = dly[0].read (dTime), dR = dly[1].read (dTime);
        dly[0].push (dlyHp[0].hp (dlyLp[0].lp (x + 0.85f * s[sRep] * dR))); dly[1].push (dlyHp[1].hp (dlyLp[1].lp (dL)));
        const float yL = x + s[sDly] * dL, yR = x + s[sDly] * dR;
        float rl, rr; rev (0.5f * (yL + yR), rl, rr); const float mix = s[sRev], dry = 1.0f - 0.45f * mix * mix;
        oL = limit ((dry * yL + mix * 1.25f * rl) * s[sOut]); oR = limit ((dry * yR + mix * 1.25f * rr) * s[sOut]);
        outPk = std::max (outPk, std::max (std::abs (oL), std::abs (oR)));
    }
    static float limit (float x)                                         // transparent below 0.8, never above 1
    { const float a = std::abs (x); return a <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x); }

    double fs = 48000, osFs = 192000, lfo = 0; float s[sN] {}; bool first = true; int pos = 0;
    HalfBand up1 { 0.04 }, up2 { 0.2 }, dn1 { 0.04 }, dn2 { 0.2 };
    fd::Octaver oct; Woolly woolly; Pedal pedal; Amp amp; eh::Amp second; OnePole bodyLp; Cab cab; eh::Reverb rev;
    std::array<DelayLine, 2> dly; std::array<OnePole, 2> dlyLp, dlyHp; Biquad hbLow, hbHigh;
    float smooth = 1, env = 0, gateG = 1, pGate = 1, gateLin = 0, gateWas = 1, eL = 0, eR = 0, mono = 0.5f, inPk = 0, outPk = 0, swap = 1, swap1 = 1, want = 1, dTime = 0;
    float fuzzLevel = 1, driveLevel = 1, gOpen = 1, gClose = 1, envRel = 1, monoC = 1, swC = 1, dtC = 0;
    int hold = 0, holdN = 0, ampT = 0, cabT = 0, drvT = 0;
};
} // namespace bt
