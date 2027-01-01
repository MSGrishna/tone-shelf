#pragma once
#include "../Artist.h"
#include "BillyTalentEngine.h"
inline const Binder<bt::Params>& billyTalentControls()
{
    static const auto b = [] {
        Binder<bt::Params> c; using P = bt::Params;
        c.sw ("fuzzOn", "Fuzz On", &P::fuzzOn);    c.num ("fuzz", "Fuzz Amount", "FUZZ", &P::fuzz); c.num ("wool", "Fuzz Wool", "WOOL", &P::wool); c.num ("octave", "Fuzz Octave", "OCTAVE", &P::octave); c.num ("fuzzLevel", "Fuzz Level", "LEVEL", &P::fuzzLevel); c.choice ("octMode", "Fuzz Octave Mode", { "Down", "Up" }, &P::octMode);
        c.sw ("driveOn", "Drive On", &P::driveOn); c.num ("drive", "Drive Amount", "DRIVE", &P::drive); c.num ("tone", "Drive Tone", "TONE", &P::tone); c.num ("level", "Drive Level", "LEVEL", &P::level); c.choice ("driveType", "Drive Type", { "Open", "Squashed" }, &P::driveType);
        c.choice ("ampType", "Amp Type", { "Blonde", "Custom" }, &P::ampType); c.num ("gain", "Amp Gain", "GAIN", &P::gain); c.num ("bass", "Amp Bass", "BASS", &P::bass); c.num ("mid", "Amp Mid", "MID", &P::mid); c.num ("treble", "Amp Treble", "TREBLE", &P::treble);
        c.num ("bite", "Amp Bite", "BITE", &P::bite); c.num ("push", "Amp Push", "PUSH", &P::push);
        c.choice ("cabType", "Cab Type", { "Closed 4x12", "Open 2x12", "Off" }, &P::cabType); c.num ("mic", "Cab Mic Position", "MIC", &P::mic);
        c.sw ("bodyOn", "Body On", &P::bodyOn);    c.num ("body", "Body Blend", "BLEND", &P::body); c.num ("bodyGain", "Body Gain", "GAIN", &P::bodyGain); c.num ("bodyTone", "Body Tone", "TONE", &P::bodyTone);
        c.sw ("tremOn", "Tremolo On", &P::tremOn); c.num ("speed", "Tremolo Speed", "SPEED", &P::speed, " Hz", 1, 10); c.num ("depth", "Tremolo Depth", "DEPTH", &P::depth);
        c.sw ("delayOn", "Delay On", &P::delayOn); c.num ("delayMix", "Delay Mix", "MIX", &P::delayMix); c.num ("delayRepeat", "Delay Repeats", "REPEATS", &P::delayRepeat); c.beats ("delayTime", "Delay Time", { "1/16", "1/8", "1/8 dot", "1/4" }, { 0.25f, 0.5f, 0.75f, 1 }, &P::delayBeats);
        c.sw ("revOn", "Reverb On", &P::revOn);    c.num ("revMix", "Reverb Mix", "MIX", &P::revMix); c.num ("revSize", "Reverb Size", "SIZE", &P::revSize); c.num ("revTone", "Reverb Tone", "TONE", &P::revTone);
        c.num ("output", "Output", "OUTPUT", &P::output, " dB", -24, 24);
        return c; }();
    return b;
}
inline Artist billyTalent()
{
    auto& b = billyTalentControls();
    return { "billy-talent", "Billy Talent",
        { 0xff2a0d11, 0xff3d151a, 0xff321116, 0xff74323a, 0xff542229, 0xfffbeee6, 0xffd3aea8, 0xffa88480, 0xffff4b46, 0xfff2c14e, 0xff160608, 0xff3a181c, 0xfffbeee6, 0xff5c2229 },
        b.defs,
        { { { "INPUT", "Aim for the band on the meter", nullptr, { "*input", "*gate" }, nullptr, 20 }, { "FUZZ", "Huge and ragged, with an octave", "fuzzOn", { "fuzz", "wool", "octave", "fuzzLevel" }, "octMode", 47 },
            { "DRIVE", "Lifts riffs and solos", "driveOn", { "drive", "tone", "level" }, "driveType", 39 } },
          { { "AMP", "Blonde is clean and round, Custom is bright and punchy", nullptr, { "gain", "bass", "mid", "treble", "bite", "push" }, "ampType", 74 }, { "CAB", "Mic: darker to brighter", nullptr, { "mic" }, "cabType", 24 } },
          { { "BODY", "A second, thicker amp under the first", "bodyOn", { "body", "bodyGain", "bodyTone" }, nullptr, 50 }, { "TREMOLO", "The volume sways", "tremOn", { "speed", "depth" }, nullptr, 36 } },
          { { "DELAY", "Ping-pong, in song tempo", "delayOn", { "delayMix", "delayRepeat" }, "delayTime", 34, "Ping-pong, at the TEMPO on the right" }, { "ROOM", "Reverb", "revOn", { "revMix", "revSize", "revTone" }, nullptr, 30 }, { "OUTPUT", "Final level", nullptr, { "output" }, nullptr, 20 } } },
        engineFor<bt::Engine> (b, [] (bt::Engine& e, const float* iL, const float* iR, float* oL, float* oR, int n, const bt::Params& p, const Tempo& t) { e.process (iL, iR, oL, oR, n, p, t.bpm); }),
        { { "fuzzOn", "Bass-heavy fuzz pedal in front of everything. For single-note riffs." }, { "fuzz", "How torn up it gets." }, { "wool", "Thin and nasal on the left, thick and woolly on the right." }, { "octave", "Adds a second voice an octave away. Play one note at a time; chords confuse it." }, { "fuzzLevel", "How hard the fuzz hits the amp." }, { "octMode", "Down sounds like a bass joins in, Up adds a scream on top." },
          { "driveOn", "Overdrive pedal in front of the amp." }, { "drive", "Grit from the pedal itself." }, { "tone", "Dark on the left, bright on the right." }, { "level", "How hard it pushes the amp." }, { "driveType", "Open keeps your clean guitar underneath, so chords stay clear. Squashed compresses first, for solos that sing." },
          { "AMP", "The main amplifier." }, { "ampType", "Blonde is an old American combo for clean parts. Custom is the punchy main sound." }, { "gain", "From cleaner to more distorted. Keep it moderate so every string in a chord stays audible." }, { "bass", "Amp lows." }, { "mid", "Amp middle. Less sounds scooped, more cuts through a mix." }, { "treble", "Amp highs. This style likes plenty." }, { "bite", "Edge at the very top." }, { "push", "How loud the amp is cranked. More gives punch and squeeze instead of fizz." },
          { "CAB", "The speaker cabinet and the microphone in front of it." }, { "cabType", "Closed 4x12 is punchy, Open 2x12 is airy. Choose Off if you load your own cabinet impulse response after the plugin." }, { "mic", "Microphone position: edge of the speaker, dark, to its centre, bright." },
          { "bodyOn", "A second amp playing along, for lows and lower mids. The first one keeps the attack." }, { "body", "How much of the second amp you hear." }, { "bodyGain", "Distortion of the second amp." }, { "bodyTone", "Only weight on the left, more growl on the right." },
          { "tremOn", "Volume goes up and down in waves, as on old amps." }, { "speed", "How fast." }, { "depth", "How strong." },
          { "delayOn", "Echoes that bounce between left and right, in time with the song." }, { "delayMix", "How loud the echoes are." }, { "delayRepeat", "How many echoes follow before they fade." }, { "delayTime", "Time between echoes, as a note length." },
          { "revOn", "Reverb: puts the guitar in a room." }, { "revMix", "How much room you hear." }, { "revSize", "Small and short on the left, large with a long tail on the right." }, { "revTone", "Dark tail on the left, bright on the right." },
          { "OUTPUT", "The last stage." }, { "output", "Final volume. Changes only loudness, not tone. Each sound sets its own." } } };
}
