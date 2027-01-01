#pragma once
#include "../Artist.h"
#include "PliniEngine.h"
inline const Binder<pl::Params>& pliniControls()
{
    static const auto b = [] {
        Binder<pl::Params> c; using P = pl::Params;
        c.sw ("compOn", "Comp On", &P::compOn);    c.num ("squeeze", "Comp Squeeze", "SQUEEZE", &P::squeeze); c.num ("compLevel", "Comp Level", "LEVEL", &P::compLevel, " dB", -12, 12);
        c.sw ("octOn", "Octaves On", &P::octOn);   c.num ("octUp", "Octave Up", "UP", &P::octUp); c.num ("octDown", "Octave Down", "DOWN", &P::octDown); c.choice ("octMode", "Octave Mode", { "Pedal", "Wide" }, &P::octMode);
        c.sw ("driveOn", "Drive On", &P::driveOn); c.num ("drive", "Drive Gain", "GAIN", &P::drive); c.num ("tone", "Drive Tone", "TONE", &P::tone); c.num ("level", "Drive Level", "LEVEL", &P::level); c.choice ("driveType", "Drive Type", { "Overdrive", "Fuzz" }, &P::driveType);
        c.choice ("ampType", "Amp Type", { "Clean", "Crunch", "Lead" }, &P::ampType); c.num ("ampGain", "Amp Gain", "GAIN", &P::ampGain); c.num ("bass", "Amp Bass", "BASS", &P::bass); c.num ("mid", "Amp Mid", "MID", &P::mid); c.num ("treble", "Amp Treble", "TREBLE", &P::treble);
        c.num ("presence", "Amp Presence", "PRESENCE", &P::presence); c.num ("depth", "Amp Depth", "DEPTH", &P::depth);
        c.choice ("cabType", "Cab Type", { "Open 2x12", "Tight 4x12", "Off" }, &P::cabType); c.num ("mic", "Cab Mic Position", "MIC", &P::mic);
        c.sw ("wideOn", "Wide On", &P::wideOn);    c.num ("width", "Wide Amount", "WIDTH", &P::width); c.num ("rate", "Wide Rate", "RATE", &P::rate); c.choice ("wideMode", "Wide Mode", { "Double", "Chorus" }, &P::wideMode);
        c.sw ("delayOn", "Delay On", &P::delayOn); c.num ("delayMix", "Delay Mix", "MIX", &P::delayMix); c.num ("delayRepeat", "Delay Repeats", "REPEATS", &P::delayRepeat); c.num ("delayTape", "Delay Tape", "TAPE", &P::delayTape); c.beats ("delayTime", "Delay Time", { "1/8", "1/8 dot", "1/4", "1/4 dot" }, { 0.5f, 0.75f, 1, 1.5f }, &P::delayBeats);
        c.sw ("revOn", "Reverb On", &P::revOn);    c.num ("revMix", "Reverb Mix", "MIX", &P::revMix); c.num ("revSize", "Reverb Size", "SIZE", &P::revSize); c.num ("revTone", "Reverb Tone", "TONE", &P::revTone);
        c.num ("duck", "Duck", "DUCK", &P::duck); c.num ("output", "Output", "OUTPUT", &P::output, " dB", -24, 24);
        return c; }();
    return b;
}
inline Artist plini()
{
    auto& b = pliniControls();
    return { "plini", "Plini",
        { 0xff2a2140, 0xff382d55, 0xff30274a, 0xff5c4d85, 0xff41365f, 0xfff7f0fc, 0xffc0b3d8, 0xff9a8cba, 0xffff94b8, 0xff8fd4f5, 0xff51437a, 0xff3f345e, 0xfff7f0fc, 0xff221a35 },
        b.defs,
        { { { "INPUT", "Aim for the band on the meter", nullptr, { "*input", "*gate" }, nullptr, 20 }, { "COMPRESSOR", "Evens out every note", "compOn", { "squeeze", "compLevel" }, nullptr, 20 }, { "OCTAVES", "Extra notes above and below", "octOn", { "octUp", "octDown" }, "octMode", 32 } },
          { { "DRIVE", "Overdrive or fuzz", "driveOn", { "drive", "tone", "level" }, "driveType", 36 }, { "AMP", "Clean is clear, Crunch breaks up, Lead sustains", nullptr, { "ampGain", "bass", "mid", "treble", "presence", "depth" }, "ampType", 62 } },
          { { "CAB", "Mic: darker to brighter", nullptr, { "mic" }, "cabType", 24 }, { "WIDE", "Double or chorus", "wideOn", { "width", "rate" }, "wideMode", 33 }, { "DELAY", "Wide stereo echoes, in song tempo", "delayOn", { "delayMix", "delayRepeat", "delayTape" }, "delayTime", 41, "Wide echoes, at the TEMPO below" } },
          { { "SPACE", "Reverb", "revOn", { "revMix", "revSize", "revTone" }, nullptr, 50 }, { "OUTPUT", "Clears the echoes, final level", nullptr, { "duck", "output" }, nullptr, 48 } } },
        engineFor<pl::Engine> (b, [] (pl::Engine& e, const float* iL, const float* iR, float* oL, float* oR, int n, const pl::Params& p, const Tempo& t) { e.process (iL, iR, oL, oR, n, p, t.bpm); }),
        { { "compOn", "Makes quiet notes louder and loud ones quieter, for an even sound." }, { "squeeze", "How strongly it evens out. More also gives longer sustain." }, { "compLevel", "Volume after the compressor. Turning it up also drives the following stages harder." },
          { "octOn", "Adds copies of what you play, one octave higher or lower." }, { "octUp", "How loud the higher octave is." }, { "octDown", "How loud the lower octave is. Best on single notes." }, { "octMode", "Pedal mixes both octaves in before the distortion, as one thick guitar. Wide gives the higher octave its own amp and plays it on the left and right, like extra takes. Wide needs a stereo track." },
          { "driveOn", "Pedal in front of the amp." }, { "drive", "Grit from the pedal itself." }, { "tone", "Dark on the left, bright on the right." }, { "level", "How hard it pushes the amp." }, { "driveType", "Overdrive tightens the lows and adds sustain. Fuzz is rough and buzzy, for simple riffs and big melodies." },
          { "AMP", "The amplifier." }, { "ampType", "Clean stays clear when you pick hard, Crunch breaks up when you dig in, Lead has one more gain stage for solos and heavy riffs." }, { "ampGain", "From cleaner to more distorted." }, { "bass", "Amp lows." }, { "mid", "Amp middle. Less sounds scooped, more cuts through a mix." }, { "treble", "Amp highs." }, { "presence", "Edge and bite at the top." }, { "depth", "Low-end weight, like a big cabinet moving air." },
          { "CAB", "The speaker cabinet and the microphone in front of it." }, { "cabType", "Open 2x12 is airy, Tight 4x12 is punchy. Choose Off if you load your own cabinet impulse response after the plugin." }, { "mic", "Microphone position: edge of the speaker, dark, to its centre, bright." },
          { "wideOn", "Makes one guitar sound wider. Needs a stereo track." }, { "width", "How wide." }, { "rate", "Speed of the movement." }, { "wideMode", "Double imitates extra takes on the left and right. Chorus shimmers." },
          { "delayOn", "Echoes in time with the song, slightly apart on the left and right so they sound wide." }, { "delayMix", "How loud the echoes are." }, { "delayRepeat", "How many echoes follow before they fade." }, { "delayTape", "Makes the echoes softer and a little unsteady, like a tape machine." }, { "delayTime", "Time between echoes, as a note length." },
          { "revOn", "Reverb: puts the guitar in a room." }, { "revMix", "How much room you hear." }, { "revSize", "Small and short on the left, large with a long tail on the right." }, { "revTone", "Dark tail on the left, bright on the right." },
          { "OUTPUT", "The last stage." }, { "duck", "Turns echoes and reverb down while you play and lets them bloom in the gaps, so fast notes stay clear." }, { "output", "Final volume. Changes only loudness, not tone. Each sound sets its own." } } };
}
