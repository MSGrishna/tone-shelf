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

static bool press (Component& c, const String& text)
{ if (auto* b = dynamic_cast<TextButton*> (&c); b != nullptr && b->getButtonText() == text) { b->onClick(); return true; } for (auto* k : c.getChildren()) if (press (*k, text)) return true; return false; }
static EqListener hear (const Buf& o, double fs)
{
    EqListener e; e.clear(); const int n = (int) eqWindow (fs), last = o.getNumChannels() - 1;
    for (int i = 0; i + n <= o.getNumSamples(); i += n / 4) e.add (eqSpectrum ({ o.getReadPointer (0, i), o.getReadPointer (0, i) + n }, { o.getReadPointer (last, i), o.getReadPointer (last, i) + n }, fs), n / 4 / fs);
    return e;
}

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
            p.state.getParameter ("thick")->setValueNotifyingHost (a == 0 ? 0.0f : 1.0f); p.selectArtist (a); std::unique_ptr<AudioProcessorEditor> e (p.createEditor());
            MessageManager::getInstance()->runDispatchLoopUntil (150);
            if (argc > 3 && String (argv[3]) == "help")
                for (auto* c : e->getChildComponent (0)->getChildren()) if (auto* b = dynamic_cast<TextButton*> (c); b != nullptr && b->getButtonText() == "Help") b->onClick();
            if (argc > 3 && String (argv[3]) == "eq")   // untouched, halfway through listening, and after it plus one word
            {
                press (*e, "EQ"); const Buf s = guitar (fs, false); p.setPlayConfigDetails (2, 2, fs, 512); p.prepareToPlay (fs, 512); int at = 0;
                auto jam = [&] (double seconds) { MidiBuffer m; const auto end = Time::getMillisecondCounterHiRes() + seconds * 1000; while (Time::getMillisecondCounterHiRes() < end) { Buf b (2, 512); for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, s, 0, at, 512); at = (at + 512) % (s.getNumSamples() - 1024); p.processBlock (b, m); MessageManager::getInstance()->runDispatchLoopUntil (9); } };
                if (a > 0) { press (*e, "Listen"); jam (a == 1 ? 9.5 : 4); } if (a == 1) { press (*e, "Harsh"); jam (0.5); }
            }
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
        p.selectArtist (1); p.applySound (1, lib->sounds[1][2]); p.applySound (2, lib->sounds[2][4]); p.state.getParameter ("polyphia.ampGain")->setValueNotifyingHost (0.77f); p.scale = 1.3f; p.state.getParameter ("thick")->setValueNotifyingHost (1); p.state.getParameter ("thickBass")->setValueNotifyingHost (0.8f);
        MemoryBlock m; p.getStateInformation (m); std::unique_ptr<AudioProcessor> b2 (createPluginFilter()); auto& q = dynamic_cast<Processor&> (*b2); q.setStateInformation (m.getData(), (int) m.getSize()); bool same = true;
        for (auto* x : p.getParameters()) { auto* y = q.state.getParameter (dynamic_cast<RangedAudioParameter*> (x)->paramID); if (std::abs (x->getValue() - y->getValue()) > 1e-5f) { same = false; std::cout << x->getName (60) << std::endl; } }
        check (same && q.artist() == 1 && q.soundName (1) == lib->sounds[1][2].name && q.soundName (2) == lib->sounds[2][4].name && q.scale == 1.3f, "saving and reopening keeps everything");
        { // the same project as saved before the last artist was added
            const size_t n = artists().size() - 1; const String id (artists()[n].id); auto x = AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize()); x->removeAttribute ("sound." + id);
            for (auto* c = x->getFirstChildElement(); c != nullptr;) { auto* next = c->getNextElement(); if (c->getStringAttribute ("id").startsWith (id + ".")) x->removeChildElement (c, true); c = next; }
            MemoryBlock old; AudioProcessor::copyXmlToBinary (*x, old); q.applySound (n, lib->sounds[n].back()); q.setStateInformation (old.getData(), (int) old.getSize()); bool first = q.soundName (n) == lib->sounds[n][0].name;
            for (auto& v : lib->sounds[n][0].values) { auto* y = q.state.getParameter (Processor::paramId (n, v.first.toRawUTF8())); first = first && std::abs (y->getValue() - y->convertTo0to1 (v.second)) < 1e-4f; }
            check (first && q.artist() == 1, "an older project opens, with the new artist on its first sound");
        }
        q.setStateInformation ("garbage", 7); check (q.artist() == 1, "a damaged state is ignored"); p.state.getParameter ("thick")->setValueNotifyingHost (0);
    }
    { // thicken
        auto set = [&] (const char* id, float v) { p.state.getParameter (id)->setValueNotifyingHost (v); };
        auto band = [&] (const Buf& o, int c, double f) { fo::Biquad l, h; l.set (fo::Biquad::LP, f * 1.4, .7, 0, fs); h.set (fo::Biquad::HP, f / 1.4, .7, 0, fs); double e = 0; for (int i = 0; i < o.getNumSamples(); ++i) { const double v = h (l (o.getSample (c, i))); e += v * v; } return 10 * std::log10 (e / o.getNumSamples() + 1e-20); };
        auto alike = [&] (const Buf& o) { double xy = 0, xx = 1e-20, yy = 1e-20; for (int i = 0; i < o.getNumSamples(); ++i) { const double x = o.getSample (0, i), y = o.getSample (1, i); xy += x * y; xx += x * x; yy += y * y; } return xy / std::sqrt (xx * yy); };
        auto wav = [&] (const Buf& o, const String& n) { if (mode != "wav") return; WavAudioFormat w; auto f = dir.getChildFile (n + ".wav"); f.deleteFile(); std::unique_ptr<AudioFormatWriter> k (w.createWriterFor (new FileOutputStream (f), fs, 2, 24, {}, 0)); k->writeFromAudioSampleBuffer (o, 0, o.getNumSamples()); };
        for (size_t a = 0; a < artists().size(); ++a) for (auto& s : lib->sounds[a]) if (s.name.contains ("Heavy") || s.name == "Wall of Drive" || s.name == "Snap Clean")
        {
            const bool h = s.name != "Snap Clean"; const Buf& in = h ? heavy : clean; const String n = String (artists()[a].name) + " / " + s.name + " thickened: ";
            p.selectArtist (a); p.applySound (a, s); set ("thick", 0); const Buf off = play (p, in, fs, 256);
            set ("thick", 1); set ("thickBass", 0); const Buf two = play (p, in, fs, 256); set ("thickBass", 0.5f);
            const auto t0 = Time::getMillisecondCounterHiRes(); const Buf on = play (p, in, fs, 256); const double cpu = (Time::getMillisecondCounterHiRes() - t0) / 60;
            float moved = 0; for (int i = 0; i < off.getNumSamples(); ++i) moved = jmax (moved, std::abs (off.getSample (0, i) - two.getSample (0, i)));
            Buf mono (1, on.getNumSamples()); for (int i = 0; i < mono.getNumSamples(); ++i) mono.setSample (0, i, 0.5f * (two.getSample (0, i) + two.getSample (1, i))); Buf mono2 (2, mono.getNumSamples()); for (int c = 0; c < 2; ++c) mono2.copyFrom (c, 0, mono, 0, 0, mono.getNumSamples());
            const double l0 = loud (off, fs), lr = alike (two), side = band (two, 1, 1000) - band (two, 0, 1000), fold = loud (mono2, fs) - loud (two, fs), low = band (on, 0, 40) - band (off, 0, 40), mid = band (on, 0, 80) - band (off, 0, 80), pk = on.getMagnitude (0, on.getNumSamples());
            check (moved < 1e-6f && lr < 0.75 && std::abs (side) < 4 && fold > -4.5 && (! h || (low > 6 && mid > 2)) && pk <= 1 && cpu < 40,
                   n + "first take moved " + String (moved, 6) + ", left/right alike " + String (lr, 2) + ", right louder by " + String (side, 1) + " dB, mono " + String (fold, 1) + " dB, 40 Hz " + String (low, 1) + " dB, 80 Hz " + String (mid, 1) + " dB, loudness " + String (loud (on, fs) - l0, 1) + " dB, peak " + String (pk, 2) + ", cpu " + String (cpu, 1) + "%");
            wav (on, String (artists()[a].name) + " - " + s.name + " thickened"); wav (off, String (artists()[a].name) + " - " + s.name);
        }
        // the bass plays an octave under power chords, exactly in tune, and leaves leads alone
        for (double root : { 58.27, 73.42, 82.41, 110.0 })
        {
            thick::Bass b; thick::Onset o; b.prepare (fs); o.prepare (fs); std::vector<float> y; for (int i = 0; i < 2 * (int) fs; ++i) { double x = 0; const double t = i / fs; for (double m : { 1.0, 1.4983, 2.0 }) for (int k = 1; k < 8; ++k) x += 0.1 / k * std::sin (2 * MathConstants<double>::pi * root * m * k * t + k); y.push_back (b ((float) (x * std::exp (-t)), o ((float) x), 3e-4f, false)); }
            double best = 0, at = 0; for (double c = -50; c <= 50; c += 2) { const double f = root / 2 * std::pow (2, c / 1200); double re = 0, im = 0; for (int i = 9600; i < 86400; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * MathConstants<double>::pi * (i - 9600) / 76800), q = 2 * MathConstants<double>::pi * f * i / fs; re += w * y[(size_t) i] * std::cos (q); im += w * y[(size_t) i] * std::sin (q); } const double e = std::hypot (re, im) * 2 / 38400; if (e > best) { best = e; at = c; } }
            check (std::abs (at) <= 6 && best > 0.03, "bass under a " + String (root, 1) + " Hz power chord: " + String (root / 2, 1) + " Hz at " + String (best, 3) + ", off by " + String (at, 0) + " cents");
        }
        p.selectArtist (2); p.applySound (2, *lib->find (2, "Solo Lead")); Buf lead (1, (int) fs * 2); lead.clear(); for (int k = 0; k < 6; ++k) pluck (lead, fs, 0.3 * k, 440 * std::pow (2, k / 6.0), 0.3, 0.1f);
        set ("thickDouble", 0); set ("thickBass", 1); const Buf l1 = play (p, lead, fs, 256); set ("thick", 0); const Buf l0 = play (p, lead, fs, 256); check (std::abs (loud (l1, fs) - loud (l0, fs)) < 0.5, "a solo gets no bass: " + String (loud (l1, fs) - loud (l0, fs), 2) + " dB");
        // switching it, and odd setups
        Buf s (1, (int) fs * 3); for (int i = 0; i < s.getNumSamples(); ++i) s.setSample (0, i, 0.1f * (float) std::sin (2 * MathConstants<double>::pi * 82.4 * i / fs)); set ("thickDouble", 1); set ("thickBass", 0.5f); p.applySound (2, *lib->find (2, "Snap Clean"));
        const Buf o = play (p, s, fs, 480, [&] (int i) { set ("thick", (float) ((i / 24000) % 2)); }); float steady = 0, change = 0;
        for (int k = 1; k < 6; ++k) { steady = jmax (steady, worstStep (o, k * 24000 + 12000, k * 24000 + 23900)); change = jmax (change, worstStep (o, k * 24000, k * 24000 + 9000)); } check (change < steady * 4 + 0.002f, "switching it: step " + String (change, 4) + " against " + String (steady, 4) + " while steady");
        set ("thick", 1); const Buf none (1, (int) fs); Buf zero (none); zero.clear(); const float hiss = play (p, zero, fs, 256).getMagnitude (0, 48000); set ("thick", 0); const float before = play (p, zero, fs, 256).getMagnitude (0, 48000); set ("thick", 1); check (hiss < before * 1.5f + 1e-4f, "silence stays silent: " + String (hiss, 5) + ", without it " + String (before, 5));
        for (double r : { 44100.0, 96000.0, 192000.0 }) { const Buf g = guitar (r, true), q = play (p, g, r, 1111); const double l = loud (q, r); check (l > -35 && l < -10 && q.getMagnitude (0, q.getNumSamples()) <= 1, "at " + String (r) + " Hz, blocks of 1111: loudness " + String (l, 1) + " dB"); }
        p.setPlayConfigDetails (1, 1, fs, 256); p.prepareToPlay (fs, 256); Buf m1 (heavy); MidiBuffer mm; for (int i = 0; i + 256 <= m1.getNumSamples(); i += 256) { float* q[] = { m1.getWritePointer (0, i) }; Buf b (q, 1, 256); p.processBlock (b, mm); }
        check (m1.getMagnitude (0, m1.getNumSamples()) > 0.05f && m1.getMagnitude (0, m1.getNumSamples()) <= 1, "mono in and out"); set ("thick", 0);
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
    { // EQ: the sound
        Random r (3); Buf noise (2, (int) fs * 2); for (int c = 0; c < 2; ++c) for (int i = 0; i < noise.getNumSamples(); ++i) noise.setSample (c, i, 0.1f * (r.nextFloat() - 0.5f));
        auto run = [&] (EqSettings s, Buf b, std::function<void (int, EqSettings&)> each = {}) { Eq q; q.prepare (fs); for (int i = 0; i < b.getNumSamples(); i += 480) { if (each) each (i, s); q.process (b.getWritePointer (0, i), b.getWritePointer (1, i), 480, s); } return b; };
        auto apart = [] (const Buf& a, const Buf& b) { float m = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) m = jmax (m, std::abs (a.getSample (c, i) - b.getSample (c, i))); return m; };
        EqSettings s; s.gain[1] = -6; check (apart (run (s, noise), noise) == 0, "EQ off: the sound passes through untouched");
        s = {}; s.on = true; check (apart (run (s, noise), noise) < 1e-6f, "EQ on but flat: no change");
        s.lowCut = 90; s.highCut = 7000; s.gain = { 5, -6, 3, -4, 6 }; EqCurve c; c.set (s, fs); c.switchCuts (s); double worst = 0;
        for (double f : { 50.0, 130.0, 300.0, 800.0, 2500.0, 5500.0, 11000.0 })
        { Buf t (2, (int) fs); for (int k = 0; k < 2; ++k) for (int i = 0; i < t.getNumSamples(); ++i) t.setSample (k, i, 0.05f * (float) std::sin (2 * MathConstants<double>::pi * f * i / fs)); const double got = 20 * std::log10 (run (s, t).getRMSLevel (1, 24000, 24000) / t.getRMSLevel (1, 24000, 24000)); worst = jmax (worst, std::abs (got - c.db (f, fs) - 20 * std::log10 (c.levelMatch (fs)))); }
        check (worst < 0.05, "EQ: the drawn curve is what you hear, within " + String (worst, 3) + " dB");
        Buf tone (2, (int) fs * 2); for (int k = 0; k < 2; ++k) for (int i = 0; i < tone.getNumSamples(); ++i) tone.setSample (k, i, 0.1f * (float) std::sin (2 * MathConstants<double>::pi * 110 * i / fs));
        EqSettings wild = s; wild.gain = { -12, 12, -12, 12, -12 }; wild.freq[1] = 450; wild.lowCut = lowCutOff; wild.highCut = highCutOff;
        const Buf jump = run (s, tone, [&] (int i, EqSettings& n) { const int k = i / 9600; n = k % 3 == 1 ? wild : s; n.on = k % 3 != 2; }); const float click = worstStep (jump, 2, jump.getNumSamples()), still = worstStep (tone, 2, tone.getNumSamples());
        check (click < still * 4 + 0.002f, "EQ: switching and moving everything at once: step " + String (click, 5) + " against " + String (still, 5) + " in the plain tone");
        double off = 0; for (size_t a = 0; a < 3; ++a) for (float n : { -8.0f, 8.0f }) { p.selectArtist (a); p.applySound (a, lib->sounds[a][0]); p.setEq (a, {}); const double l = loud (play (p, clean, fs, 256), fs); EqSettings q; q.on = true; q.gain = { n / 2, n, 0, n, 0 }; p.setEq (a, q); off = jmax (off, std::abs (loud (play (p, clean, fs, 256), fs) - l)); p.setEq (a, {}); }
        check (off < 2, "EQ: strong settings change the loudness by at most " + String (off, 1) + " dB");
    }
    { // EQ: the guide. Spoil a sound in a known way; the suggestion must move against it, and applying it must bring the balance back.
        p.selectArtist (1); p.applySound (1, lib->sounds[1][0]); const Buf good = play (p, clean, fs, 256); const auto base = hear (good, fs).suggest (Alone); double strongest = 0;
        for (size_t a = 0; a < artists().size(); ++a) for (auto& s : lib->sounds[a]) { p.selectArtist (a); p.applySound (a, s); const auto e = hear (play (p, s.name.contains ("Heavy") ? heavy : clean, fs, 256), fs).suggest (WithBand); for (float n : e.gain) strongest = jmax (strongest, (double) std::abs (n)); }
        check (strongest <= 6, "guide: on every sound it stays within limits, at most " + String (strongest, 1) + " dB");
        for (size_t b = 0; b < eqBands; ++b) for (float n : { 9.0f, -9.0f })
        {
            Buf bad = good; for (int c = 0; c < 2; ++c) { fo::Biquad q; q.set (eqBand[b].type, eqBand[b].freq, eqBand[b].q, n, fs); auto* x = bad.getWritePointer (c); for (int i = 0; i < bad.getNumSamples(); ++i) x[i] = 0.3f * q (x[i]); }
            const auto e = hear (bad, fs).suggest (Alone); EqCurve k, k0; k.set (e, fs); k0.set (base, fs); const double f = b == 0 ? 80 : b == 4 ? 8000 : eqBand[b].freq, move = k.db (f, fs) - k0.db (f, fs);
            check (move * n < 0 && std::abs (move) >= 1, "guide: " + String (n > 0 ? eqBand[b].tooMuch : eqBand[b].tooLittle) + " by 9 dB, answers with " + String (move, 1) + " dB more than before");
        }
        EqListener quiet; quiet.clear(); EqSpectrum s; s.fill (-100); check (! quiet.add (s, 1) && quiet.progress() == 0, "guide: silence does not count as playing");
        const auto hi = hear (good, fs).suggest (Alone); Buf again (2, good.getNumSamples()); again.makeCopyOf (good); again.applyGain (0.2f); const auto lo2 = hear (again, fs).suggest (Alone); check (hi == lo2, "guide: playing louder or softer gives the same answer");
        { // with Thicken's bass the lows stay
            auto set = [&] (const char* id, float v) { p.state.getParameter (id)->setValueNotifyingHost (v); }; p.selectArtist (2); p.applySound (2, *lib->find (2, "Tight Heavy")); set ("thick", 1); set ("thickBass", 1); set ("thickDouble", 0);
            const auto ear = hear (play (p, heavy, fs, 256), fs); set ("thick", 0); set ("thickBass", 0.5f); set ("thickDouble", 1); const auto aware = ear.suggest (WithBand, true), blind = ear.suggest (WithBand);
            check (aware.gain[0] == 0 && aware.lowCut == lowCutOff && blind.lowCut > 70, "guide: leaves Thicken's bass alone (body " + String (aware.gain[0], 1) + " dB instead of " + String (blind.gain[0], 1) + ")");
        }
        for (auto& f : eqFixes) { EqSettings e; int n = 0; while (applyFix (e, f) && n < 20) ++n; bool ok = n > 2 && n < 10 && e.on; for (float g : e.gain) ok = ok && std::abs (g) <= eqFixLimit; check (ok, "guide: " + String (f.name) + " stops after " + String (n) + " presses"); }
    }
    { // EQ: memory
        auto &one = lib->sounds[0][0], &two = lib->sounds[0][1]; EqSettings a; a.on = true; a.gain[2] = -3; a.freq[3] = 3000; a.highCut = 9000; EqSettings b; b.on = true; b.gain[0] = 2;
        auto same = [] (const EqSettings& x, const EqSettings& y) { bool ok = x.on == y.on && std::abs (x.lowCut - y.lowCut) < 1 && std::abs (x.highCut / y.highCut - 1) < 0.001f; for (size_t i = 0; i < eqBands; ++i) ok = ok && std::abs (x.gain[i] - y.gain[i]) < 0.01f && std::abs (x.freq[i] / y.freq[i] - 1) < 0.001f; return ok; };
        p.applySound (0, one); p.setEq (0, a); p.applySound (0, one); const bool kept = same (p.eq (0), a); p.applySound (0, two); const bool fresh = same (p.eq (0), {}); p.setEq (0, b); p.applySound (0, one);
        check (kept && fresh && same (p.eq (0), a), "every sound remembers its own EQ, and Reset leaves it alone");
        MemoryBlock m; p.getStateInformation (m); std::unique_ptr<AudioProcessor> b2 (createPluginFilter()); auto& q = dynamic_cast<Processor&> (*b2); q.setStateInformation (m.getData(), (int) m.getSize()); const bool now = same (q.eq (0), a); q.applySound (0, two);
        check (now && same (q.eq (0), b), "a project keeps the EQ of all sounds");
        // a project saved before there was an EQ
        auto x = AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize()); for (auto* c = x->getFirstChildElement(); c != nullptr;) { auto* next = c->getNextElement(); if (c->hasTagName ("EQ") || c->getStringAttribute ("id").contains (".eq")) x->removeChildElement (c, true); c = next; }
        MemoryBlock old; AudioProcessor::copyXmlToBinary (*x, old); q.setStateInformation (old.getData(), (int) old.getSize()); const bool flat = same (q.eq (0), {}); q.applySound (0, one); q.applySound (0, two); check (flat && same (q.eq (0), {}), "projects from older versions open with the EQ off");
        p.setEq (0, {});
    }
    { // a project saved before the AC30 existed opens that tab with its first sound, not with settings that fit no name
        MemoryBlock m; p.getStateInformation (m); auto x = AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize()); x->removeAttribute ("sound.ac30");
        for (int i = x->getNumChildElements(); --i >= 0;) if (auto* c = x->getChildElement (i); c->getStringAttribute ("id").startsWith ("ac30.")) x->removeChildElement (c, true);
        AudioProcessor::copyXmlToBinary (*x, m); std::unique_ptr<AudioProcessor> q (createPluginFilter()); auto& o = dynamic_cast<Processor&> (*q); o.setStateInformation (m.getData(), (int) m.getSize());
        size_t a = 0; while (String (artists()[a].id) != "ac30") ++a; const auto& first = lib->sounds[a][0]; int off = 0;
        for (auto& d : artists()[a].params) { const auto it = first.values.find (d.id); auto* k = o.state.getParameter (Processor::paramId (a, d.id)); if (std::abs (k->convertFrom0to1 (k->getValue()) - (it == first.values.end() ? d.def : it->second)) > 0.001f) ++off; }
        check (off == 0 && o.soundName (a) == first.name, "a project from before the AC30 opens it with " + first.name);
    }
    { // a project from before Billy Talent opens that tab on the engine's defaults under the first sound's name, so the two must match
        size_t a = 0; while (String (artists()[a].id) != "billy-talent") ++a;
        int off = 0; for (auto& d : artists()[a].params) if (const auto it = lib->sounds[a][0].values.find (d.id); it != lib->sounds[a][0].values.end() && std::abs (it->second - d.def) > 0.001f) ++off;
        check (off == 0, "Billy Talent's default knobs are its first sound");
    }
    { // help
        int silent = 0; for (auto* id : { "*thick", "*thickDouble", "*thickBass" }) if (helpFor (0, id).isEmpty()) ++silent;
        auto need = [&] (size_t a, const String& id) { if (helpFor (a, id).isEmpty()) { ++silent; std::cout << "     no help: " << artists()[a].name << " " << id << std::endl; } };
        for (size_t a = 0; a < artists().size(); ++a)
        {
            for (auto& d : artists()[a].params) need (a, d.id);
            for (auto* id : { "eqOn", "eqLowCut", "eqHighCut", "eqListen", "eqWords", "eqDots" }) need (a, id);
            for (auto& b : eqBand) need (a, b.id);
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
