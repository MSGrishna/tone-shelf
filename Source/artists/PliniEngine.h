// Plini - guitar signal chain. Plain C++17, no JUCE. Filters, overdrive, cabinet and reverb come from the other artists' engines.
#pragma once
#include "AvralizeEngine.h"
#include "PolyphiaEngine.h"

namespace pl
{
using eh::Biquad; using eh::DelayLine; using eh::HalfBand; using eh::OnePole; using eh::SmoothTanh; using eh::dbToLin; using eh::kPi;

enum OctaveMode { OctPedal, OctWide };
enum DriveType { Overdrive, Fuzz };
enum AmpType { Clean, Crunch, Lead };
enum WideMode { Double, Chorus };

struct Params
{
    float input = 0, gate = -70; bool humbucker = false;                  // dB, dB
    bool compOn = true;    float squeeze = 0.45f, compLevel = 0;          // 0..1, dB
    bool octOn = false;    float octUp = 0.5f, octDown = 0; int octMode = OctPedal;
    bool driveOn = false;  float drive = 0.2f, tone = 0.55f, level = 0.6f; int driveType = Overdrive;
    int ampType = Clean;   float ampGain = 0.3f, bass = 0.5f, mid = 0.5f, treble = 0.5f, presence = 0.5f, depth = 0.4f;
    int cabType = eh::Open212; float mic = 0.5f;
    bool wideOn = false;   float width = 0.5f, rate = 0.3f; int wideMode = Double;
    bool delayOn = false;  float delayMix = 0.25f, delayRepeat = 0.35f, delayTape = 0.3f, delayBeats = 0.75f;
    bool revOn = true;     float revMix = 0.25f, revSize = 0.5f, revTone = 0.6f, duck = 0;
    float output = 0;
};

// Clean: wide open, stays clear under hard picking. Crunch: upper-mid bite that follows the pick.
// Lead: the Crunch circuit with one more gain stage in front.
class Amp
{
public:
    void prepare (double f) { fs = f; in.set (35, fs); c3.set (25, fs); pres.set (3800, fs); sagEnv.set (7, fs); bright.set (1800, fs); first.set (10500, fs); reset(); }
    void reset()
    {
        for (auto* p : { &in, &c0, &c1, &c2, &c3, &first, &mil, &second, &pres, &sagEnv, &bright }) p->reset();
        for (auto* b : { &lo, &md, &hi, &res }) b->reset();
        for (auto* t : { &t0, &t1, &t2, &t3 }) t->reset();
    }
    void set (int type, float gain, float bass, float mid, float treble, float presence, float depth)
    {
        const bool clean = type == Clean; lead = type == Lead;
        c0.set (70, fs); c1.set (lead ? 90 : 20, fs); c2.set (clean ? 50 : 110, fs); mil.set (clean ? 16000 : 10500, fs); second.set (clean ? 17000 : 9500, fs);
        g0 = 1.2f * std::pow (3.6f, gain);
        g1 = clean ? 0.14f * std::pow (34.0f, gain) : lead ? 1.3f * std::pow (9.0f, gain) : 0.8f * std::pow (26.0f, gain);
        g2 = clean ? 0.95f + 1.1f * gain : 1.5f + 1.7f * gain;
        bias = clean ? 0.1f : 0.22f; bias0 = std::tanh (bias); brightAmt = clean ? 0.55f * (1 - gain) : lead ? 0.0f : 0.3f * (1 - gain);
        makeup = clean ? std::min (3.2f, 1.15f / std::pow (g1 * g2, 0.8f)) : lead ? 0.9f : 1.2f / std::pow (1.0f + g1 * 0.5f, 0.42f);
        drive = clean ? 0.8f : 1.25f; sagAmt = clean ? 0.25f : lead ? 0.45f : 0.6f;
        lo.set (Biquad::LowShelf, 150, 0.6, (bass - 0.5) * 20 + (lead ? 3.5 : clean ? 0 : 1), fs);
        md.set (Biquad::Peak, clean ? 560 : 780, 0.55, (mid - 0.5) * 20 + (clean ? -1.5 : 1.5), fs);
        hi.set (Biquad::HighShelf, 2400, 0.6, (treble - 0.5) * 20, fs);
        res.set (Biquad::Peak, 98, 0.75, (lead ? 2 : 0) + depth * 11, fs); presAmt = 1.15f * presence * presence;
    }
    float operator() (float x)
    {
        x = in.hp (x); x += brightAmt * bright.hp (x);
        if (lead) x = first.lp (t0 (c0.hp (x) * g0));
        x = mil.lp (t1 (c1.hp (x) * g1 + bias) - bias0);
        x = second.lp (t2 (c2.hp (x) * g2 + 0.3f) - 0.291313f) * makeup;
        x = md (hi (lo (c3.hp (x))));
        const float p = res (t3 (x * drive / (1.0f + sagAmt * sagEnv.lp (std::abs (x)))));
        return p + presAmt * pres.hp (p);
    }
private:
    SmoothTanh t0, t1, t2, t3; bool lead = false;
    double fs = 1; float g0 = 1, g1 = 1, g2 = 1, bias = 0, bias0 = 0, makeup = 1, drive = 1, sagAmt = 0, brightAmt = 0, presAmt = 0;
    OnePole in, c0, c1, c2, c3, first, mil, second, pres, sagEnv, bright; Biquad lo, hi, md, res;
};

// Drive pedal, amp and cabinet at 4x. The engine has two: one for the guitar, one for the octave tracks at the sides.
struct Rig
{
    void prepare (double f) { fs = f; od.prepare (fs * 4); fuzz.prepare (fs * 4); amp.prepare (fs * 4); tight.set (95, fs * 4); reset(); }
    void reset() { for (auto* h : { &up1, &up2, &dn1, &dn2 }) h->reset(); od.reset(); fuzz.reset(); amp.reset(); cab.reset(); tight.reset(); }
    void set (const float* amps, int ampType, int cabType, float mic, float drive, float tone, float level)
    {
        type = ampType; od.set (drive, tone); fuzz.set (0.15f + 0.85f * drive, tone); boost = 0.15f + 3.2f * level * level;
        amp.set (ampType, amps[0], amps[1], amps[2], amps[3], amps[4], amps[5]); cab.set (cabType, mic, fs);
    }
    float operator() (float x, float pedal, int driveType)
    {
        float a[2], b[4], c[2]; up1.up (x, a[0], a[1]); up2.up (a[0], b[0], b[1]); up2.up (a[1], b[2], b[3]);
        for (float& q : b)
        {
            float v = q * 3.0f;                                      // full scale = 3 V at the guitar jack
            if (pedal > 0) v += pedal * ((driveType == Fuzz ? 0.3f * fuzz (v) : od (tight.hp (v))) * boost - v);
            q = amp (v);
        }
        c[0] = dn2.down (b[0], b[1]); c[1] = dn2.down (b[2], b[3]);
        return cab (dn1.down (c[0], c[1])) * (type == Clean ? 0.45f : type == Crunch ? 0.28f : 0.22f);
    }
    double fs = 48000; int type = Clean; float boost = 1;
    HalfBand up1 { 0.04 }, up2 { 0.2 }, dn1 { 0.04 }, dn2 { 0.2 }; eh::Screamer od; fo::FuzzBox fuzz; Amp amp; eh::Cab cab; OnePole tight;
};

class Engine
{
public:
    std::array<float, 2> meter { 0, 0 };          // input / output block peaks

    void prepare (double sampleRate)
    {
        fs = sampleRate; main.prepare (fs); sides.prepare (fs); rev.prepare (fs); up.prepare (fs, 0.03); down.prepare (fs); up.set (12); down.set (-12);
        for (auto& d : dly) d.prepare ((int) (fs * 2.7));
        for (auto& f : dlyLp) f.set (5200, fs);
        for (auto& f : dlyHp) f.set (160, fs);
        wide.prepare ((int) (fs * 0.06)); octWide.prepare ((int) (fs * 0.06)); subLp.set (900, fs);
        hbLow.set (Biquad::LowShelf, 260, 0.7, -5, fs); hbHigh.set (Biquad::HighShelf, 2600, 0.7, 4.5, fs);
        smooth = (float) (1 - std::exp (-chunk / (0.02 * fs)));
        attC = coefMs (5); relC = coefMs (130); gOpen = coefMs (0.5f); envRel = coefMs (12); monoC = coefMs (200); swC = coefMs (3); dtC = coefMs (120); duckAtt = coefMs (15); duckRel = coefMs (350);
        reset();
    }
    void reset()
    {
        main.reset(); sides.reset(); rev.reset(); up.reset(); down.reset(); wide.clear(); octWide.clear(); subLp.reset(); hbLow.reset(); hbHigh.reset();
        for (auto& d : dly) d.clear();
        for (auto& f : dlyLp) f.reset();
        for (auto& f : dlyHp) f.reset();
        env = compEnv = duckEnv = 0; gateG = ampGate = 1; eL = eR = 0; mono = 0.5f; first = true; hold = 0; swap = swap1 = 1; lfo = lfo2 = wow = 0; dTime = 0; pos = 0; octRan = sidesRan = false;
    }

    // in: 1 or 2 channels; outL/outR may alias the inputs. outR may be null.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const Params& p, double bpm)
    {
        meter = { 0, 0 }; stereoOut = outR != nullptr;
        const float wantTime = (float) (fs * std::min (2.5, 60.0 / std::max (20.0, bpm) * p.delayBeats));
        for (int i = 0; i < n; ++i)
        {
            if (pos == 0) update (p);
            if (++pos == chunk) pos = 0;
            if (dTime == 0) dTime = wantTime;
            dTime += dtC * (wantTime - dTime);
            float l, r; tick (inL[i], inR ? inR[i] : inL[i], inR != nullptr, l, r, p);
            if (outR) { outL[i] = l; outR[i] = r; } else outL[i] = 0.5f * (l + r);
        }
    }

private:
    static constexpr int chunk = 16;
    enum { sIn, sHb, sComp, sSqz, sCompLvl, sUp, sDown, sPedal, sDrive, sTone, sLevel, sGain, sBass, sMid, sTreb, sPres, sDepth, sMic,
           sWide, sRate, sDly, sRep, sTape, sRev, sSize, sRTone, sDuck, sOut, sN };
    float coefMs (float ms) const { return (float) (1 - std::exp (-1000.0 / (ms * fs))); }

    void update (const Params& p)
    {
        auto on = [] (bool b, float v = 1.0f) { return b ? v : 0.0f; };
        const float t[sN] = { dbToLin (p.input), on (p.humbucker), on (p.compOn), p.squeeze, dbToLin (p.compLevel), on (p.octOn, p.octUp), on (p.octOn, p.octDown),
            on (p.driveOn), p.drive, p.tone, p.level, p.ampGain, p.bass, p.mid, p.treble, p.presence, p.depth, p.mic,
            on (p.wideOn && stereoOut, p.width), p.rate, on (p.delayOn, p.delayMix), p.delayRepeat, p.delayTape, on (p.revOn, p.revMix), p.revSize, p.revTone, p.duck, dbToLin (p.output) };
        bool moved = first;
        for (int i = 0; i < sN; ++i)
            if (s[i] != t[i]) { moved = true; s[i] = first || std::abs (t[i] - s[i]) < 1e-5f ? t[i] : s[i] + smooth * (t[i] - s[i]); }
        // Switching a circuit fades out, swaps and fades back in, so it never clicks.
        want = p.ampType != ampT || p.cabType != cabT || p.wideMode != wMode || p.driveType != drvT || p.octMode != octM ? 0.0f : 1.0f;
        if (first || (want == 0 && swap < 0.002f))
        {
            ampT = p.ampType; cabT = p.cabType; wMode = p.wideMode; drvT = p.driveType; octM = p.octMode; want = 1; moved = true;
            main.reset(); sides.reset(); wide.clear(); octWide.clear(); up.reset(); down.reset();
        }
        gateLin = dbToLin (p.gate + (ampT == Lead ? 8.0f : 0.0f)); holdN = (int) (fs * (ampT == Lead ? 0.016 : 0.045)); gClose = coefMs (ampT == Lead ? 9.0f : 60.0f);
        first = false;
        const bool octNow = s[sUp] > 0 || s[sDown] > 0, sidesNow = octM == OctWide && s[sUp] > 0;
        if (octNow && ! octRan) { up.reset(); down.reset(); subLp.reset(); }   // nothing stale when they come back
        if (sidesNow && ! sidesRan) { sides.reset(); octWide.clear(); }
        octRan = octNow; sidesRan = sidesNow;
        if (! moved) return;
        for (auto* r : { &main, &sides }) r->set (s + sGain, ampT, cabT, s[sMic], s[sDrive], s[sTone], s[sLevel]);
        rev.set (s[sSize], s[sRTone]);
    }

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
            mono += monoC * ((loE < hiE * 1e-4f ? 1.0f : 0.5f) - mono); x = (l + r) * mono;
        }
        x *= s[sIn]; meter[0] = std::max (meter[0], std::abs (x)); x = std::min (std::max (x, -8.0f), 8.0f);

        // gate: listens to the clean guitar, acts before and after the amp
        const float ax = std::abs (x); env += (ax > env ? 0.5f : envRel) * (ax - env);
        if (env > gateLin) hold = holdN; else if (hold > 0 && env < gateLin * 0.6f) --hold;
        const float open = hold > 0 || p.gate <= -89.5f ? 1.0f : 0.0f;
        gateG += (open > 0 ? gOpen : gClose) * (open - gateG); x *= gateG;
        duckEnv += (env > duckEnv ? duckAtt : duckRel) * (env - duckEnv);

        x += s[sHb] * (hbHigh (hbLow (x)) - x);
        { // compressor: more squeeze also lifts the level back up, so loudness stays about the same
            const float a = std::abs (x); compEnv += (a > compEnv ? attC : relC) * (a - compEnv);
            const float thr = 0.12f * std::pow (0.08f, s[sSqz]), over = compEnv / thr;
            x *= 1.0f + s[sComp] * (std::pow (1.0f + over * over, -0.5f * 0.7f) * std::pow (0.12f / thr, 0.52f) * 1.3f * s[sCompLvl] - 1.0f);
        }

        // octaves: as a pedal in front of the amp, or the upper one through its own amp at the sides, like extra takes
        float high = 0;
        if (octRan) { high = 1.3f * s[sUp] * up (x); x += 1.3f * s[sDown] * subLp.lp (down (x)); if (octM == OctPedal) { x += high; high = 0; } }

        x = main (x, s[sPedal], drvT); float side = sidesRan ? sides (high, s[sPedal], drvT) : 0.0f;
        ampGate += (open > 0 ? gOpen : gClose) * (open - ampGate);
        swap1 += swC * (want - swap1); swap += swC * (swap1 - swap);
        const float g = swap * (ampT == Lead ? ampGate : 1.0f); x *= g; side *= g;

        // width: two drifting extra takes, or a chorus moving in opposite directions
        const float ms = (float) fs * 0.001f; const double rt = 0.05 + 2.2 * s[sRate] * s[sRate];
        lfo += rt / fs; if (lfo >= 1) lfo -= 1;
        lfo2 += rt * 0.618 / fs; if (lfo2 >= 1) lfo2 -= 1;
        const float m = (float) std::sin (2 * kPi * lfo), m2 = (float) std::sin (2 * kPi * lfo2);
        float yL = x, yR = x; wide.push (x);
        if (const float w = s[sWide]; w > 0)
        {
            const bool dbl = wMode == Double; const float dev = (dbl ? 0.9f : 1.5f) / (float) (1 + rt), dry = 1 - (dbl ? 0.45f : 0.3f) * w, wet = (dbl ? 0.85f : 0.8f) * w;
            yL = dry * x + wet * wide.read (((dbl ? 11.0f : 6.5f) + dev * m) * ms); yR = dry * x + wet * wide.read (((dbl ? 19.0f : 9.5f) + dev * (dbl ? m2 : -m)) * ms);
        }
        if (sidesRan)
        {
            octWide.push (side); const float a = octWide.read ((1.5f + 0.5f * m) * ms), b = octWide.read ((14.0f + 0.9f * m2) * ms);
            yL += a + 0.15f * b; yR += b + 0.15f * a;
        }

        // stereo delay: the right side lags a little, which makes it wide; TAPE drifts and dulls the repeats
        wow += 0.7 / fs; if (wow >= 1) wow -= 1;
        const float drift = s[sTape] * s[sTape] * ms, lag = 17 * ms, k = 1 + 1.5f * s[sTape], rep = 0.85f * s[sRep];
        const float dL = dly[0].read (dTime + drift * (1.0f + (float) std::sin (2 * kPi * wow))), dR = dly[1].read (dTime + lag + drift * (1.0f + (float) std::cos (2 * kPi * wow)));
        for (size_t c = 0; c < 2; ++c)
        {
            const float v = dlyHp[c].hp ((c == 0 ? yL : yR) + rep * (c == 0 ? dL : dR)), sat = std::tanh (v * k) / k;
            dly[c].push (sat + s[sTape] * 0.7f * (dlyLp[c].lp (sat) - sat));
        }
        const float quiet = 1.0f / (1.0f + 45.0f * s[sDuck] * s[sDuck] * duckEnv);      // echoes and reverb step back while notes sound
        const float eLeft = s[sDly] * dL * quiet, eRight = s[sDly] * dR * quiet;
        float rl, rr; rev (0.5f * (yL + yR) + 0.5f * s[sDly] * (dL + dR), rl, rr);
        const float mix = s[sRev], dry = 1.0f - 0.45f * mix * mix, wet = 1.25f * mix * quiet;
        oL = limit ((dry * yL + eLeft + wet * rl) * s[sOut]); oR = limit ((dry * yR + eRight + wet * rr) * s[sOut]);
        meter[1] = std::max (meter[1], std::max (std::abs (oL), std::abs (oR)));
    }
    static float limit (float x)                                     // transparent below 0.8, never above 1
    { const float a = std::abs (x); return a <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x); }

    double fs = 48000, lfo = 0, lfo2 = 0, wow = 0; float s[sN] {}; bool first = true, stereoOut = true, octRan = false, sidesRan = false; int pos = 0, hold = 0, holdN = 0, ampT = 0, cabT = 0, wMode = 0, drvT = 0, octM = 0;
    Rig main, sides; fo::Shifter up, down; eh::Reverb rev; std::array<DelayLine, 2> dly; std::array<OnePole, 2> dlyLp, dlyHp; DelayLine wide, octWide; OnePole subLp; Biquad hbLow, hbHigh;
    float smooth = 1, env = 0, compEnv = 0, duckEnv = 0, gateG = 1, ampGate = 1, gateLin = 0, eL = 0, eR = 0, mono = 0.5f, swap = 1, swap1 = 1, want = 1, dTime = 0;
    float attC = 1, relC = 1, gOpen = 1, gClose = 1, envRel = 1, monoC = 1, swC = 1, dtC = 0, duckAtt = 1, duckRel = 1;
};
} // namespace pl
