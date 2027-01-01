#pragma once
#include "../Artist.h"
#include "PolyphiaEngine.h"
inline const Binder<fo::Params>& polyphiaControls()
{
    static const auto b = [] {
        Binder<fo::Params> c; using P = fo::Params;
        c.sw ("compOn", "Comp On", &P::compOn);     c.num ("squeeze", "Comp Squeeze", "SQUEEZE", &P::squeeze); c.num ("compLevel", "Comp Level", "LEVEL", &P::compLevel, " dB", -12, 12);
        c.sw ("twangOn", "Twang On", &P::twangOn);  c.num ("quack", "Quack", "QUACK", &P::quack); c.num ("snap", "Snap", "SNAP", &P::snap);
        c.sw ("voiceOn", "Voices On", &P::voiceOn); c.num ("voiceMix", "Voices Mix", "MIX", &P::voiceMix); c.num ("vowel", "Voices Vowel", "VOWEL", &P::vowel); c.choice ("voiceSet", "Voices Set", { "Octave", "5th + 8ve", "8ve - / +", "4th + 8ve" }, &P::voiceSet);
        c.sw ("driveOn", "Drive On", &P::driveOn);  c.num ("drive", "Drive Gain", "GAIN", &P::drive); c.num ("tone", "Drive Tone", "TONE", &P::tone); c.num ("level", "Drive Level", "LEVEL", &P::level); c.choice ("driveType", "Drive Type", { "Overdrive", "Distortion", "Fuzz" }, &P::driveType);
        c.choice ("ampType", "Amp Type", { "Boutique", "Orange" }, &P::ampType); c.num ("ampGain", "Amp Gain", "GAIN", &P::ampGain); c.num ("bass", "Amp Bass", "BASS", &P::bass); c.num ("mid", "Amp Mid", "MID", &P::mid); c.num ("treble", "Amp Treble", "TREBLE", &P::treble); c.num ("sparkle", "Sparkle", "SPARKLE", &P::sparkle);
        c.sw ("wideOn", "Wide On", &P::wideOn);     c.num ("width", "Wide Amount", "WIDTH", &P::width); c.num ("rate", "Wide Rate", "RATE", &P::rate);
        c.sw ("delayOn", "Delay On", &P::delayOn);  c.num ("delayMix", "Delay Mix", "MIX", &P::delayMix); c.num ("delayRepeat", "Delay Repeats", "REPEATS", &P::delayRepeat); c.beats ("delayTime", "Delay Time", { "1/16", "1/8", "1/8 dot", "1/4" }, { 0.25f, 0.5f, 0.75f, 1 }, &P::delayBeats);
        c.sw ("revOn", "Reverb On", &P::revOn);     c.num ("revMix", "Reverb Mix", "MIX", &P::revMix); c.num ("revSize", "Reverb Size", "SIZE", &P::revSize); c.num ("revTone", "Reverb Tone", "TONE", &P::revTone);
        c.num ("output", "Output", "OUTPUT", &P::output, " dB", -24, 24);
        return c; }();
    return b;
}
inline Artist polyphia()
{
    auto& b = polyphiaControls();
    return { "polyphia", "Polyphia",
        { 0xffdfe3e8, 0xfffbfcfd, 0xffe8ebef, 0xffbcc4ce, 0xffd3d9e0, 0xff171b26, 0xff566070, 0xff8791a0, 0xff2b46d9, 0xff12805c, 0xff232938, 0xffaab2be, 0xffffffff, 0xffc9d0d9 },
        b.defs,
        { { { "INPUT", "Aim for the band on the meter", nullptr, { "*input", "*gate" }, nullptr, 20 }, { "COMPRESSOR", "Evens out every note", "compOn", { "squeeze", "compLevel" }, nullptr, 20 },
            { "TWANG", "Two-pickup quack, pick attack", "twangOn", { "quack", "snap" }, nullptr, 20 }, { "VOICES", "Vocal harmony", "voiceOn", { "voiceMix", "vowel" }, "voiceSet", 30 } },
          { { "DRIVE", "Three kinds of dirt", "driveOn", { "drive", "tone", "level" }, "driveType", 38 }, { "AMP", "Boutique for cleans, Orange for gain", nullptr, { "ampGain", "bass", "mid", "treble", "sparkle" }, "ampType", 54 } },
          { { "WIDE", "Stereo spread", "wideOn", { "width", "rate" }, nullptr, 18 }, { "DELAY", "Ping-pong, in song tempo", "delayOn", { "delayMix", "delayRepeat" }, "delayTime", 29, "Ping-pong, at the TEMPO on the right" },
            { "SPACE", "Reverb", "revOn", { "revMix", "revSize", "revTone" }, nullptr, 25 }, { "OUTPUT", "Final level", nullptr, { "output" }, nullptr, 18 } } },
        engineFor<fo::Engine> (b, [] (fo::Engine& e, const float* iL, const float* iR, float* oL, float* oR, int n, const fo::Params& p, const Tempo& t)
        { e.process (iL, iR, oL, oR, n, p, t.bpm); }),
        { { "compOn", "Makes quiet notes louder and loud ones quieter, for an even sound." }, { "squeeze", "How strongly it evens out. More also gives longer sustain." }, { "compLevel", "Volume after the compressor. Turning it up also drives the following stages harder." },
          { "twangOn", "Makes the guitar brighter, thinner and snappier, like two pickups at once." }, { "quack", "Takes out body and adds bite." }, { "snap", "Makes the pick attack jump out." },
          { "voiceOn", "Adds two higher or lower copies that sound like sung vowels. Best on single notes; full chords get blurry." }, { "voiceMix", "How loud the voices are." }, { "vowel", "Vowel shape: oo on the left, ah in the middle, ee on the right." }, { "voiceSet", "Which notes are added: an octave up, a fifth and an octave, an octave below and above, or a fourth and an octave." },
          { "driveOn", "Distortion pedal in front of the amp." }, { "drive", "Amount of distortion." }, { "tone", "Dark on the left, bright on the right." }, { "level", "Pedal volume. More also pushes the amp harder." }, { "driveType", "Overdrive is smooth, Distortion is tight and hard, Fuzz is thick and buzzy." },
          { "AMP", "The amplifier and its speaker." }, { "ampType", "Boutique is clean and bright. Orange is thick with far more gain." }, { "ampGain", "From clean to distorted." }, { "bass", "Amp lows." }, { "mid", "Amp middle. Less sounds scooped, more cuts through a mix." }, { "treble", "Amp highs." }, { "sparkle", "Air at the very top, after the amp. About 35% is neutral." },
          { "wideOn", "Spreads the guitar across left and right." }, { "width", "How wide and how thick." }, { "rate", "Speed of the movement. Slow is subtle, fast wobbles." },
          { "delayOn", "Echoes that bounce between left and right, in time with the song." }, { "delayMix", "How loud the echoes are." }, { "delayRepeat", "How many echoes follow before they fade." }, { "delayTime", "Time between echoes, as a note length." },
          { "revOn", "Reverb: puts the guitar in a room." }, { "revMix", "How much room you hear." }, { "revSize", "Small and short on the left, large with a long tail on the right." }, { "revTone", "Dark tail on the left, bright on the right." },
          { "OUTPUT", "The last stage." }, { "output", "Final volume. Changes only loudness, not tone. Each sound sets its own." } } };
}
