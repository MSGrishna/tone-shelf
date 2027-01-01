#pragma once
#include "../Artist.h"
#include "AvralizeEngine.h"
inline const Binder<eh::Params>& avralizeControls()
{
    static const auto b = [] {
        Binder<eh::Params> c; using P = eh::Params;
        c.sw ("compOn", "Comp On", &P::compOn);    c.num ("squeeze", "Comp Squeeze", "SQUEEZE", &P::squeeze); c.num ("compLevel", "Comp Level", "LEVEL", &P::compLevel, " dB", -12, 12);
        c.sw ("thumpOn", "Thump On", &P::thumpOn); c.num ("pop", "Thump Pop", "POP", &P::pop); c.num ("scoop", "Thump Scoop", "SCOOP", &P::scoop);
        c.sw ("boostOn", "Boost On", &P::boostOn); c.num ("tight", "Boost Tight", "TIGHT", &P::tight); c.num ("drive", "Boost Drive", "DRIVE", &P::drive); c.num ("tone", "Boost Tone", "TONE", &P::tone); c.num ("level", "Boost Level", "LEVEL", &P::level);
        c.choice ("ampType", "Amp Type", { "Glass", "Crunch", "Modern" }, &P::ampType); c.num ("ampGain", "Amp Gain", "GAIN", &P::ampGain); c.num ("bass", "Amp Bass", "BASS", &P::bass); c.num ("mid", "Amp Mid", "MID", &P::mid); c.num ("treble", "Amp Treble", "TREBLE", &P::treble);
        c.num ("presence", "Amp Presence", "PRESENCE", &P::presence); c.num ("depth", "Amp Depth", "DEPTH", &P::depth);
        c.choice ("cabType", "Cab Type", { "Open 2x12", "Tight 4x12", "Off" }, &P::cabType); c.num ("mic", "Cab Mic Position", "MIC", &P::mic);
        c.sw ("wideOn", "Wide On", &P::wideOn);    c.num ("width", "Wide Amount", "WIDTH", &P::width); c.num ("rate", "Wide Rate", "RATE", &P::rate); c.choice ("wideMode", "Wide Mode", { "Double", "Chorus" }, &P::wideMode);
        c.sw ("tapeOn", "Tape On", &P::tapeOn);    c.num ("wobble", "Tape Wobble", "WOBBLE", &P::wobble); c.num ("age", "Tape Age", "AGE", &P::age);
        c.sw ("pulseOn", "Pulse On", &P::pulseOn); c.num ("pulseDepth", "Pulse Depth", "DEPTH", &P::pulseDepth); c.num ("pulseLength", "Pulse Length", "LENGTH", &P::pulseLength); c.beats ("pulseRate", "Pulse Rate", { "1/16", "1/8 trip", "1/8", "1/4" }, { 0.25f, 1.0f / 3, 0.5f, 1 }, &P::pulseBeats);
        c.sw ("delayOn", "Delay On", &P::delayOn); c.num ("delayMix", "Delay Mix", "MIX", &P::delayMix); c.num ("delayRepeat", "Delay Repeats", "REPEATS", &P::delayRepeat); c.beats ("delayTime", "Delay Time", { "1/16", "1/8", "1/8 dot", "1/4" }, { 0.25f, 0.5f, 0.75f, 1 }, &P::delayBeats);
        c.sw ("revOn", "Reverb On", &P::revOn);    c.num ("revMix", "Reverb Mix", "MIX", &P::revMix); c.num ("revSize", "Reverb Size", "SIZE", &P::revSize); c.num ("revTone", "Reverb Tone", "TONE", &P::revTone);
        c.num ("output", "Output", "OUTPUT", &P::output, " dB", -24, 24);
        return c; }();
    return b;
}
inline Artist avralize()
{
    auto& b = avralizeControls();
    return { "avralize", "Avralize",
        { 0xffb9dcd9, 0xfffbf8ee, 0xffdfe9e1, 0xffa9c4bf, 0xffc3d6d1, 0xff14323a, 0xff48646a, 0xff6d8585, 0xffc8492b, 0xff14706c, 0xff1d4650, 0xff9db5b3, 0xffffffff, 0xff9cc3c0 },
        b.defs,
        { { { "INPUT", "Aim for the band on the meter", nullptr, { "*input", "*gate" }, nullptr, 20 }, { "COMPRESSOR", "Evens out every note", "compOn", { "squeeze", "compLevel" }, nullptr, 20 },
            { "THUMP", "Pick and slap attack", "thumpOn", { "pop", "scoop" }, nullptr, 20 }, { "BOOST", "Trims lows and pushes the amp", "boostOn", { "tight", "drive", "tone", "level" }, nullptr, 40 } },
          { { "AMP", "Glass is clean, Crunch breaks up, Modern is heavy", nullptr, { "ampGain", "bass", "mid", "treble", "presence", "depth" }, "ampType", 72 }, { "CAB", "Mic: darker to brighter", nullptr, { "mic" }, "cabType", 24 } },
          { { "WIDE", "Double or chorus", "wideOn", { "width", "rate" }, "wideMode", 32 }, { "TAPE", "Drifting pitch, worn sound", "tapeOn", { "wobble", "age" }, nullptr, 22 }, { "PULSE", "Chops in time with the song", "pulseOn", { "pulseDepth", "pulseLength" }, "pulseRate", 32, "Chops at the TEMPO below" } },
          { { "DELAY", "Ping-pong, in song tempo", "delayOn", { "delayMix", "delayRepeat" }, "delayTime", 34, "Ping-pong, at the TEMPO on the right" }, { "SPACE", "Reverb", "revOn", { "revMix", "revSize", "revTone" }, nullptr, 30 }, { "OUTPUT", "Final level", nullptr, { "output" }, nullptr, 20 } } },
        engineFor<eh::Engine> (b, [] (eh::Engine& e, const float* iL, const float* iR, float* oL, float* oR, int n, const eh::Params& p, const Tempo& t)
        { e.process (iL, iR, oL, oR, n, p, t.bpm, t.playing ? std::max (0.0, t.ppq) : -1.0); }) };
}
