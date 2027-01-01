#pragma once
#include "../Artist.h"
#include "ArchitectsEngine.h"
inline const Binder<ar::Params>& architectsControls()
{
    static const auto b = [] {
        Binder<ar::Params> c; using P = ar::Params;
        c.sw ("octOn", "Octave On", &P::octOn);    c.num ("octMix", "Octave Mix", "MIX", &P::octMix); c.choice ("octMode", "Octave Mode", { "Up", "Down", "Both" }, &P::octMode);
        c.sw ("driveOn", "Drive On", &P::driveOn); c.num ("tight", "Drive Tight", "TIGHT", &P::tight); c.num ("drive", "Drive Amount", "DRIVE", &P::drive); c.num ("tone", "Drive Tone", "TONE", &P::tone); c.num ("level", "Drive Level", "LEVEL", &P::level); c.choice ("driveType", "Drive Type", { "Overdrive", "Fuzz" }, &P::driveType);
        c.sw ("echoOn", "Flutter On", &P::echoOn); c.num ("echoMix", "Flutter Mix", "MIX", &P::echoMix); c.num ("echoRepeat", "Flutter Repeats", "REPEATS", &P::echoRepeat); c.beats ("echoTime", "Flutter Time", { "1/16", "1/8", "1/8 dot", "1/4" }, { 0.25f, 0.5f, 0.75f, 1 }, &P::echoBeats);
        c.choice ("ampType", "Amp Channel", { "Clean", "Rhythm", "Lead" }, &P::ampType); c.num ("gain", "Amp Gain", "GAIN", &P::gain); c.num ("low", "Amp Low", "LOW", &P::low); c.num ("mid", "Amp Mid", "MID", &P::mid); c.num ("high", "Amp High", "HIGH", &P::high);
        c.num ("presence", "Amp Presence", "PRESENCE", &P::presence); c.num ("resonance", "Amp Resonance", "RESONANCE", &P::resonance);
        c.choice ("cabType", "Cab Type", { "Steel 4x12", "Open 2x12", "Off" }, &P::cabType); c.num ("mic", "Cab Mic Position", "MIC", &P::mic);
        c.sw ("delayOn", "Delay On", &P::delayOn); c.num ("delayMix", "Delay Mix", "MIX", &P::delayMix); c.num ("delayRepeat", "Delay Repeats", "REPEATS", &P::delayRepeat); c.beats ("delayTime", "Delay Time", { "1/16", "1/8", "1/8 dot", "1/4", "1/2" }, { 0.25f, 0.5f, 0.75f, 1, 2 }, &P::delayBeats);
        c.sw ("padOn", "Pad On", &P::padOn);       c.num ("padMix", "Pad Mix", "MIX", &P::padMix); c.num ("padSize", "Pad Size", "SIZE", &P::padSize); c.num ("shimmer", "Pad Shimmer", "SHIMMER", &P::shimmer); c.num ("swell", "Pad Swell", "SWELL", &P::swell);
        c.num ("output", "Output", "OUTPUT", &P::output, " dB", -24, 24);
        return c; }();
    return b;
}
inline Artist architects()
{
    auto& b = architectsControls();
    return { "architects", "Architects",
        { 0xff0f0f10, 0xff1c1c1d, 0xff151516, 0xff3b3a38, 0xff282827, 0xfff1ebdf, 0xffa8a39a, 0xff7c7871, 0xffe9dfc8, 0xffd9574a, 0xff3a3937, 0xff262625, 0xfff1ebdf, 0xff2d2c2a },
        b.defs,
        { { { "INPUT", "Aim for the band on the meter", nullptr, { "*input", "*gate" }, nullptr, 20 }, { "OCTAVE", "Shifts the whole guitar", "octOn", { "octMix" }, "octMode", 24 },
            { "DRIVE", "Overdrive tightens the amp, Fuzz tears it up", "driveOn", { "tight", "drive", "tone", "level" }, "driveType", 56 } },
          { { "AMP", "Clean, Rhythm for riffs, Lead for more gain", nullptr, { "gain", "low", "mid", "high", "presence", "resonance" }, "ampType", 74 }, { "CAB", "Mic: darker to brighter", nullptr, { "mic" }, "cabType", 24 } },
          { { "FLUTTER", "Echo in front of the amp, in song tempo", "echoOn", { "echoMix", "echoRepeat" }, "echoTime", 50, "Echo in front of the amp, at the TEMPO below" }, { "DELAY", "Ping-pong after the amp, in song tempo", "delayOn", { "delayMix", "delayRepeat" }, "delayTime", 50, "Ping-pong after the amp, at the TEMPO below" } },
          { { "PAD", "Reverb that turns the guitar into a soft backdrop", "padOn", { "padMix", "padSize", "shimmer", "swell" }, nullptr, 62 }, { "OUTPUT", "Final level", nullptr, { "output" }, nullptr, 36 } } },
        engineFor<ar::Engine> (b, [] (ar::Engine& e, const float* iL, const float* iR, float* oL, float* oR, int n, const ar::Params& p, const Tempo& t) { e.process (iL, iR, oL, oR, n, p, t.bpm); }),
        { { "octOn", "Moves the guitar an octave up or down before the distortion. Best for single notes and power chords." }, { "octMix", "Your guitar on the left, mostly the octave on the right." }, { "octMode", "Up screams, Down makes a normally tuned guitar huge, Both stacks them." },
          { "driveOn", "Pedal in front of the amp." }, { "tight", "Cuts lows before the distortion. Raise it when fast low riffs get muddy, lower it for more weight." }, { "drive", "Grit from the pedal itself. Keep it low with Overdrive and let the amp distort." }, { "tone", "Dark on the left, bright on the right." }, { "level", "How hard it pushes the amp." }, { "driveType", "Overdrive keeps riffs tight and clear. Fuzz is thick, rough and messy on purpose." },
          { "echoOn", "Echoes that go through the distortion, so they blur into what you play. For high, slow melodies." }, { "echoMix", "How loud the echoes hit the amp." }, { "echoRepeat", "How many echoes follow before they fade." }, { "echoTime", "Time between echoes, as a note length." },
          { "AMP", "The amplifier." }, { "ampType", "Clean for quiet parts, Rhythm for riffs, Lead for more gain and sustain." }, { "gain", "From cleaner to more distorted. Less gain keeps low chords clearer." }, { "low", "Amp lows." }, { "mid", "Amp middle. Less sounds scooped, more cuts through a mix." }, { "high", "Amp highs." }, { "presence", "Edge and bite at the top." }, { "resonance", "Low-end thump, like a big cabinet moving air." },
          { "CAB", "The speaker cabinet and the microphone in front of it." }, { "cabType", "Steel 4x12 is big and punchy, Open 2x12 is airy. Choose Off if you load your own cabinet impulse response after the plugin." }, { "mic", "Microphone position: edge of the speaker, dark, to its centre, bright." },
          { "delayOn", "Clear echoes that bounce between left and right, in time with the song." }, { "delayMix", "How loud the echoes are." }, { "delayRepeat", "How many echoes follow before they fade." }, { "delayTime", "Time between echoes, as a note length." },
          { "padOn", "Reverb, from a little room to a wash that sounds like a keyboard." }, { "padMix", "How much of it you hear." }, { "padSize", "Small and short on the left, large with a long tail on the right." }, { "shimmer", "Adds a glowing octave above to the reverb." }, { "swell", "Fades every note in, so you no longer hear the pick. Fully left is off." },
          { "OUTPUT", "The last stage." }, { "output", "Final volume. Changes only loudness, not tone. Each sound sets its own." } } };
}
