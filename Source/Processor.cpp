#include "Processor.h"
using namespace juce;
using APVTS = AudioProcessorValueTreeState;

String Processor::paramId (size_t a, const char* id) { return *id == '*' ? String (id + 1) : String (artists()[a].id) + "." + id; }

static void addNumber (APVTS::ParameterLayout& l, const String& id, const String& name, float lo, float hi, float def, const String& unit)
{
    const bool pc = unit == "%";             // stored 0..1, shown 0..100
    l.add (std::make_unique<AudioParameterFloat> (ParameterID (id, 1), name, NormalisableRange<float> (lo, hi), def, AudioParameterFloatAttributes()
        .withStringFromValueFunction ([pc, unit] (float v, int) { return pc ? String (roundToInt (v * 100)) + "%" : String (v, 1) + unit; })
        .withValueFromStringFunction ([pc] (const String& t) { return t.getFloatValue() * (pc ? 0.01f : 1.0f); })));
}
static void addHz (APVTS::ParameterLayout& l, const String& id, const String& name, float lo, float hi, float def, float off = 0)
{
    l.add (std::make_unique<AudioParameterFloat> (ParameterID (id, 1), name, NormalisableRange<float> (lo, hi,
            [] (float a, float b, float t) { return a * std::pow (b / a, t); }, [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); }, [] (float a, float b, float v) { return jlimit (a, b, v); }), def, AudioParameterFloatAttributes()
        .withStringFromValueFunction ([off] (float v, int) { return off > 0 && std::abs (v / off - 1) < 0.003f ? String ("Off") : v < 1000 ? String (roundToInt (v)) + " Hz" : String (v / 1000, 1) + " kHz"; })
        .withValueFromStringFunction ([off] (const String& t) { return off > 0 && t.trim().equalsIgnoreCase ("off") ? off : t.getFloatValue() * (t.containsIgnoreCase ("k") ? 1000.0f : 1.0f); })));
}
static APVTS::ParameterLayout layout()
{
    APVTS::ParameterLayout l; const Shared d;
    // The range leaves room for more artists, so automation recorded today still points at the same one later.
    l.add (std::make_unique<AudioParameterInt> (ParameterID ("artist", 1), "Artist", 0, maxArtists - 1, 0, AudioParameterIntAttributes()
        .withStringFromValueFunction ([] (int v, int) { return String (artists()[(size_t) jmin (v, (int) artists().size() - 1)].name); })
        .withValueFromStringFunction ([] (const String& t) { for (size_t i = 0; i < artists().size(); ++i) if (t.equalsIgnoreCase (artists()[i].name)) return (int) i; return t.getIntValue(); })));
    addNumber (l, "input", "Input", -24, 24, d.input, " dB"); addNumber (l, "gate", "Gate Threshold", -90, -30, d.gate, " dB");
    l.add (std::make_unique<AudioParameterChoice> (ParameterID ("humbucker", 1), "Humbucker Input", StringArray { "Off", "On" }, 0));
    addNumber (l, "tempo", "Free Tempo", 50, 200, 120, " bpm");
    auto knobs = [&l] (size_t a)
    {
        for (auto& p : artists()[a].params)
        {
            const String id = Processor::paramId (a, p.id), name = String (artists()[a].name) + ": " + p.name;
            if (p.kind == ParamDef::Number) addNumber (l, id, name, p.lo, p.hi, p.def, p.unit);
            else l.add (std::make_unique<AudioParameterChoice> (ParameterID (id, 1), name, p.items, roundToInt (p.def)));
        }
    };
    auto eq = [&l] (size_t a)
    {
        const String name = String (artists()[a].name) + ": EQ "; auto id = [a] (const char* k) { return Processor::paramId (a, k); };
        l.add (std::make_unique<AudioParameterChoice> (ParameterID (id ("eqOn"), 1), name + "On", StringArray { "Off", "On" }, 0));
        addHz (l, id ("eqLowCut"), name + "Low Cut", lowCutOff, 300, lowCutOff, lowCutOff); addHz (l, id ("eqHighCut"), name + "High Cut", 2000, highCutOff, highCutOff, highCutOff);
        for (auto& b : eqBand) addNumber (l, id (b.id), name + b.name, -eqMaxGain, eqMaxGain, 0, " dB");
        for (auto& b : eqBand) addHz (l, id (b.freqId), name + b.name + " Frequency", b.lo, b.hi, b.freq);
    };
    // Host programs may know a control by its position, so new ones only ever go at the end. Thicken and the EQ came after the first six artists.
    constexpr size_t old = 6; for (size_t a = 0; a < old; ++a) knobs (a);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID ("thick", 1), "Thicken", StringArray { "Off", "On" }, 0));
    addNumber (l, "thickDouble", "Thicken Double", 0, 1, 1, "%"); addNumber (l, "thickBass", "Thicken Bass", 0, 1, 0.5f, "%");
    for (size_t a = 0; a < old; ++a) eq (a);
    for (size_t a = old; a < artists().size(); ++a) { knobs (a); eq (a); }
    return l;
}

Processor::Processor() : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo()).withOutput ("Output", AudioChannelSet::stereo())),
    state (*this, nullptr, "ToneShelf", layout())
{
    rawArtist = state.getRawParameterValue ("artist"); rawInput = state.getRawParameterValue ("input"); rawGate = state.getRawParameterValue ("gate");
    rawHumbucker = state.getRawParameterValue ("humbucker"); rawTempo = state.getRawParameterValue ("tempo");
    rawThick = state.getRawParameterValue ("thick"); rawDouble = state.getRawParameterValue ("thickDouble"); rawBass = state.getRawParameterValue ("thickBass");
    const auto lib = updater->library();
    for (size_t a = 0; a < artists().size(); ++a)
    {
        Slot s; s.engine = artists()[a].makeEngine(); s.second = artists()[a].makeEngine(); s.values.resize (artists()[a].params.size());
        for (auto& p : artists()[a].params) s.raw.push_back (state.getRawParameterValue (paramId (a, p.id)));
        size_t k = 0; for (auto* id : { "eqOn", "eqLowCut", "eqHighCut" }) s.rawEq[k++] = state.getRawParameterValue (paramId (a, id));
        for (auto& b : eqBand) { s.rawEq[k] = state.getRawParameterValue (paramId (a, b.id)); s.rawEq[eqBands + k++] = state.getRawParameterValue (paramId (a, b.freqId)); }
        slots.push_back (std::move (s)); applySound (a, lib->sounds[a][0]);
    }
}

size_t Processor::artist() const { return (size_t) jlimit (0, (int) slots.size() - 1, roundToInt (rawArtist->load())); }
void Processor::selectArtist (size_t a) { auto* p = state.getParameter ("artist"); p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 ((float) a)); p->endChangeGesture(); }
String Processor::soundName (size_t a) const { const ScopedLock l (names); return slots[a].sound; }
EqSettings Processor::eq (size_t a) const
{
    auto& r = slots[a].rawEq; EqSettings e; e.on = r[0]->load() > 0.5f; e.lowCut = r[1]->load(); e.highCut = r[2]->load();
    for (size_t i = 0; i < eqBands; ++i) { e.gain[i] = r[3 + i]->load(); e.freq[i] = r[3 + eqBands + i]->load(); }
    return e;
}
void Processor::setEq (size_t a, const EqSettings& e)
{
    auto set = [&] (const char* id, float v) { auto* q = state.getParameter (paramId (a, id)); const float t = q->convertTo0to1 (v); if (t == q->getValue()) return; q->beginChangeGesture(); q->setValueNotifyingHost (t); q->endChangeGesture(); };
    set ("eqLowCut", e.lowCut); set ("eqHighCut", e.highCut); for (size_t i = 0; i < eqBands; ++i) { set (eqBand[i].id, e.gain[i]); set (eqBand[i].freqId, e.freq[i]); } set ("eqOn", e.on ? 1.0f : 0.0f);
}
void Processor::applySound (size_t a, const Preset& s)
{
    // Every sound remembers its own EQ. Loading the same sound again leaves the EQ alone.
    EqSettings next = eq (a);
    {
        const ScopedLock l (names); auto& t = slots[a];
        if (t.sound != s.name) { if (t.sound.isNotEmpty()) t.eqOf[t.sound] = next; const auto it = t.eqOf.find (s.name); next = it == t.eqOf.end() ? EqSettings() : it->second; t.eqOf.erase (s.name); }
        t.sound = s.name;
    }
    setEq (a, next);
    for (auto& d : artists()[a].params)
    {
        const auto it = s.values.find (d.id); auto* q = state.getParameter (paramId (a, d.id));
        q->setValueNotifyingHost (q->convertTo0to1 (it == s.values.end() ? d.def : it->second));
    }
}

bool Processor::isBusesLayoutSupported (const BusesLayout& b) const
{
    const auto in = b.getMainInputChannelSet(), out = b.getMainOutputChannelSet(); const auto m = AudioChannelSet::mono(), s = AudioChannelSet::stereo();
    return (in == m && (out == m || out == s)) || (in == s && out == s);
}
void Processor::prepareToPlay (double sr, int) { for (auto& s : slots) { s.engine->prepare (sr); s.second->prepare (sr); s.eq.prepare (sr); } thicken.prepare (sr); fadeStep = (float) (1 / (0.008 * sr)); playing = artist(); fade = 1; prepared = true; }
void Processor::reset() { if (! prepared) return; for (auto& s : slots) { s.engine->reset(); s.second->reset(); s.eq.reset(); } thicken.reset(); }

// One artist's rig. With Thicken on, a second copy of it plays the second take.
std::array<float, 2> Processor::run (Slot& s, const float* inL, const float* inR, float* l, float* r, int n, const Shared& sh, Tempo t)
{
    const bool on = rawThick->load() > 0.5f; const float dbl = on && r != nullptr ? rawDouble->load() : 0.0f, low = on ? rawBass->load() : 0.0f;
    if (! thicken.busy (dbl, low)) { thickWas = doubleWas = false; return s.engine->process (inL, inR, l, r, n, s.values.data(), sh, t); }
    if (! thickWas) thicken.reset();
    thickWas = true; std::array<float, 2> peak { 0, 0 };
    for (int i = 0; i < n;)
    {
        const int m = jmin (n - i, (int) thick::Thicken::block); const bool two = thicken.doubling (dbl);
        if (two && ! doubleWas) s.second->reset();
        doubleWas = two; thicken.listen (inL + i, inR != nullptr ? inR + i : nullptr, m, sh.input, sh.gate);
        float* q = r != nullptr ? r + i : nullptr;
        const auto pk = s.engine->process (thicken.inL.data(), inR != nullptr ? thicken.inR.data() : nullptr, l + i, q, m, s.values.data(), sh, t);
        if (two) s.second->process (thicken.second.data(), nullptr, thicken.sL.data(), thicken.sR.data(), m, s.values.data(), sh, t);
        peak[0] = jmax (peak[0], pk[0]); peak[1] = jmax (peak[1], thicken.mix (l + i, q, m, dbl, low));
        i += m; t.ppq += m * t.bpm / 60.0 / getSampleRate();
    }
    return peak;
}

void Processor::processBlock (AudioBuffer<float>& b, MidiBuffer&)
{
    ScopedNoDenormals nd;
    const int nIn = getTotalNumInputChannels(), nOut = getTotalNumOutputChannels(), n = b.getNumSamples();
    if (n == 0 || nIn == 0 || nOut == 0 || ! prepared) return;
    const Shared sh { rawInput->load(), rawGate->load(), rawHumbucker->load() > 0.5f };
    Tempo t; t.bpm = rawTempo->load();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto q = pos->getBpm(); q && *q > 0) t.bpm = *q;
            if (auto q = pos->getPpqPosition(); q && pos->getIsPlaying()) { t.ppq = *q; t.playing = true; }
        }
    const bool tune = tuning.load();
    if (tune) { const float* l = b.getReadPointer (0); const float* r = nIn > 1 ? b.getReadPointer (1) : l; for (int i = 0; i < n; ++i) tuner.push (0.5f * (l[i] + r[i])); }
    const size_t want = artist();
    for (int i = 0; i < n;)
    {
        // Changing artist fades the old sound out and the new one in, 8 ms each. Only the selected engine runs.
        const float target = want == playing ? 1.0f : 0.0f;
        const int m = fade == target ? n - i : jlimit (1, n - i, (int) std::ceil (std::abs (target - fade) / fadeStep));
        auto& s = slots[playing]; for (size_t k = 0; k < s.raw.size(); ++k) s.values[k] = s.raw[k]->load();
        float* l = b.getWritePointer (0, i); float* r = nOut > 1 ? b.getWritePointer (1, i) : nullptr;
        auto pk = run (s, l, nIn > 1 ? b.getReadPointer (1, i) : nullptr, l, r, m, sh, t);
        if (listening.load()) for (int k = 0; k < m; ++k) { heard[0].push (l[k]); heard[1].push (r ? r[k] : l[k]); }
        if (const float out = s.eq.process (l, r, m, eq (playing)); out >= 0) pk[1] = out;
        for (size_t k = 0; k < 2; ++k) if (pk[k] > level[k].load()) level[k] = pk[k];
        if (fade != target)
            for (int k = 0; k < m; ++k) { fade += jlimit (-fadeStep, fadeStep, target - fade); l[k] *= fade; if (r) r[k] *= fade; }
        if (std::abs (target - fade) < 1e-5f) fade = target;
        if (target == 0 && fade == 0) { playing = want; slots[playing].engine->reset(); slots[playing].second->reset(); slots[playing].eq.reset(); thicken.reset(); }
        i += m; t.ppq += m * t.bpm / 60.0 / getSampleRate();
    }
    const float open = tune && tunerMutes.load() && ! isNonRealtime() ? 0.0f : 1.0f;    // never silences a render
    if (open == 0 && mute == 0) level[1] = 0;
    if (mute != 1 || open != 1)
        for (int i = 0; i < n; ++i) { mute += jlimit (-fadeStep, fadeStep, open - mute); for (int c = 0; c < nOut; ++c) b.getWritePointer (c)[i] *= mute; }
}

void Processor::getStateInformation (MemoryBlock& m)
{
    auto v = state.copyState(); v.setProperty ("scale", scale.load(), nullptr); v.setProperty ("version", TS_VERSION, nullptr);
    for (size_t a = 0; a < slots.size(); ++a) v.setProperty (Identifier ("sound." + String (artists()[a].id)), soundName (a), nullptr);
    {
        const ScopedLock l (names);
        for (size_t a = 0; a < slots.size(); ++a) for (auto& [sound, e] : slots[a].eqOf) if (e != EqSettings())
        {
            ValueTree t ("EQ"); t.setProperty ("artist", artists()[a].id, nullptr); t.setProperty ("sound", sound, nullptr); t.setProperty ("on", e.on, nullptr); t.setProperty ("lowCut", e.lowCut, nullptr); t.setProperty ("highCut", e.highCut, nullptr);
            for (size_t i = 0; i < eqBands; ++i) { t.setProperty (eqBand[i].id, e.gain[i], nullptr); t.setProperty (eqBand[i].freqId, e.freq[i], nullptr); }
            v.appendChild (t, nullptr);
        }
    }
    if (auto x = v.createXml()) copyXmlToBinary (*x, m);
}
void Processor::setStateInformation (const void* d, int n)
{
    auto x = getXmlFromBinary (d, n); if (! x || ! x->hasTagName (state.state.getType())) return;
    auto v = ValueTree::fromXml (*x); scale = jlimit (0.6f, 2.0f, (float) v.getProperty ("scale", 1.0f));
    {
        const ScopedLock l (names);
        for (size_t a = 0; a < slots.size(); ++a) if (const Identifier id ("sound." + String (artists()[a].id)); v.hasProperty (id)) slots[a].sound = v[id].toString();
        for (auto& s : slots) s.eqOf.clear();
        for (int k = v.getNumChildren(); --k >= 0;) if (const auto t = v.getChild (k); t.hasType ("EQ"))
        {
            EqSettings e; auto num = [&t] (const char* id, float lo, float hi, float def) { const float x = t.getProperty (id, def); return std::isfinite (x) ? jlimit (lo, hi, x) : def; };
            e.on = t["on"]; e.lowCut = num ("lowCut", lowCutOff, 300, lowCutOff); e.highCut = num ("highCut", 2000, highCutOff, highCutOff);
            for (size_t i = 0; i < eqBands; ++i) { auto& b = eqBand[i]; e.gain[i] = num (b.id, -eqMaxGain, eqMaxGain, 0); e.freq[i] = num (b.freqId, b.lo, b.hi, b.freq); }
            for (size_t a = 0; a < slots.size(); ++a) if (t["artist"].toString() == artists()[a].id) slots[a].eqOf[t["sound"].toString()] = e;
            v.removeChild (k, nullptr);
        }
    }
    state.replaceState (v);
    // a project from before an artist was added starts that artist on its first sound
    const auto lib = updater->library(); for (size_t a = 0; a < slots.size(); ++a) if (! v.hasProperty (Identifier ("sound." + String (artists()[a].id)))) applySound (a, lib->sounds[a][0]);
}
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
