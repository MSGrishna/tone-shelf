#pragma once
#include "../Artist.h"
#include "Ac30Engine.h"
inline const Binder<vx::Params>& ac30Controls()
{
    static const auto b = [] {
        Binder<vx::Params> c; using P = vx::Params;
        c.sw ("boostOn", "Booster On", &P::boostOn); c.num ("boost", "Booster Amount", "BOOST", &P::boost); c.choice ("range", "Booster Range", { "Treble", "Mid", "Full" }, &P::range);
        c.choice ("channel", "Input", { "Normal", "Top Boost", "Both" }, &P::channel); c.num ("normal", "Normal Volume", "NORMAL", &P::normal); c.num ("top", "Top Boost Volume", "TOP BOOST", &P::top);
        c.num ("treble", "Treble", "TREBLE", &P::treble); c.num ("bass", "Bass", "BASS", &P::bass); c.num ("cut", "Tone Cut", "TONE CUT", &P::cut); c.num ("master", "Master Volume", "MASTER", &P::master);
        c.sw ("tremOn", "Tremolo On", &P::tremOn); c.num ("speed", "Tremolo Speed", "SPEED", &P::speed, " Hz", 2, 10); c.num ("depth", "Tremolo Depth", "DEPTH", &P::depth); c.choice ("tremMode", "Tremolo Mode", { "Tremolo", "Vibrato" }, &P::tremMode);
        c.choice ("speaker", "Speakers", { "Alnico Blue", "Greenback", "Off" }, &P::speaker); c.num ("mic", "Mic Position", "MIC", &P::mic);
        c.sw ("echoOn", "Echo On", &P::echoOn); c.num ("echoMix", "Echo Mix", "MIX", &P::echoMix); c.num ("echoRepeat", "Echo Repeats", "REPEATS", &P::echoRepeat); c.beats ("echoTime", "Echo Time", { "1/16", "1/8", "1/8 dot", "1/4" }, { 0.25f, 0.5f, 0.75f, 1 }, &P::echoBeats);
        c.sw ("revOn", "Reverb On", &P::revOn); c.num ("revLevel", "Reverb Level", "LEVEL", &P::revLevel); c.num ("revTone", "Reverb Tone", "TONE", &P::revTone);
        c.num ("output", "Output", "OUTPUT", &P::output, " dB", -24, 24);
        return c; }();
    return b;
}
inline Artist ac30()
{
    auto& b = ac30Controls();
    return { "ac30", "VOX AC30",
        { 0xff1d1512, 0xff3a2019, 0xff2a1a15, 0xff6b4232, 0xff47302a, 0xfff6ead2, 0xffc9ab8c, 0xff8d7462, 0xffe0a94a, 0xff8fc7b5, 0xff120d0b, 0xff33241f, 0xfff6ead2, 0xff120d0b },
        b.defs,
        { { { "INPUT", "Aim for the band on the meter", nullptr, { "*input", "*gate" }, nullptr, 30 }, { "TREBLE BOOSTER", "Pushes the amp into singing overdrive", "boostOn", { "boost" }, "range", 30 },
            { "SPEAKERS", "Mic: darker to brighter", nullptr, { "mic" }, "speaker", 30 } },
          { { "AMP", "Pick the input on the right. Treble and Bass belong to Top Boost. Tone Cut turned up is darker", nullptr, { "normal", "top", "treble", "bass", "cut", "master" }, "channel", 100 } },
          { { "TREMOLO", "Pulsing volume or wavering pitch", "tremOn", { "speed", "depth" }, "tremMode", 32 }, { "ECHO", "Tape style, in song tempo", "echoOn", { "echoMix", "echoRepeat" }, "echoTime", 32, "Tape style, at the TEMPO below" } },
          { { "REVERB", "Spring tank", "revOn", { "revLevel", "revTone" }, nullptr, 32 }, { "OUTPUT", "Final level", nullptr, { "output" }, nullptr, 32 } } },
        engineFor<vx::Engine> (b, [] (vx::Engine& e, const float* iL, const float* iR, float* oL, float* oR, int n, const vx::Params& p, const Tempo& t) { e.process (iL, iR, oL, oR, n, p, t.bpm); }),
        { { "boostOn", "A germanium booster pedal in front of the amp. The classic partner for an AC30 that is turned up." }, { "boost", "How hard it hits the amp. More gives more distortion and sustain." }, { "range", "Treble stays clear and cutting, Mid is thicker, Full boosts everything." },
          { "SPEAKERS", "The open-backed 2x12 cabinet and the microphone in front of it." }, { "speaker", "Alnico Blue is the bright, chiming original. Greenback is warmer and smoother. Choose Off if you load your own cabinet impulse response after the plugin." }, { "mic", "Microphone position: edge of the speaker, dark, to its centre, bright." },
          { "AMP", "The amplifier. Turn the volumes up for distortion: it starts in the output valves, as on the real amp, and cleans up when you play softly." }, { "channel", "Where the guitar is plugged in. Normal is round and simple, Top Boost is bright and has more gain, Both is the old trick of linking the two with a cable." },
          { "normal", "Volume and distortion of the Normal input. Does nothing when Top Boost alone is chosen." }, { "top", "Volume and distortion of the Top Boost input. Does nothing when Normal alone is chosen." },
          { "treble", "Highs of Top Boost. Treble and Bass affect each other, and turning both up scoops out the middle." }, { "bass", "Lows of Top Boost. Turn it down if distorted chords get muddy." },
          { "cut", "Works the other way round, as on the real amp: turning it up takes highs away. It affects both inputs." }, { "master", "How hard the output valves work. Turn it down for less squeeze and a cleaner sound, then make up the loudness with OUTPUT." },
          { "tremOn", "The amp's built-in wobble." }, { "speed", "How fast it wobbles." }, { "depth", "How strong it is." }, { "tremMode", "Tremolo moves the volume. Vibrato moves the pitch, as on the early AC30s." },
          { "echoOn", "Warm echoes like an old tape machine, in time with the song. Not part of the real amp, but of many of its famous sounds." }, { "echoMix", "How loud the echoes are." }, { "echoRepeat", "How many echoes follow before they fade." }, { "echoTime", "Time between echoes, as a note length." },
          { "revOn", "Spring reverb, splashy and metallic like the real tank." }, { "revLevel", "How much reverb you hear." }, { "revTone", "Dark on the left, bright on the right." },
          { "OUTPUT", "The last stage." }, { "output", "Final volume. Changes only loudness, not tone. Each sound sets its own." } } };
}
