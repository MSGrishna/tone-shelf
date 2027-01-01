// Architects - guitar signal chain. Plain C++17, no JUCE. Filters, oversampling, overdrive and reverb come from the other engines.
#pragma once
#include "AvralizeEngine.h"
#include "PolyphiaEngine.h"

namespace ar
{
using eh::Biquad; using eh::DelayLine; using eh::HalfBand; using eh::OnePole; using eh::SmoothTanh; using eh::dbToLin; using eh::kPi;

enum AmpType { Clean, Rhythm, Lead };
enum CabType { Steel412, Open212, NoCab };
enum DriveType { Overdrive, Fuzz };
enum OctaveMode { Up, Down, Both };

struct Params
{
    float input = 0, gate = -70; bool humbucker = false;                  // dB, dB
    bool octOn = false;    float octMix = 0.6f; int octMode = Up;
    bool driveOn = true;   float tight = 0.5f, drive = 0.1f, tone = 0.55f, level = 0.6f; int driveType = Overdrive;
    bool echoOn = false;   float echoMix = 0.5f, echoRepeat = 0.35f, echoBeats = 0.75f;
    int ampType = Rhythm;  float gain = 0.5f, low = 0.5f, mid = 0.5f, high = 0.5f, presence = 0.5f, resonance = 0.5f;
    int cabType = Steel412; float mic = 0.5f;
    bool delayOn = false;  float delayMix = 0.25f, delayRepeat = 0.4f, delayBeats = 0.75f;
    bool padOn = false;    float padMix = 0.3f, padSize = 0.6f, shimmer = 0, swell = 0;
    float output = 0;
};

// One octave up or down. Reads a delay line at double or half speed and, when it runs out, jumps by one period of the note.
// That keeps the delay under about a period, so low riffs stay tight.
class OctaveShift
{
public:
    void prepare (double f) { fs = f; d.prepare ((int) (fs * 0.09)); xf = (int) (fs * 0.005); hop = std::max (1, (int) (fs / 12000)); base = 2; reset(); }
    void reset() { d.clear(); cur = old = base + (float) xf; fade = 0; }
    void set (bool goUp) { if (goUp != up) { up = goUp; cur = old = base + (float) xf; fade = 0; } }
    float operator() (float x)
    {
        d.push (x);
        const float step = up ? -1.0f : 0.5f; cur += step;
        float y = d.read (cur);
        if (fade > 0) { old += step; y += (float) fade / (float) xf * (d.read (std::max (1.0f, old)) - y); --fade; }
        else if (up ? cur <= base + (float) xf : cur >= base + (float) (fs * 0.027)) { old = cur; cur = jump (cur); fade = xf; }
        return y;
    }
private:
    float jump (float from) const
    {
        const float dir = up ? 1.0f : -1.0f; std::array<float, 96> r; double er = 1e-9;
        for (size_t k = 0; k < r.size(); ++k) { r[k] = d.read (from + (float) ((int) k * hop)); er += r[k] * r[k]; }
        auto score = [&] (int lag) { double num = 0, e = 1e-9; for (size_t k = 0; k < r.size(); ++k) { const float v = d.read (from + dir * (float) lag + (float) ((int) k * hop)); num += v * r[k]; e += v * v; } return num / std::sqrt (e * er); };
        const int lo = (int) (fs * 0.006), hi = (int) (fs * 0.025); int at = hi; double best = -2;
        for (int l = hi; l >= lo; l -= hop) if (const double q = score (l); q > best + 0.004) { best = q; at = l; }
        const int mid = at; for (int l = std::max (lo, mid - hop + 1); l < mid + hop && l <= hi; ++l) if (const double q = score (l); q > best) { best = q; at = l; }
        return from + dir * (float) at;
    }
    double fs = 1; DelayLine d; float cur = 1, old = 1, base = 2; int xf = 1, hop = 1, fade = 0; bool up = true;
};

// High-gain American amp: cascaded triodes with a cold-biased clipper in the middle, a tone stack after the gain and a tight power stage.
// Clean skips the clipper, Rhythm is the block-letter crunch, Lead adds gain and trims more lows first.
class Amp
{
public:
    void prepare (double f) { fs = f; in.set (30, fs); dc.set (22, fs); pres.set (3200, fs); sagEnv.set (10, fs); bright.set (1500, fs); reset(); }
    void reset()
    {
        for (auto* p : { &in, &c0, &c1, &c2, &m0, &m1, &m2, &dc, &pres, &sagEnv, &bright }) p->reset();
        for (auto* b : { &lo, &md, &hi, &res }) b->reset();
        for (auto* t : { &t0, &t1, &t2, &t3, &tp }) t->reset();
    }
    void set (int t, float gain, float low, float mid, float high, float presence, float resonance)
    {
        struct Voice { double c0, c1, c2, m; float g0, g1, r1, g2, g3, bright, drive, sag; double lo, mid, res; };
        static constexpr Voice voices[3] = {
            { 20, 30, 30, 15000, 0.5f, 0.35f, 14, 1.0f, 1.0f, 0.5f, 0.8f, 0.4f, 0, -1.0, 0 },
            { 70, 60, 40, 9500, 1.8f, 0.5f, 22, 2.6f, 1.8f, 0.12f, 1.15f, 0.2f, 4, -0.5, 3 },
            { 95, 85, 50, 8800, 2.8f, 0.9f, 26, 3.2f, 2.2f, 0, 1.2f, 0.16f, 5, -1.0, 3 } };
        const Voice& v = voices[t]; type = t;
        c0.set (v.c0, fs); c1.set (v.c1, fs); c2.set (v.c2, fs); m0.set (11500, fs); m1.set (v.m, fs); m2.set (v.m * 1.1, fs);
        g0 = v.g0; g1 = v.g1 * std::pow (v.r1, gain); g2 = v.g2; g3 = v.g3; brightAmt = v.bright * (1 - gain); drive = v.drive; sagAmt = v.sag;
        makeup = t == Clean ? std::min (2.2f, 1.1f / std::pow (g1, 0.75f)) : 0.9f;
        lo.set (Biquad::LowShelf, 140, 0.6, (low - 0.5) * 20 + v.lo, fs); md.set (Biquad::Peak, 600, 0.55, (mid - 0.5) * 20 + v.mid, fs);
        hi.set (Biquad::HighShelf, 2200, 0.6, (high - 0.5) * 20, fs); res.set (Biquad::Peak, 82, 0.8, v.res + resonance * 10, fs); presAmt = 1.2f * presence * presence;
    }
    float operator() (float x)
    {
        x = in.hp (x); x += brightAmt * bright.hp (x);
        x = m0.lp (t0 (c0.hp (x) * g0));
        x = m1.lp (t1 (x * g1 + 0.2f) - 0.19738f);
        if (type != Clean)
        {
            x = m2.lp (t2 (c1.hp (x) * g2 - 0.75f) + 0.63515f);          // cold clipper: cuts one side of the wave much earlier
            x = t3 (c2.hp (x) * g3);
        }
        x = md (hi (lo (dc.hp (x * makeup))));
        const float sag = 1.0f / (1.0f + sagAmt * sagEnv.lp (std::abs (x))), p = res (tp (x * drive * sag));
        return p + presAmt * pres.hp (p);
    }
private:
    SmoothTanh t0, t1, t2, t3, tp; int type = Rhythm;
    double fs = 1; float g0 = 1, g1 = 1, g2 = 1, g3 = 1, makeup = 1, drive = 1, sagAmt = 0, brightAmt = 0, presAmt = 0;
    OnePole in, c0, c1, c2, m0, m1, m2, dc, pres, sagEnv, bright; Biquad lo, md, hi, res;
};

// Oversized closed 4x12 with British speakers and one dynamic mic, or the open 2x12. mic: 0 = edge of the cone (dark), 1 = centre (bright).
struct Cab
{
    std::array<Biquad, 9> f; eh::Cab open; int type = Steel412;
    void reset() { for (auto& b : f) b.reset(); open.reset(); }
    void set (int t, double mic, double fs)
    {
        using B = Biquad; type = t; const double m = mic - 0.5;
        if (t == Open212) { open.set (eh::Open212, mic, fs); return; }
        f[0].set (B::HP, 58, 0.9, 0, fs);       f[1].set (B::Peak, 95, 1.0, 4.5, fs);    f[2].set (B::Peak, 420, 0.8, -5.5, fs);
        f[3].set (B::Peak, 1550, 1.2, 4, fs);   f[4].set (B::Peak, 2500, 1.8, 1.5 + 4 * m, fs); f[5].set (B::Peak, 3350, 3.5, -3.5, fs);
        f[6].set (B::Peak, 4400, 2.0, 3.5 + 6 * m, fs); f[7].set (B::LP, 5400 * std::pow (1.9, m), 0.9, 0, fs); f[8].set (B::LP, 7800 * std::pow (1.6, m), 0.6, 0, fs);
    }
    float operator() (float x) { if (type == Open212) return open (x); if (type == Steel412) for (auto& b : f) x = b (x); return x; }
};

class Engine
{
public:
    std::array<float, 2> meter { 0, 0 };          // input / output block peaks

    void prepare (double sampleRate)
    {
        fs = sampleRate; osFs = fs * 4;
        od.prepare (osFs); fuzz.prepare (osFs); amp.prepare (osFs); rev.prepare (fs); octUp.prepare (fs); octDn.prepare (fs); shim.prepare (fs); octUp.set (true); octDn.set (false); shim.set (true);
        echo.prepare ((int) (fs * 2.6)); for (auto& d : dly) d.prepare ((int) (fs * 2.6));
        echoLp.set (3800, fs); echoHp.set (160, fs); shimLp.set (3500, fs);
        for (auto& f : dlyLp) f.set (4200, fs);
        for (auto& f : dlyHp) f.set (200, fs);
        hbLow.set (Biquad::LowShelf, 260, 0.7, -5, fs); hbHigh.set (Biquad::HighShelf, 2600, 0.7, 4.5, fs); upLp.set (Biquad::LP, 5200, 0.7, 0, fs); dnLp.set (Biquad::LP, 1800, 0.7, 0, fs);
        smooth = (float) (1 - std::exp (-chunk / (0.02 * fs))); reset();
    }
    void reset()
    {
        for (auto* h : { &up1, &up2, &dn1, &dn2 }) h->reset();
        od.reset(); fuzz.reset(); amp.reset(); cab.reset(); rev.reset(); octUp.reset(); octDn.reset(); shim.reset(); echo.clear();
        for (auto& d : dly) d.clear();
        for (auto* f : { &echoLp, &echoHp, &shimLp, &dlyLp[0], &dlyLp[1], &dlyHp[0], &dlyHp[1] }) f->reset();
        for (auto* b : { &hbLow, &hbHigh, &upLp, &dnLp, &tightHp }) b->reset();
        env = envF = envS = 0; gateG = pGate = swellG = 1; eL = eR = 0; mono = 0.5f; first = true; inPk = outPk = 0; hold = 0; sinceHit = 1 << 20; dip = false; swap = swap1 = 1; dTime = eTime = 0; lfo = 0; pos = 0;
    }
    // in: 1 or 2 channels; outL/outR may alias the inputs. outR may be null.
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const Params& p, double bpm)
    {
        inPk = outPk = 0; bpm = std::max (20.0, bpm);
        const float wantD = (float) (fs * std::min (2.5, 60.0 / bpm * p.delayBeats)), wantE = (float) (fs * std::min (2.5, 60.0 / bpm * p.echoBeats));
        for (int i = 0; i < n; ++i)
        {
            if (pos == 0) update (p);
            if (++pos == chunk) pos = 0;
            if (dTime == 0) { dTime = wantD; eTime = wantE; }
            dTime += dtC * (wantD - dTime); eTime += dtC * (wantE - eTime);
            float l, r; tick (inL[i], inR ? inR[i] : inL[i], inR != nullptr, l, r, p);
            if (outR) { outL[i] = l; outR[i] = r; } else outL[i] = 0.5f * (l + r);
        }
        meter = { inPk, outPk };
    }

private:
    static constexpr int chunk = 16;
    enum { sIn, sHb, sOct, sUp, sDn, sDrv, sTight, sDrive, sTone, sLevel, sEcho, sERep, sGain, sLow, sMid, sHigh, sPres, sRes, sMic, sDly, sRep, sPad, sSize, sShim, sSwell, sOut, sN };

    void update (const Params& p)
    {
        auto on = [] (bool b, float v = 1.0f) { return b ? v : 0.0f; };
        const float t[sN] = { dbToLin (p.input), on (p.humbucker), on (p.octOn, p.octMix), on (p.octMode != Down), on (p.octMode != Up), on (p.driveOn), p.tight, p.drive, p.tone, p.level,
            on (p.echoOn, p.echoMix), p.echoRepeat, p.gain, p.low, p.mid, p.high, p.presence, p.resonance, p.mic, on (p.delayOn, p.delayMix), p.delayRepeat,
            on (p.padOn, p.padMix), p.padSize, on (p.padOn, p.shimmer), on (p.padOn, p.swell), dbToLin (p.output) };
        bool moved = first;
        for (int i = 0; i < sN; ++i) if (s[i] != t[i]) { moved = true; s[i] = first || std::abs (t[i] - s[i]) < 1e-5f ? t[i] : s[i] + smooth * (t[i] - s[i]); }
        // Switching a circuit fades out, swaps and fades back in, so it never clicks.
        want = p.ampType != ampT || p.cabType != cabT || p.driveType != drvT ? 0.0f : 1.0f;
        if (first || (want == 0 && swap < 0.002f))
        {
            ampT = p.ampType; cabT = p.cabType; drvT = p.driveType; want = 1; moved = true;
            od.reset(); fuzz.reset(); amp.reset(); cab.reset(); tightHp.reset();
        }
        const bool heavy = ampT != Clean;                                // high gain: the gate opens a little later and shuts much faster
        gateLin = dbToLin (p.gate + (heavy ? 8.0f : 0.0f)); holdN = (int) (fs * (heavy ? 0.014 : 0.045)); gClose = coefMs (heavy ? 7.0f : 60.0f);
        first = false; if (! moved) return;
        od.set (s[sDrive], s[sTone]); fuzz.set (s[sDrive], 0.25f + 0.55f * s[sTone]); tightHp.set (Biquad::HP, 38 * std::pow (8.0, (double) s[sTight]), 0.65, 0, osFs);
        amp.set (ampT, s[sGain], s[sLow], s[sMid], s[sHigh], s[sPres], s[sRes]); cab.set (cabT, s[sMic], fs); rev.set (s[sSize], 0.5f);
        driveLevel = (0.15f + 3.2f * s[sLevel] * s[sLevel]) * (drvT == Fuzz ? 0.5f : 1.0f);
        gOpen = coefMs (0.5f); envRel = coefMs (12); monoC = coefMs (200); fAtt = coefMs (0.2f); fRel = coefMs (40); sAtt = coefMs (30); swC = coefMs (3); dtC = coefMs (120);
        swellUp = coefMs (30 * std::pow (20.0f, s[sSwell])); swellDown = coefMs (0.6f);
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

        // swell: every picked note fades in
        envF += (ax > envF ? fAtt : fRel) * (ax - envF); envS += (envF > envS ? sAtt : fRel) * (envF - envS);
        if ((sinceHit = std::min (sinceHit + 1, 1 << 20)) > (int) (fs * 0.09) && envF > 1.5f * envS && envF > 0.004f) { sinceHit = 0; dip = true; }
        if (dip && (swellG < 0.02f || sinceHit > (int) (fs * 0.02))) dip = false;
        swellG += (dip ? swellDown : swellUp) * ((dip ? 0.0f : 1.0f) - swellG);
        const float swellNow = 1 - std::min (1.0f, s[sSwell] * 8) * (1 - swellG);

        if (s[sOct] > 0)
        {
            const float u = upLp (octUp (x)), d = dnLp (octDn (x)), m = s[sOct];
            x = (1 - 0.85f * m * m) * x + m * (1.25f * s[sUp] * u + 1.1f * s[sDn] * d);
        }
        // echo into the amp: distortion squashes the repeats and the playing together
        lfo += 4.3 / fs; if (lfo >= 1) lfo -= 1;
        const float e = echo.read (eTime + (float) (fs * 0.00022 * (1 + std::sin (2 * kPi * lfo))));
        echo.push (echoHp.hp (echoLp.lp (x + 0.85f * s[sERep] * e))); x = (x + s[sEcho] * e) ;

        float a[2], b[4], c[2];                                          // non-linear stages at 4x
        up1.up (x, a[0], a[1]); up2.up (a[0], b[0], b[1]); up2.up (a[1], b[2], b[3]);
        for (float& q : b)
        {
            float v = q * 3.0f;                                          // full scale = 3 V at the guitar jack
            if (s[sDrv] > 0) { const float y = tightHp (v); v += s[sDrv] * ((drvT == Fuzz ? fuzz (y) : od (y)) * driveLevel - v); }
            q = amp (v);
        }
        c[0] = dn2.down (b[0], b[1]); c[1] = dn2.down (b[2], b[3]);
        x = cab (dn1.down (c[0], c[1])) * (ampT == Clean ? 1.0f : 0.2f);
        pGate += (open ? gOpen : gClose) * ((open ? 1.0f : 0.0f) - pGate);
        if (ampT != Clean && s[sEcho] == 0) x *= pGate;                  // would cut the echoes off
        swap1 += swC * (want - swap1); swap += swC * (swap1 - swap); x *= swap * swellNow;

        // ping-pong delay
        const float dL = dly[0].read (dTime), dR = dly[1].read (dTime);
        dly[0].push (dlyHp[0].hp (dlyLp[0].lp (x + 0.85f * s[sRep] * dR))); dly[1].push (dlyHp[1].hp (dlyLp[1].lp (dL)));
        const float yL = x + s[sDly] * dL, yR = x + s[sDly] * dR;

        float rl, rr, send = 0.5f * (yL + yR);
        if (s[sShim] > 0) send = (1 - 0.4f * s[sShim]) * send + 1.3f * s[sShim] * shimLp.lp (shim (send));
        rev (send, rl, rr);
        const float mix = s[sPad], dry = 1.0f - 0.55f * mix * mix;
        oL = limit ((dry * yL + mix * 1.35f * rl) * s[sOut]); oR = limit ((dry * yR + mix * 1.35f * rr) * s[sOut]);
        outPk = std::max (outPk, std::max (std::abs (oL), std::abs (oR)));
    }
    static float limit (float x)                                         // transparent below 0.8, never above 1
    { const float a = std::abs (x); return a <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x); }

    double fs = 48000, osFs = 192000, lfo = 0; float s[sN] {}; bool first = true, dip = false; int pos = 0;
    HalfBand up1 { 0.04 }, up2 { 0.2 }, dn1 { 0.04 }, dn2 { 0.2 };
    eh::Screamer od; fo::FuzzBox fuzz; Amp amp; Cab cab; eh::Reverb rev; OctaveShift octUp, octDn, shim;
    DelayLine echo; std::array<DelayLine, 2> dly; std::array<OnePole, 2> dlyLp, dlyHp; OnePole echoLp, echoHp, shimLp; Biquad hbLow, hbHigh, upLp, dnLp, tightHp;
    float smooth = 1, env = 0, envF = 0, envS = 0, gateG = 1, pGate = 1, swellG = 1, gateLin = 0, eL = 0, eR = 0, mono = 0.5f, inPk = 0, outPk = 0, swap = 1, swap1 = 1, want = 1, dTime = 0, eTime = 0;
    float driveLevel = 1, gOpen = 1, gClose = 1, envRel = 1, monoC = 1, fAtt = 1, fRel = 1, sAtt = 1, swC = 1, dtC = 0, swellUp = 1, swellDown = 1;
    int hold = 0, holdN = 0, sinceHit = 0, ampT = 0, cabT = 0, drvT = 0;
};
} // namespace ar
