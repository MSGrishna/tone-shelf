#pragma once
#include "../Artist.h"
#include "JackGarrattEngine.h"
inline const Binder<fd::Params>& jackGarrattControls()
{
    static const auto b = [] {
        Binder<fd::Params> c; using P = fd::Params;
        c.sw ("compOn", "Comp On", &P::compOn);           c.num ("compAmount", "Comp Amount", "SQUEEZE", &P::compAmount); c.num ("compLevel", "Comp Level", "LEVEL", &P::compLevel, " dB", -12, 12);
        c.sw ("slapOn", "Slap On", &P::slapOn);           c.num ("slapTime", "Slap Time", "TIME", &P::slapTime, " ms", 5, 120); c.num ("slapMix", "Slap Mix", "MIX", &P::slapMix);
        c.sw ("octOn", "Octave On", &P::octOn);           c.num ("octSub", "Octave Sub", "SUB", &P::octSub); c.num ("octDry", "Octave Direct", "DIRECT", &P::octDry);
        c.sw ("driveOn", "Screamer On", &P::driveOn);     c.num ("drive", "Screamer Drive", "DRIVE", &P::drive); c.num ("tone", "Screamer Tone", "TONE", &P::tone); c.num ("level", "Screamer Level", "LEVEL", &P::level);
        c.sw ("boostOn", "Boost On", &P::boostOn);        c.num ("boostGain", "Boost Drive", "DRIVE", &P::boostGain); c.num ("boostFilter", "Boost Filter", "FILTER", &P::boostFilter); c.num ("boostLevel", "Boost Level", "LEVEL", &P::boostLevel);
        c.num ("blend", "DI / Amp Blend", "DI / AMP", &P::blend); c.num ("ampGain", "Amp Gain", "GAIN", &P::ampGain); c.num ("bass", "Amp Bass", "BASS", &P::bass); c.num ("treble", "Amp Treble", "TREBLE", &P::treble);
        c.sw ("pumpOn", "Pump On", &P::pumpOn);           c.num ("pumpDepth", "Pump Depth", "DEPTH", &P::pumpDepth); c.num ("pumpDrift", "Pump Drift", "DRIFT", &P::pumpDrift);
        c.beats ("pumpRate", "Pump Rate", { "1/8", "1/4", "1/2", "1 bar" }, { 0.5f, 1, 2, 4 }, &P::pumpBeats);
        c.sw ("revOn", "Reverb On", &P::revOn);           c.num ("revMix", "Reverb Mix", "MIX", &P::revMix); c.num ("revSize", "Reverb Size", "SIZE", &P::revSize); c.num ("revTone", "Reverb Tone", "TONE", &P::revTone);
        c.num ("output", "Output", "OUTPUT", &P::output, " dB", -24, 24);
        return c; }();
    return b;
}
inline Artist jackGarratt()
{
    auto& b = jackGarrattControls();
    return { "jack-garratt", "Jack Garratt",
        { 0xff15171c, 0xff20242c, 0xff1a1d23, 0xff39404c, 0xff20242c, 0xffece7dd, 0xff98a0ad, 0xff6f7785, 0xffff8a5c, 0xff62c4c3, 0xff343b47, 0xff262a32, 0xffece7dd, 0xff20242c },
        b.defs,
        { { { "INPUT", "Aim for the band on the meter", nullptr, { "*input", "*gate" }, nullptr, 1 }, { "COMPRESSOR", "For the wall of sound", "compOn", { "compAmount", "compLevel" }, nullptr, 1 },
            { "SLAP", "Short, dark echo", "slapOn", { "slapTime", "slapMix" }, nullptr, 1 }, { "OCTAVE", "Sub for single notes", "octOn", { "octSub", "octDry" }, nullptr, 1 } },
          { { "SCREAMER", "The base tone", "driveOn", { "drive", "tone", "level" }, nullptr, 3 }, { "FILTER DRIVE", "Boost for solos", "boostOn", { "boostGain", "boostFilter", "boostLevel" }, nullptr, 3 },
            { "DI / AMP", "Direct on the left, miked amp on the right", nullptr, { "blend", "ampGain", "bass", "treble" }, nullptr, 4 } },
          { { "PUMP", "Tempo ducking, on or off the grid", "pumpOn", { "pumpDepth", "pumpDrift" }, "pumpRate", 4, "Ducks at the TEMPO on the right" }, { "SPACE", "Digital room", "revOn", { "revMix", "revSize", "revTone" }, nullptr, 4 },
            { "OUTPUT", "Final level", nullptr, { "output" }, nullptr, 2 } } },
        engineFor<fd::Engine> (b, [] (fd::Engine& e, const float* iL, const float* iR, float* oL, float* oR, int n, const fd::Params& p, const Tempo& t)
        { e.process (iL, iR, oL, oR, n, p, { t.bpm, t.ppq, t.playing }); }) };
}
