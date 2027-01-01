// What the plugin needs to know about one artist: controls, window layout, colours and sound engine.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

struct Tempo { double bpm = 120, ppq = 0; bool playing = false; };
struct Shared { float input = 0, gate = -70; bool humbucker = false; };   // the player's setup: the same for every artist

struct ParamDef
{
    enum Kind { Number, Switch, Choice };
    const char* id; const char* name; const char* label; Kind kind; float lo, hi, def; const char* unit; juce::StringArray items;
};
// Knob ids starting with "*" are shared controls. tempoNote replaces the subtitle in the app, which has no host tempo.
struct SectionDef { const char* title; const char* subtitle; const char* switchId; std::vector<const char*> knobs; const char* choiceId; int weight; const char* tempoNote = nullptr; };
// What a control does, in the player's words. A section is found by its switch id, or by its title when it has no switch.
using Help = std::vector<std::pair<const char*, const char*>>;
struct Theme { juce::uint32 bg, panel, off, line, offLine, text, dim, offText, accent, cool, knob, knobOff, pointer, track; };

struct ArtistEngine
{
    virtual ~ArtistEngine() = default;
    virtual void prepare (double sampleRate) = 0;
    virtual void reset() = 0;
    // values: one per ParamDef, in order. Returns the input and output peaks. Called on the audio thread.
    virtual std::array<float, 2> process (const float* inL, const float* inR, float* outL, float* outR, int n, const float* values, const Shared&, const Tempo&) = 0;
};

struct Artist
{
    const char* id; const char* name; Theme theme;
    std::vector<ParamDef> params; std::vector<std::vector<SectionDef>> rows;
    std::function<std::unique_ptr<ArtistEngine>()> makeEngine; Help help;
};

// Projects store the artist by position: add new artists at the end and never reorder.
constexpr int maxArtists = 32;
const std::vector<Artist>& artists();
juce::String helpFor (size_t artist, const juce::String& id);   // also knows the shared controls, "*input" and so on

// Ties each control to a field of the engine's own Params struct.
template <class P> struct Binder
{
    std::vector<ParamDef> defs; std::vector<std::function<void (P&, float)>> set; std::vector<std::function<float (const P&)>> get;
    void num (const char* id, const char* name, const char* label, float P::* f, const char* unit = "%", float lo = 0, float hi = 1)
    { defs.push_back ({ id, name, label, ParamDef::Number, lo, hi, P().*f, unit, {} }); set.push_back ([f] (P& p, float v) { p.*f = v; }); get.push_back ([f] (const P& p) { return p.*f; }); }
    void sw (const char* id, const char* name, bool P::* f)
    { defs.push_back ({ id, name, "", ParamDef::Switch, 0, 1, P().*f ? 1.0f : 0.0f, "", { "Off", "On" } }); set.push_back ([f] (P& p, float v) { p.*f = v > 0.5f; }); get.push_back ([f] (const P& p) { return p.*f ? 1.0f : 0.0f; }); }
    void choice (const char* id, const char* name, juce::StringArray items, int P::* f)
    { defs.push_back ({ id, name, "", ParamDef::Choice, 0, (float) items.size() - 1, (float) (P().*f), "", items }); set.push_back ([f] (P& p, float v) { p.*f = juce::roundToInt (v); }); get.push_back ([f] (const P& p) { return (float) (p.*f); }); }
    void beats (const char* id, const char* name, juce::StringArray items, std::vector<float> table, float P::* f)   // note lengths, in quarter notes
    {
        auto find = [table, f] (const P& p) { int k = 0; for (size_t i = 0; i < table.size(); ++i) if (std::abs (table[i] - p.*f) < 0.01f) k = (int) i; return (float) k; };
        defs.push_back ({ id, name, "", ParamDef::Choice, 0, (float) items.size() - 1, find (P()), "", items });
        set.push_back ([table, f] (P& p, float v) { p.*f = table[(size_t) juce::jlimit (0, (int) table.size() - 1, juce::roundToInt (v))]; }); get.push_back (find);
    }
};

template <class P, class E, class Run> struct BoundEngine : ArtistEngine
{
    BoundEngine (const Binder<P>& b, Run r) : bind (b), run (r) {}
    void prepare (double sr) override { engine.prepare (sr); }
    void reset() override { engine.reset(); }
    std::array<float, 2> process (const float* inL, const float* inR, float* outL, float* outR, int n, const float* v, const Shared& s, const Tempo& t) override
    {
        P p; p.input = s.input; p.gate = s.gate; p.humbucker = s.humbucker;
        for (size_t i = 0; i < bind.set.size(); ++i) bind.set[i] (p, v[i]);
        run (engine, inL, inR, outL, outR, n, p, t); return engine.meter;
    }
    const Binder<P>& bind; Run run; E engine;
};
template <class E, class P, class Run> std::function<std::unique_ptr<ArtistEngine>()> engineFor (const Binder<P>& b, Run r)
{ return [&b, r] { return std::unique_ptr<ArtistEngine> (new BoundEngine<P, E, Run> (b, r)); }; }
