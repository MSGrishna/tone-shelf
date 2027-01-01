// Checks the whole plugin without a DAW. "tests" runs the checks; "tests wav <folder>" also writes every sound; "tests shot <folder>" draws the window;
// "tests update" runs a real update against TS_UPDATE_URL.
#include "Processor.h"
#include "artists/PolyphiaEngine.h"   // for its filters
#include <iostream>
using namespace juce; using Buf = AudioBuffer<float>;
AudioProcessor* JUCE_CALLTYPE createPluginFilter();
static int fails = 0;
static void check (bool ok, const String& what) { if (! ok) ++fails; std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl; }

// Plucked string: Karplus-Strong with the 6 dB/octave tilt, pick position and coil resonance of a real pickup
static void pluck (Buf& o, double fs, double t, double f, double dur, float amp)
{
    const double per = fs / f - 0.5; const int n = (int) per; std::vector<float> d ((size_t) n), y; Random r ((int) (f * 977 + t * 131));
    const float ex = (float) (1 - std::exp (-2 * MathConstants<double>::pi * jmax (150.0, 2 * f) / fs)); float lp = 0, pr = 0; for (auto& x : d) { lp += ex * (r.nextFloat() * 2 - 1 - lp); x = lp; }
    const int N = (int) (dur * fs), s0 = (int) (t * fs), c1 = (int) (n * 0.13), c2 = (int) (n * 0.22); int w = 0;
    for (int i = 0; i < N; ++i) { const float x = d[(size_t) w]; d[(size_t) w] = 0.498f * (x + pr); pr = x; w = (w + 1) % n; y.push_back (x); }
    auto g = [&] (int k) { return k >= 0 ? y[(size_t) k] : 0.0f; };
    for (int i = 0; i < N && s0 + i < o.getNumSamples(); ++i) o.getWritePointer (0)[s0 + i] += amp * jmin (1.0f, (float) (N - i) / (float) (0.02 * fs)) * (g (i) - g (i - c1) + 0.7f * (g (i - c2) - g (i - c1 - c2)));
}
static Buf guitar (double fs, bool heavy)
{
    Buf o (1, (int) (fs * 6)); o.clear();
    if (heavy) { const char* pat = "x.xx.x..xx.x.xx."; for (int i = 0; i < 16; ++i) if (pat[i] == 'x') pluck (o, fs, i * 0.125, 73.42, 0.1, 0.22f); for (double m : { 1.0, 1.5, 2.0 }) pluck (o, fs, 2.2, 73.42 * m, 3, 0.12f); }
    else { int k = 0; for (double f : { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 }) pluck (o, fs, 0.012 * k++, f, 1.5, 0.1f); k = 0; for (double f : { 110.0, 164.8, 220.0, 277.2, 329.6 }) pluck (o, fs, 1.6 + 0.012 * k++, f, 1.5, 0.1f);
           k = 0; for (double f : { 329.6, 392.0, 440.0, 493.9, 587.3, 440.0 }) pluck (o, fs, 3.3 + 0.28 * k++, f, 0.9, 0.22f); }
    fo::Biquad b; b.set (fo::Biquad::LP, 3600, 1.3, 0, fs); auto* x = o.getWritePointer (0); for (int i = 0; i < o.getNumSamples(); ++i) x[i] = b (x[i]);
    o.applyGain (0.25f / o.getMagnitude (0, o.getNumSamples())); return o;
}
static Buf play (AudioProcessor& p, const Buf& in, double fs, int block, std::function<void (int)> each = {})
{
    p.setPlayConfigDetails (2, 2, fs, block); p.prepareToPlay (fs, block); Buf out (2, in.getNumSamples()); MidiBuffer m;
    for (int i = 0; i < in.getNumSamples(); i += block)
    {
        const int n = jmin (block, in.getNumSamples() - i); if (each) each (i);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, i, in, 0, i, n);
        float* q[] = { out.getWritePointer (0, i), out.getWritePointer (1, i) }; Buf b (q, 2, n); p.processBlock (b, m);
    }
    return out;
}
static double loud (const Buf& o, double fs)   // K-weighted
{ double e = 0; for (int c = 0; c < 2; ++c) { fo::Biquad h, s; h.set (fo::Biquad::HP, 60, .5, 0, fs); s.set (fo::Biquad::HighShelf, 1700, .7, 4, fs); for (int i = 0; i < o.getNumSamples(); ++i) { const double v = s (h (o.getSample (c, i))); e += v * v; } } return 10 * std::log10 (e / 2 / o.getNumSamples() + 1e-20); }
static float worstStep (const Buf& o, int a, int b) { float m = 0; for (int i = a; i < b; ++i) m = jmax (m, std::abs (o.getSample (0, i) - 2 * o.getSample (0, i - 1) + o.getSample (0, i - 2))); return m; }

static int updateTest()
{
    SharedResourcePointer<Updater> u; auto wait = [&] { for (int i = 0; i < 1200; ++i) { MessageManager::getInstance()->runDispatchLoopUntil (50); const auto s = u->status().state; if (s != Updater::Checking && s != Updater::Installing) break; } };
    u->check(); wait(); auto s = u->status(); std::cout << "check: state " << s.state << " version " << s.version << " sounds " << u->library()->revision << " " << s.message << std::endl;
    if (s.state == Updater::Available) { u->install(); wait(); s = u->status(); std::cout << "install: state " << s.state << " " << s.message << std::endl; }
    return 0;
}
int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui; const String mode (argc > 1 ? argv[1] : ""); const File dir (argc > 2 ? File::getCurrentWorkingDirectory().getChildFile (argv[2]) : File());
    if (mode == "update") return updateTest();
    const double fs = 48000; std::unique_ptr<AudioProcessor> base (createPluginFilter()); auto& p = dynamic_cast<Processor&> (*base); const auto lib = p.updater->library();
    if (mode == "shot")
    {
        for (size_t a = 0; a < artists().size(); ++a)
        {
            p.selectArtist (a); std::unique_ptr<AudioProcessorEditor> e (p.createEditor());
            MessageManager::getInstance()->runDispatchLoopUntil (150);
            if (argc > 3 && String (argv[3]) == "help")
                for (auto* c : e->getChildComponent (0)->getChildren()) if (auto* b = dynamic_cast<TextButton*> (c); b != nullptr && b->getButtonText() == "Help") b->onClick();
            if (argc > 3 && String (argv[3]) == "tuner" && a < 2)   // with the tuner open on a slightly flat A2
            {
                for (auto* c : e->getChildComponent (0)->getChildren()) if (auto* b = dynamic_cast<TextButton*> (c); b != nullptr && b->getButtonText() == "Tuner") b->onClick();
                Buf s (1, 48000); for (int i = 0; i < 48000; ++i) s.setSample (0, i, 0.1f * (float) std::sin (2 * MathConstants<double>::pi * (a == 0 ? 109.2 : 146.85) * i / fs)); play (p, s, fs, 256); MessageManager::getInstance()->runDispatchLoopUntil (400);
            }
            FileOutputStream f (dir.getChildFile (String (artists()[a].id) + ".png")); f.setPosition (0); f.truncate(); PNGImageFormat().writeImageToStream (e->createComponentSnapshot (e->getLocalBounds()), f);
        }
        return 0;
    }
    const Buf clean = guitar (fs, false), heavy = guitar (fs, true); double lo = 99, hi = -99;
    for (size_t a = 0; a < artists().size(); ++a)
        for (auto& s : lib->sounds[a])
        {
            p.selectArtist (a); p.applySound (a, s); const bool h = s.name.contains ("Heavy");
            const auto t0 = Time::getMillisecondCounterHiRes(); const Buf o = play (p, h ? heavy : clean, fs, 256); const double cpu = (Time::getMillisecondCounterHiRes() - t0) / 60, l = loud (o, fs), pk = o.getMagnitude (0, o.getNumSamples());
            if (! h) { lo = jmin (lo, l); hi = jmax (hi, l); }
            check (std::isfinite (l) && pk <= 1 && l > -40 && cpu < 30, String (artists()[a].name) + " / " + s.name + ": loudness " + String (l, 1) + " dB, peak " + String (pk, 2) + ", cpu " + String (cpu, 1) + "%");
            if (mode == "wav") { WavAudioFormat w; auto f = dir.getChildFile (String (artists()[a].name) + " - " + s.name + ".wav"); f.deleteFile(); std::unique_ptr<AudioFormatWriter> k (w.createWriterFor (new FileOutputStream (f), fs, 2, 24, {}, 0)); k->writeFromAudioSampleBuffer (o, 0, o.getNumSamples()); }
        }
    check (hi - lo < 4, "loudness spread of all sounds on the same playing: " + String (hi - lo, 1) + " dB");

    { // changing artist while a note rings must not click
        Buf s (1, (int) fs * 3); for (int i = 0; i < s.getNumSamples(); ++i) s.setSample (0, i, 0.1f * (float) std::sin (2 * MathConstants<double>::pi * 110 * i / fs));
        for (size_t a = 0; a < artists().size(); ++a) for (auto& d : artists()[a].params) if (d.kind == ParamDef::Switch) p.state.getParameter (Processor::paramId (a, d.id))->setValueNotifyingHost (0);
        const Buf o = play (p, s, fs, 480, [&] (int i) { p.selectArtist ((size_t) (i / 24000) % artists().size()); });
        float steady = 0, change = 0; for (int k = 0; k < 6; ++k) { steady = jmax (steady, worstStep (o, k * 24000 + 12000, k * 24000 + 23900)); if (k > 0) change = jmax (change, worstStep (o, k * 24000, k * 24000 + 4000)); }
        check (change < steady * 4 + 0.002f, "changing artist: step " + String (change, 4) + " against " + String (steady, 4) + " while steady");
    }
    { // a project reopens with the same artist, sounds and knobs
        p.selectArtist (1); p.applySound (1, lib->sounds[1][2]); p.applySound (2, lib->sounds[2][4]); p.state.getParameter ("polyphia.ampGain")->setValueNotifyingHost (0.77f); p.scale = 1.3f;
        MemoryBlock m; p.getStateInformation (m); std::unique_ptr<AudioProcessor> b2 (createPluginFilter()); auto& q = dynamic_cast<Processor&> (*b2); q.setStateInformation (m.getData(), (int) m.getSize()); bool same = true;
        for (auto* x : p.getParameters()) { auto* y = q.state.getParameter (dynamic_cast<RangedAudioParameter*> (x)->paramID); if (std::abs (x->getValue() - y->getValue()) > 1e-5f) { same = false; std::cout << x->getName (60) << std::endl; } }
        check (same && q.artist() == 1 && q.soundName (1) == lib->sounds[1][2].name && q.soundName (2) == lib->sounds[2][4].name && q.scale == 1.3f, "saving and reopening keeps everything");
        q.setStateInformation ("garbage", 7); check (q.artist() == 1, "a damaged state is ignored");
    }
    { // tuner: a decaying string with slightly sharp upper partials, a strong 2nd harmonic and some noise
        Random r (5); double worst = 0; int missed = 0, count = 0;
        auto string = [&] (double f, double sr, double at) { std::vector<float> v ((size_t) (sr * tunerWindow)); for (size_t i = 0; i < v.size(); ++i) { const double t = at + (double) i / sr; double s = 0; for (int h = 1; h < 14 && h * f < sr / 2; ++h) s += (h == 2 ? 1.5 : 1.0) / h * std::exp (-t * (0.6 + 0.5 * h)) * std::sin (2 * MathConstants<double>::pi * f * h * std::sqrt (1 + 4e-5 * h * h) * t + h); v[i] = (float) (0.05 * s + 2e-4 * (r.nextFloat() - 0.5f)); } return v; };
        for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 }) for (int midi = 28; midi <= 88; midi += sr == 48000 ? 1 : 6) for (double off : { -30.0, 0.0, 12.0 }) for (double at : { 0.1, 1.0 })
        { const double f = 440 * std::pow (2, (midi - 69 + off / 100) / 12), hz = findPitch (string (f, sr, at), sr); ++count; if (hz <= 0 || std::abs (1200 * std::log2 (hz / f)) > 20) { ++missed; std::cout << "     missed " << f << " Hz at " << sr << ": " << hz << std::endl; } else worst = jmax (worst, std::abs (1200 * std::log2 (hz / f))); }
        check (missed == 0 && worst < 1.5, "tuner: " + String (count) + " notes from E1 to E6, " + String (missed) + " missed, worst error " + String (worst, 2) + " cents");
        std::vector<float> noise (7680), quiet (7680); for (auto& x : noise) x = 0.1f * (r.nextFloat() - 0.5f); check (findPitch (noise, fs) == 0 && findPitch (quiet, fs) == 0, "tuner shows nothing for noise or silence");
        const auto n = nearestNote (82.0); check (n.midi == 40 && std::abs (n.cents + 8.6) < 0.1, "tuner: 82 Hz is E2, 8.6 cents flat");
        // the whole path: a real pluck through the plugin, muted
        Buf s (1, (int) fs); s.clear(); pluck (s, fs, 0.0, 110, 0.99, 0.2f); p.tuning = true; const Buf o = play (p, s, fs, 256); const double hz = findPitch (p.tuner.latest ((size_t) (fs * tunerWindow)), fs);
        check (std::abs (hz - 110) < 1 && o.getMagnitude (4800, 40000) == 0, "tuning in the plugin: heard " + String (hz, 1) + " Hz, output muted"); p.tuning = false;
        const Buf back = play (p, s, fs, 256); check (back.getMagnitude (4800, 20000) > 0.01f, "sound returns after tuning");
    }
    { // a project saved before the AC30 existed opens that tab with its first sound, not with settings that fit no name
        MemoryBlock m; p.getStateInformation (m); auto x = AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize()); x->removeAttribute ("sound.ac30");
        for (int i = x->getNumChildElements(); --i >= 0;) if (auto* c = x->getChildElement (i); c->getStringAttribute ("id").startsWith ("ac30.")) x->removeChildElement (c, true);
        AudioProcessor::copyXmlToBinary (*x, m); std::unique_ptr<AudioProcessor> q (createPluginFilter()); auto& o = dynamic_cast<Processor&> (*q); o.setStateInformation (m.getData(), (int) m.getSize());
        size_t a = 0; while (String (artists()[a].id) != "ac30") ++a; const auto& first = lib->sounds[a][0]; int off = 0;
        for (auto& d : artists()[a].params) { const auto it = first.values.find (d.id); auto* k = o.state.getParameter (Processor::paramId (a, d.id)); if (std::abs (k->convertFrom0to1 (k->getValue()) - (it == first.values.end() ? d.def : it->second)) > 0.001f) ++off; }
        check (off == 0 && o.soundName (a) == first.name, "a project from before the AC30 opens it with " + first.name);
    }
    { // help
        int silent = 0; auto need = [&] (size_t a, const String& id) { if (helpFor (a, id).isEmpty()) { ++silent; std::cout << "     no help: " << artists()[a].name << " " << id << std::endl; } };
        for (size_t a = 0; a < artists().size(); ++a)
        {
            for (auto& d : artists()[a].params) need (a, d.id);
            for (auto& row : artists()[a].rows) for (auto& s : row) { if (s.switchId == nullptr) need (a, s.title); for (auto* k : s.knobs) need (a, k); }
            for (auto& h : artists()[a].help) { bool used = false; for (auto& d : artists()[a].params) used = used || String (d.id) == h.first; for (auto& row : artists()[a].rows) for (auto& s : row) used = used || String (s.title) == h.first; if (! used) { ++silent; std::cout << "     help for nothing: " << h.first << std::endl; } }
        }
        check (silent == 0, "every control of every artist is explained");
    }
    { // sound files
        const auto f = File::createTempFile ("json"); auto text = File (TS_SOURCE).getChildFile ("presets/presets.json").loadFileAsString();
        auto with = [&] (const String& t) { f.replaceWithText (t); return Library::newest (f)->revision; }; const String rev = "\"revision\": " + String (lib->revision);
        check (with (text.replace (rev, "\"revision\": 999")) == 999, "newer downloaded sounds are used"); check (with (text.replace (rev, "\"revision\": 0")) == lib->revision, "older ones are not");
        check (with (text.replace (rev, "\"revision\": 999").substring (0, 3000)) == lib->revision && with (text.replace (rev, "\"revision\": 999").replace ("\"format\": 1", "\"format\": 2")) == lib->revision, "damaged or unknown files are ignored");
        check (isNewer ("1.10.0", "1.9.9") && ! isNewer ("1.0.0", "1.0.0") && isNewer ("2.0", "1.9") && ! isNewer ("", "1.0.0"), "version comparison"); f.deleteFile();
        int unknown = 0; const var root = JSON::parse (text); for (auto& a : artists()) for (auto& s : *root["artists"][Identifier (a.id)].getArray()) for (auto& v : s["values"].getDynamicObject()->getProperties()) { bool known = false; for (auto& d : a.params) known = known || v.name.toString() == d.id; if (! known) { ++unknown; std::cout << a.name << " " << v.name.toString() << std::endl; } }
        check (unknown == 0, "every value in presets.json belongs to a control");
    }
    std::cout << fails << " failures" << std::endl; return fails;
}
