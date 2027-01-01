#include "Processor.h"
using namespace juce;
using APVTS = AudioProcessorValueTreeState;

static Font font (float h, bool bold = false) { return Font (h, bold ? Font::bold : Font::plain); }

struct Look : LookAndFeel_V4
{
    explicit Look (const Theme& t) { use (t); }
    void use (const Theme& t)
    {
        c = t; const auto col = [] (uint32 v) { return Colour (v); };
        setColour (ComboBox::backgroundColourId, col (c.panel)); setColour (ComboBox::outlineColourId, col (c.line)); setColour (ComboBox::textColourId, col (c.text)); setColour (ComboBox::arrowColourId, col (c.accent));
        setColour (PopupMenu::backgroundColourId, col (c.panel)); setColour (PopupMenu::textColourId, col (c.text)); setColour (PopupMenu::headerTextColourId, col (c.dim)); setColour (PopupMenu::highlightedBackgroundColourId, col (c.accent)); setColour (PopupMenu::highlightedTextColourId, onAccent());
        setColour (TooltipWindow::backgroundColourId, col (c.knob)); setColour (TooltipWindow::textColourId, col (c.pointer)); setColour (Label::textColourId, col (c.text));
        setColour (TextButton::buttonColourId, col (c.panel)); setColour (TextButton::textColourOffId, col (c.text)); setColour (TextButton::buttonOnColourId, col (c.accent)); setColour (TextButton::textColourOnId, onAccent());
        setColour (Slider::textBoxTextColourId, col (c.text)); setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (ScrollBar::thumbColourId, col (c.dim)); setColour (Slider::backgroundColourId, col (c.track));
        setColour (TextEditor::backgroundColourId, col (c.bg)); setColour (TextEditor::textColourId, col (c.text)); setColour (TextEditor::highlightColourId, col (c.accent).withAlpha (0.5f)); setColour (TextEditor::highlightedTextColourId, col (c.text));
    }
    Colour onAccent() const { return Colour (c.accent).getPerceivedBrightness() > 0.6f ? Colour (c.bg) : Colours::white; }
    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
    {
        const auto b = Rectangle<int> (x, y, w, h).toFloat(); const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f - 4; const auto m = b.getCentre(); const float a = a0 + pos * (a1 - a0);
        Path t, v; t.addCentredArc (m.x, m.y, r, r, 0, a0, a1, true); g.setColour (Colour (c.line)); g.strokePath (t, { 3, PathStrokeType::curved, PathStrokeType::rounded });
        const float from = s.getMinimum() < 0 && s.getMaximum() > 0 ? (a0 + a1) * 0.5f : a0;
        v.addCentredArc (m.x, m.y, r, r, 0, from, a, true); g.setColour (Colour (s.isEnabled() ? c.accent : c.line)); g.strokePath (v, { 3, PathStrokeType::curved, PathStrokeType::rounded });
        g.setColour (Colour (s.isEnabled() ? c.knob : c.knobOff)); g.fillEllipse (Rectangle<float> (r * 1.5f, r * 1.5f).withCentre (m));
        g.setColour (Colour (c.pointer).withAlpha (s.isEnabled() ? 1.0f : 0.6f)); g.drawLine ({ m.getPointOnCircumference (r * 0.28f, a), m.getPointOnCircumference (r * 0.66f, a) }, 2.5f);
        if (s.hasKeyboardFocus (false)) { g.setColour (Colour (c.cool)); g.drawEllipse (Rectangle<float> (r * 1.5f, r * 1.5f).withCentre (m), 1.5f); }
    }
    void drawToggleButton (Graphics& g, ToggleButton& t, bool over, bool) override
    {
        auto b = t.getLocalBounds().toFloat(); auto led = b.removeFromLeft (16).withSizeKeepingCentre (10, 10); const bool on = t.getToggleState();
        g.setColour (Colour (on ? c.accent : (over ? c.dim : c.line))); g.fillEllipse (led);
        g.setColour (Colour (on ? c.text : c.dim)); g.setFont (font (13, true)); g.drawText (t.getButtonText(), b.withTrimmedLeft (4), Justification::centredLeft);
    }
    Font getComboBoxFont (ComboBox& b) override { return font (jmin (17.0f, (float) b.getHeight() * 0.55f)); }
    Theme c;
};
static const Theme& theme (const Component& c) { return static_cast<Look&> (c.getLookAndFeel()).c; }   // only used below the editor, which owns a Look

struct Knob : Component
{
    Knob (APVTS& s, const String& id, const String& text, const String& help) : label (text), slider (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow), att (s, id, slider)
    {
        auto* p = s.getParameter (id); slider.setTextBoxStyle (Slider::TextBoxBelow, false, 74, 16); slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        slider.setTitle (p->getName (64)); slider.setWantsKeyboardFocus (true); slider.setTooltip (help); addAndMakeVisible (slider);
    }
    void resized() override { slider.setBounds (getLocalBounds().withTrimmedTop (16)); }
    void paint (Graphics& g) override { g.setColour (Colour (isEnabled() ? theme (*this).dim : theme (*this).offText)); g.setFont (font (12, true)); g.drawText (label, getLocalBounds().removeFromTop (16), Justification::centred); }
    void enablementChanged() override { repaint(); }
    String label; Slider slider; APVTS::SliderAttachment att;
};

struct Section : Component
{
    Section (APVTS& s, size_t a, const SectionDef& d, bool app) : def (d), subtitle (app && d.tempoNote != nullptr ? d.tempoNote : d.subtitle)
    {
        for (auto* id : d.knobs) addKnob (s, Processor::paramId (a, id), labelOf (a, id), helpFor (a, id));
        if (d.choiceId != nullptr)
        {
            const auto id = Processor::paramId (a, d.choiceId); auto* p = dynamic_cast<AudioParameterChoice*> (s.getParameter (id));
            combo.addItemList (p->choices, 1); combo.setTitle (p->getName (64)); combo.setTooltip (helpFor (a, d.choiceId)); addAndMakeVisible (combo); ca = std::make_unique<APVTS::ComboBoxAttachment> (s, id, combo);
        }
        if (d.switchId != nullptr)
        {
            toggle.setButtonText (d.title); toggle.setTooltip (helpFor (a, d.switchId)); addAndMakeVisible (toggle); toggle.onStateChange = [this] { sync(); };
            ta = std::make_unique<APVTS::ButtonAttachment> (s, Processor::paramId (a, d.switchId), toggle); sync();
        }
    }
    void addKnob (APVTS& s, const String& id, const String& label, const String& help) { addAndMakeVisible (knobs.add (new Knob (s, id, label, help))); }
    static String labelOf (size_t a, const String& id)
    { if (id[0] == '*') return id.substring (1).toUpperCase(); for (auto& p : artists()[a].params) if (id == p.id) return p.label; jassertfalse; return {}; }
    void sync() { const bool on = ta == nullptr || toggle.getToggleState(); for (auto* k : knobs) k->setEnabled (on); combo.setEnabled (on); lit = on; repaint(); }
    void paint (Graphics& g) override
    {
        auto& c = theme (*this); const auto b = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (Colour (lit ? c.panel : c.off)); g.fillRoundedRectangle (b, 8); g.setColour (Colour (lit ? c.line : c.offLine)); g.drawRoundedRectangle (b, 8, 1);
        if (ta == nullptr) { g.setColour (Colour (c.text)); g.setFont (font (13, true)); g.drawText (def.title, 12, 9, getWidth() - 24, 18, Justification::centredLeft); }
        g.setColour (Colour (c.dim)); g.setFont (font (12)); g.drawText (subtitle, 12, 27, getWidth() - 24, 16, Justification::centredLeft);
    }
    void resized() override
    {
        toggle.setBounds (10, 8, getWidth() - 20, 20);
        auto r = getLocalBounds().reduced (6).withTrimmedTop (42); if (ca != nullptr) combo.setBounds (r.removeFromRight (106).withSizeKeepingCentre (100, 28));
        const int w = r.getWidth() / jmax (1, knobs.size()); for (auto* k : knobs) k->setBounds (r.removeFromLeft (w).withSizeKeepingCentre (jmin (w, 100), jmin (r.getHeight(), 120)));
    }
    const SectionDef& def; String subtitle; OwnedArray<Knob> knobs; ToggleButton toggle; ComboBox combo; bool lit = true;
    std::unique_ptr<APVTS::ButtonAttachment> ta; std::unique_ptr<APVTS::ComboBoxAttachment> ca;
};

// Shared by every artist, so it sits below their controls.
struct ThickenStrip : Component
{
    explicit ThickenStrip (APVTS& s) : dblAtt (s, "thickDouble", dbl), bassAtt (s, "thickBass", bass)
    {
        toggle.setButtonText ("THICKEN"); toggle.setTooltip (helpFor (0, "*thick")); addAndMakeVisible (toggle);
        for (auto* k : { &dbl, &bass })
        {
            auto* p = s.getParameter (k == &dbl ? "thickDouble" : "thickBass"); k->setSliderStyle (Slider::LinearHorizontal); k->setTextBoxStyle (Slider::TextBoxRight, false, 50, 20); k->setTitle (p->getName (64));
            k->setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue())); k->setWantsKeyboardFocus (true); k->setTooltip (helpFor (0, k == &dbl ? "*thickDouble" : "*thickBass")); addAndMakeVisible (k);
        }
        toggle.onStateChange = [this] { sync(); }; att = std::make_unique<APVTS::ButtonAttachment> (s, "thick", toggle); sync();
    }
    void sync()
    {
        const bool on = toggle.getToggleState();
        for (auto* k : { &dbl, &bass }) k->setEnabled (on);
        recolour();
    }
    void recolour()
    {
        auto* l = dynamic_cast<Look*> (&getLookAndFeel()); if (l == nullptr) return;
        for (auto* k : { &dbl, &bass }) { k->setColour (Slider::trackColourId, Colour (k->isEnabled() ? l->c.accent : l->c.line)); k->setColour (Slider::thumbColourId, Colour (k->isEnabled() ? l->c.knob : l->c.knobOff)); }
        repaint();
    }
    void lookAndFeelChanged() override { recolour(); }
    void paint (Graphics& g) override
    {
        auto& c = theme (*this); const bool on = toggle.getToggleState(); const auto b = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (Colour (on ? c.panel : c.off)); g.fillRoundedRectangle (b, 8); g.setColour (Colour (on ? c.line : c.offLine)); g.drawRoundedRectangle (b, 8, 1);
        g.setColour (Colour (c.dim)); g.setFont (font (12)); g.drawText ("A second guitar and a bass play along", 12, 28, 300, 16, Justification::centredLeft);
        g.setColour (Colour (on ? c.dim : c.offText)); g.setFont (font (12, true));
        g.drawText ("DOUBLE", dbl.getX() - 64, 0, 58, getHeight(), Justification::centredRight); g.drawText ("BASS", bass.getX() - 64, 0, 58, getHeight(), Justification::centredRight);
    }
    void resized() override { toggle.setBounds (10, 8, 110, 20); dbl.setBounds (390, 11, 240, 30); bass.setBounds (getWidth() - 252, 11, 240, 30); }
    ToggleButton toggle; Slider dbl, bass; APVTS::SliderAttachment dblAtt, bassAtt; std::unique_ptr<APVTS::ButtonAttachment> att;
};

struct Meter : Component
{
    explicit Meter (String n) : name (std::move (n)) { setInterceptsMouseClicks (false, false); }
    void feed (float peak) { const float d = Decibels::gainToDecibels (peak, -60.0f), nv = jmax (d, v - 1.6f); if (std::abs (nv - v) > 0.05f) { v = nv; repaint(); } }
    void paint (Graphics& g) override
    {
        auto& c = theme (*this); auto b = getLocalBounds().toFloat(); g.setFont (font (12, true)); g.setColour (Colour (c.dim)); g.drawText (name, b.removeFromLeft (32), Justification::centredLeft);
        b = b.withSizeKeepingCentre (b.getWidth(), 8); g.setColour (Colour (c.track)); g.fillRoundedRectangle (b, 4);
        auto x = [b] (float db) { return b.getX() + b.getWidth() * jlimit (0.0f, 1.0f, (db + 60) / 60); };
        if (name == "IN") { g.setColour (Colour (c.cool).withAlpha (0.35f)); g.fillRect (Rectangle<float>::leftTopRightBottom (x (-18), b.getY(), x (-8), b.getBottom())); } // aim here
        g.setColour (v > -2 ? Colour (0xffd0342c) : Colour (name == "IN" ? c.cool : c.accent)); g.fillRoundedRectangle (b.withRight (x (v)), 4);
    }
    String name; float v = -60;
};

// Covers the controls while tuning. Reads the dry guitar, so the selected sound makes no difference.
struct TunerView : Component
{
    explicit TunerView (Processor& pr) : p (pr)
    {
        silent.setButtonText ("MUTE WHILE TUNING"); silent.setToggleState (p.tunerMutes, dontSendNotification); silent.onClick = [this] { p.tunerMutes = silent.getToggleState(); }; addAndMakeVisible (silent);
        setTitle ("Tuner");
    }
    void visibilityChanged() override { if (! isVisible()) { p.tuning = false; return; } p.tuner.clear(); recent.clear(); age = 1000; p.tuning = true; }
    void tick()
    {
        if (! isVisible() || ++frame % 2 != 0) return;
        const double fs = p.getSampleRate(); const double hz = fs > 0 ? findPitch (p.tuner.latest ((size_t) (fs * tunerWindow)), fs) : 0;
        if (hz > 0)
        {
            // the middle of the last few readings ignores a stray one; a new note starts afresh
            if (! recent.empty() && std::abs (1200 * std::log2 (hz / recent.back())) > 60) recent.clear();
            recent.push_back (hz); if (recent.size() > 5) recent.erase (recent.begin());
            auto s = recent; std::sort (s.begin(), s.end()); shownHz = s[s.size() / 2]; age = 0;
        }
        else if (++age > 4) recent.clear();
        repaint();
    }
    void paint (Graphics& g) override
    {
        auto& c = theme (*this); auto b = getLocalBounds().toFloat().reduced (0.5f); g.setColour (Colour (c.panel)); g.fillRoundedRectangle (b, 8); g.setColour (Colour (c.line)); g.drawRoundedRectangle (b, 8, 1);
        const bool have = shownHz > 0 && age < 30; const Note n = nearestNote (have ? shownHz : 440); const bool good = have && std::abs (n.cents) < 3;   // the last note stays for two seconds
        const float fadeOut = age < 5 ? 1.0f : 0.45f; const Colour mark = Colour (good ? c.cool : c.accent).withMultipliedAlpha (fadeOut);
        const auto mid = b.getCentreX(); g.setColour (have ? (good ? mark : Colour (c.text).withMultipliedAlpha (fadeOut)) : Colour (c.offText));
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        g.setFont (font (130, true)); g.drawText (have ? names[n.midi % 12] : "-", Rectangle<float> (mid - 150, 50, 300, 140), Justification::centred);
        if (have) { g.setFont (font (30, true)); g.drawText (String (n.midi / 12 - 1), Rectangle<float> (mid + 105, 140, 60, 36), Justification::centredLeft); }
        const float half = 360, y = 290; auto x = [&] (double cents) { return mid + (float) (cents / 50) * half; };
        g.setColour (Colour (c.cool).withAlpha (0.25f)); g.fillRect (Rectangle<float>::leftTopRightBottom (x (-3), y - 42, x (3), y + 42));
        for (int k = -50; k <= 50; k += 5) { const float h = k == 0 ? 42.0f : k % 10 == 0 ? 20.0f : 11.0f; g.setColour (Colour (k == 0 ? c.cool : c.line)); g.fillRect (x (k) - 1, y - h, 2.0f, h * 2); }
        g.setColour (Colour (c.dim)); g.setFont (font (14, true)); g.drawText ("FLAT", Rectangle<float> (x (-50) - 30, y + 46, 60, 20), Justification::centred); g.drawText ("SHARP", Rectangle<float> (x (50) - 30, y + 46, 60, 20), Justification::centred);
        if (have) { g.setColour (mark); g.fillRoundedRectangle (x (jlimit (-50.0, 50.0, n.cents)) - 4, y - 48, 8, 96, 4); }
        const int cents = roundToInt (std::abs (n.cents));
        g.setColour (have ? mark : Colour (c.dim)); g.setFont (font (24, true));
        g.drawText (! have ? "Play one string" : good ? "In tune" : String (cents) + (cents == 1 ? " cent" : " cents") + (n.cents < 0 ? " flat, tune up" : " sharp, tune down"), Rectangle<float> (mid - 250, y + 72, 500, 32), Justification::centred);
        g.setColour (Colour (c.dim)); g.setFont (font (15)); g.drawText (have ? String (shownHz, 1) + " Hz" : "A = 440 Hz", Rectangle<float> (mid - 150, y + 108, 300, 22), Justification::centred);
    }
    void resized() override { silent.setBounds (getWidth() / 2 - 85, getHeight() - 52, 180, 24); }
    Processor& p; ToggleButton silent; std::vector<double> recent; double shownHz = 0; int age = 1000, frame = 0;
};

// The equaliser page: set it by listening, by naming what bothers you, or by hand.
struct EqView : Component
{
    struct Plot : Component, SettableTooltipClient
    {
        explicit Plot (EqView& o) : v (o) { setTitle ("EQ curve"); setMouseCursor (MouseCursor::NormalCursor); }
        Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (12, 0).withTrimmedTop (26).withTrimmedBottom (42); }
        float x (double f) const { const auto a = area(); return a.getX() + a.getWidth() * (float) (std::log (f / 40) / std::log (16000.0 / 40)); }
        float y (double db) const { const auto a = area(); return a.getCentreY() - (float) (db / 15) * a.getHeight() / 2; }
        Point<float> dot (size_t i) const { return { x (v.shown.freq[i]), y (v.shown.gain[i]) }; }
        int near (Point<float> m) const { int k = -1; float d = 24; for (size_t i = 0; i < eqBands; ++i) if (const float e = dot (i).getDistanceFrom (m); e < d) { d = e; k = (int) i; } return k; }
        void paint (Graphics& g) override
        {
            auto& c = theme (*this); const auto b = getLocalBounds().toFloat().reduced (0.5f), a = area(); const double fs = jmax (8000.0, v.p.getSampleRate());
            g.setColour (Colour (c.panel)); g.fillRoundedRectangle (b, 8); g.setColour (Colour (c.line)); g.drawRoundedRectangle (b, 8, 1);
            for (size_t i = 0; i < eqBands; ++i)
            {
                const float l = i == 0 ? a.getX() : x (eqBand[i].lo), r = i + 1 == eqBands ? a.getRight() : x (eqBand[i].hi); const bool hot = (int) i == held || (held < 0 && (int) i == over);
                if (hot) { g.setColour (Colour (c.accent).withAlpha (0.07f)); g.fillRect (Rectangle<float>::leftTopRightBottom (l, a.getY(), r, a.getBottom())); }
                if (i > 0) { g.setColour (Colour (c.line).withAlpha (0.6f)); g.fillRect (l, a.getY(), 1.0f, a.getHeight()); }
                g.setColour (Colour (c.dim)); g.setFont (font (12)); const Rectangle<float> w (l, 0, r - l, 20);
                g.drawText ("too much: " + String (eqBand[i].tooMuch), w.withY (a.getY() - 21), Justification::centred); g.drawText ("too little: " + String (eqBand[i].tooLittle), w.withY (a.getBottom() + 2), Justification::centred);
            }
            g.setFont (font (11)); for (auto& [f, t] : std::initializer_list<std::pair<double, const char*>> { { 50, "50" }, { 100, "100" }, { 200, "200" }, { 500, "500" }, { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k Hz" } })
                g.drawText (t, Rectangle<float> (x (f) - 25, a.getBottom() + 20, 50, 16), Justification::centred);
            g.saveState(); g.reduceClipRegion (a.toNearestInt()); EqCurve k; k.set (v.shown, fs); k.switchCuts (v.shown);
            if (v.seen)   // what you hear: the measured sound with the curve applied
            {
                Path s; s.startNewSubPath (a.getX(), a.getBottom());
                for (int i = 0; i < eqPoints; ++i) { double d = 0; for (int j = -2; j <= 2; ++j) d += v.live[(size_t) jlimit (0, eqPoints - 1, i + j)] / 5; const double f = eqPointHz (i); d += (v.shown.on ? k.db (f, fs) : 0); s.lineTo (x (f), a.getBottom() - a.getHeight() * (float) jlimit (0.0, 1.0, (d + 85) / 70)); }
                s.lineTo (x (eqPointHz (eqPoints - 1)), a.getBottom()); s.closeSubPath(); g.setColour (Colour (c.cool).withAlpha (0.25f)); g.fillPath (s);
            }
            g.setColour (Colour (c.line)); g.fillRect (a.getX(), y (0), a.getWidth(), 1.0f);
            Path line; bool begun = false; for (float px = a.getX(); px <= a.getRight(); px += 3) { const float py = y (k.db (40 * std::pow (400.0, (px - a.getX()) / a.getWidth()), fs)); if (begun) line.lineTo (px, py); else line.startNewSubPath (px, py); begun = true; }
            const Colour mark (v.shown.on ? c.accent : c.offText); g.setColour (mark); g.strokePath (line, PathStrokeType (2.5f)); g.restoreState();
            for (size_t i = 0; i < eqBands; ++i) { const auto d = dot (i); g.setColour (Colour (c.panel)); g.fillEllipse (Rectangle<float> (18, 18).withCentre (d)); g.setColour (mark); g.fillEllipse (Rectangle<float> (13, 13).withCentre (d)); }
            if (const int i = held >= 0 ? held : over; i >= 0)
            {
                const auto d = dot ((size_t) i); const float f = v.shown.freq[(size_t) i], n = v.shown.gain[(size_t) i]; const String t = String (eqBand[(size_t) i].name) + "  " + (n > 0 ? "+" : "") + String (n, 1) + " dB at " + hz (f);
                auto r = Rectangle<float> (190, 22).withCentre ({ d.x, d.y + (d.y < a.getY() + 40 ? 24.0f : -24.0f) }); r.setX (jlimit (a.getX(), a.getRight() - r.getWidth(), r.getX())); g.setColour (Colour (c.knob)); g.fillRoundedRectangle (r, 5); g.setColour (Colour (c.pointer)); g.setFont (font (13, true)); g.drawText (t, r, Justification::centred);
            }
        }
        void mouseMove (const MouseEvent& e) override { const int k = near (e.position); if (k != over) { over = k; setMouseCursor (k < 0 ? MouseCursor::NormalCursor : MouseCursor::DraggingHandCursor); repaint(); } }
        void mouseExit (const MouseEvent&) override { over = -1; repaint(); }
        void mouseDown (const MouseEvent& e) override { held = near (e.position); if (held < 0) return; v.remember(); grab = dot ((size_t) held) - e.position; for (auto* q : { gain(), freq() }) q->beginChangeGesture(); }
        void mouseDrag (const MouseEvent& e) override
        {
            if (held < 0 || ! e.mouseWasDraggedSinceMouseDown()) return;
            const auto& b = eqBand[(size_t) held]; const auto a = area(); const auto m = e.position + grab; v.turnOn();
            const float n = jlimit (-eqMaxGain, eqMaxGain, (a.getCentreY() - m.y) / (a.getHeight() / 2) * 15); gain()->setValueNotifyingHost (gain()->convertTo0to1 (std::abs (n) < 0.4f ? 0.0f : n));
            freq()->setValueNotifyingHost (freq()->convertTo0to1 (jlimit (b.lo, b.hi, (float) (40 * std::pow (400.0, (m.x - a.getX()) / a.getWidth())))));
        }
        void mouseUp (const MouseEvent&) override { if (held >= 0) for (auto* q : { gain(), freq() }) q->endChangeGesture(); held = -1; repaint(); }
        void mouseDoubleClick (const MouseEvent& e) override { if (const int k = near (e.position); k >= 0) { auto s = v.p.eq (v.a); s.gain[(size_t) k] = 0; s.freq[(size_t) k] = eqBand[(size_t) k].freq; v.change (s, {}); } }
        RangedAudioParameter* gain() const { return v.p.state.getParameter (Processor::paramId (v.a, eqBand[(size_t) held].id)); }
        RangedAudioParameter* freq() const { return v.p.state.getParameter (Processor::paramId (v.a, eqBand[(size_t) held].freqId)); }
        EqView& v; int held = -1, over = -1; Point<float> grab;
    };
    static String hz (float f) { return f < 1000 ? String (roundToInt (f)) + " Hz" : String (f / 1000, 1) + " kHz"; }

    explicit EqView (Processor& pr) : p (pr), plot (*this)
    {
        setTitle ("EQ"); goal.addItemList ({ "Playing on its own", "With a band or track", "Lead over a track" }, 1); goal.setSelectedId (1, dontSendNotification); goal.setTitle ("What is this sound for?"); goal.setTooltip ("On its own keeps the lows. With a band makes room for bass and drums. Lead also lifts the mids, so solos stand out.");
        listen.setTooltip ("Listens while you play, then sets the EQ for this sound. Undo brings the old one back."); listen.onClick = [this] { if (hearing) stop ("Stopped. Nothing was changed."); else start(); };
        for (auto& f : eqFixes) { auto* b = fixes.add (new TextButton (f.name)); b->setTooltip (f.why); b->onClick = [this, &f] { stop ({}); auto s = p.eq (a); const bool moved = applyFix (s, f); change (s, moved ? String (f.why) + " Press again for more." : String (f.limit)); }; addAndMakeVisible (b); }
        undo.setTooltip ("Takes back the last EQ change"); undo.onClick = [this] { if (past.empty()) return; stop ({}); const auto s = past.back(); past.pop_back(); p.setEq (a, s); say ("Undone."); sync(); };
        flat.setTooltip ("Sets every band back to zero"); flat.onClick = [this] { stop ({}); EqSettings s; s.on = p.eq (a).on; change (s, "Flat: the EQ changes nothing now."); };
        on.setButtonText ("EQ ON"); on.setTooltip (helpFor (0, "eqOn"));
        for (Component* c : std::initializer_list<Component*> { &goal, &listen, &undo, &flat, &on, &plot }) addAndMakeVisible (c);
    }
    void show (size_t artist)
    {
        a = artist; sound = p.soundName (a); past.clear(); hearing = false; knobs.clear(); onAtt.reset();
        onAtt = std::make_unique<APVTS::ButtonAttachment> (p.state, Processor::paramId (a, "eqOn"), on);
        auto add = [this] (const char* id, const String& label) { auto* k = knobs.add (new Knob (p.state, Processor::paramId (a, id), label, helpFor (a, id))); k->slider.onDragStart = [this] { remember(); turnOn(); }; addAndMakeVisible (k); };
        add ("eqLowCut", "LOW CUT"); for (auto& b : eqBand) add (b.id, String (b.name).toUpperCase()); add ("eqHighCut", "HIGH CUT");
        greet(); sync(); resized();
    }
    void greet() { say ("New to EQ? Press Listen and play. Then switch EQ ON off and on to compare; the volume stays the same."); }
    void visibilityChanged() override { if (isVisible()) { for (auto& h : p.heard) h.clear(); seen = false; p.listening = true; } else { p.listening = false; hearing = false; sync(); } }
    void remember() { const auto s = p.eq (a); if (past.empty() || past.back() != s) past.push_back (s); if (past.size() > 50) past.erase (past.begin()); sync(); }
    void turnOn() { if (auto* q = p.state.getParameter (Processor::paramId (a, "eqOn")); q->getValue() < 0.5f) { q->beginChangeGesture(); q->setValueNotifyingHost (1); q->endChangeGesture(); } }
    void change (const EqSettings& s, const String& text) { remember(); p.setEq (a, s); if (text.isNotEmpty()) say (text); sync(); }
    void say (const String& t) { message = t; repaint(); }
    void sync() { undo.setEnabled (! past.empty()); listen.setButtonText (hearing ? "Stop" : "Listen"); listen.setToggleState (hearing, dontSendNotification); repaint(); }
    void start() { ear.clear(); hearing = true; waited = 0; last = Time::getMillisecondCounterHiRes(); say ("Play what you would normally play with this sound, on low and high strings."); sync(); }
    void stop (const String& t) { if (! hearing) return; hearing = false; if (t.isNotEmpty()) say (t); sync(); }
    void finish()
    {
        hearing = false; const auto on01 = [this] (const char* id) { return p.state.getRawParameterValue (id)->load(); }; const bool bass = on01 ("thick") > 0.5f && on01 ("thickBass") > 0.01f; const auto goalNow = (EqGoal) jmax (0, goal.getSelectedId() - 1); const auto s = ear.suggest (goalNow, bass); StringArray done;
        for (size_t i = 0; i < eqBands; ++i) if (const float n = s.gain[i]; n != 0) done.add (String (eqBand[i].name) + (n > 0 ? " +" : " ") + String (n, 1));
        change (s, done.isEmpty() ? bass ? String ("Already well balanced. Nothing needed changing.") : "Already well balanced. Only the rumble below " + hz (s.lowCut) + " was cut." : "Done: " + done.joinIntoString (", ") + " dB. Switch EQ ON off and on to compare. Undo takes it back.");
    }
    void tick()
    {
        if (const auto now = p.soundName (a); now != sound) { sound = now; past.clear(); stop ({}); greet(); sync(); }
        if (! isVisible()) return;
        const double fs = p.getSampleRate(), t = Time::getMillisecondCounterHiRes(), dt = jmin (0.1, (t - last) / 1000); last = t; bool sounding = false;
        if (fs > 0)
            if (const auto l = p.heard[0].latest (eqWindow (fs)), r = p.heard[1].latest (eqWindow (fs)); ! l.empty() && l.size() == r.size())
            {
                // The feed stands still when the host stops calling the plugin: that is silence, not a held note.
                const auto stamp = p.heard[0].written(); const bool fresh = stamp != lastStamp; lastStamp = stamp; EqSpectrum s; if (fresh) s = eqSpectrum (l, r, fs); else s.fill (-140);
                for (size_t i = 0; i < s.size(); ++i) live[i] = seen ? live[i] + (s[i] > live[i] ? 0.5 : 0.12) * (s[i] - live[i]) : s[i];
                seen = true; if (hearing && fresh) sounding = ear.add (s, dt);
            }
        if (hearing)
        {
            waited = sounding ? 0 : waited + dt;
            if (ear.progress() >= 1) finish();
            else if (waited > 20) stop ("Heard nothing. Check that the IN meter moves. In a DAW, arm the track and turn monitoring on, or play back a recording.");
            else repaint();
        }
        const auto s = p.eq (a); if (s != shown) { shown = s; repaint(); } else plot.repaint();
    }
    void paint (Graphics& g) override
    {
        auto& c = theme (*this);
        auto card = [&] (Rectangle<int> r, const String& t, const String& s) { const auto b = r.toFloat().reduced (0.5f); g.setColour (Colour (c.panel)); g.fillRoundedRectangle (b, 8); g.setColour (Colour (c.line)); g.drawRoundedRectangle (b, 8, 1); r = r.reduced (12, 9); g.setColour (Colour (c.text)); g.setFont (font (13, true)); g.drawText (t, r.removeFromTop (18), Justification::centredLeft); g.setColour (Colour (c.dim)); g.setFont (font (12)); g.drawText (s, r.removeFromTop (16), Justification::centredLeft); };
        card (autoBox, "SET IT FOR ME", "Choose what the sound is for, press Listen and play for 8 seconds"); card (fixBox, "WHAT BOTHERS YOU?", "Press a word, listen, press again for more"); card (knobBox, {}, {});
        if (hearing) { auto b = Rectangle<float> ((float) autoBox.getX() + 12, (float) autoBox.getBottom() - 15, (float) autoBox.getWidth() - 24, 6); g.setColour (Colour (c.track)); g.fillRoundedRectangle (b, 3); g.setColour (Colour (c.accent)); g.fillRoundedRectangle (b.withWidth (jmax (6.0f, b.getWidth() * (float) ear.progress())), 3); }
        g.setColour (Colour (c.text)); g.setFont (font (14)); g.drawFittedText (message, messageBox, Justification::centredLeft, 2);
    }
    void resized() override
    {
        auto r = getLocalBounds(); auto top = r.removeFromTop (112); autoBox = top.removeFromLeft (440); top.removeFromLeft (8); fixBox = top;
        auto q = autoBox.reduced (12, 0).withTrimmedTop (50).withHeight (34); listen.setBounds (q.removeFromRight (110)); q.removeFromRight (8); goal.setBounds (q);
        auto f = fixBox.reduced (12, 0).withTrimmedTop (48).withTrimmedBottom (8); const int w = (f.getWidth() - 18) / 4; for (int i = 0; i < fixes.size(); ++i) fixes[i]->setBounds (f.getX() + (i % 4) * (w + 6), f.getY() + (i / 4) * 29, w, 25);
        r.removeFromTop (4); auto bar = r.removeFromTop (36); on.setBounds (bar.removeFromLeft (84).withTrimmedLeft (4)); flat.setBounds (bar.removeFromRight (64).reduced (0, 4)); bar.removeFromRight (6); undo.setBounds (bar.removeFromRight (64).reduced (0, 4)); messageBox = bar.reduced (8, 0); r.removeFromTop (4);
        knobBox = r.removeFromBottom (128); r.removeFromBottom (8); plot.setBounds (r);
        auto k = knobBox.reduced (12, 6); const int n = jmax (1, knobs.size()); for (int i = 0; i < knobs.size(); ++i) knobs[i]->setBounds (k.getX() + i * k.getWidth() / n, k.getY(), k.getWidth() / n, k.getHeight());
    }
    Processor& p; size_t a = 0; EqSettings shown; EqSpectrum live {}; bool seen = false, hearing = false; double waited = 0, last = 0; size_t lastStamp = 0; EqListener ear; std::vector<EqSettings> past; String message, sound;
    ComboBox goal; TextButton listen, undo { "Undo" }, flat { "Flat" }; ToggleButton on; OwnedArray<TextButton> fixes; OwnedArray<Knob> knobs; std::unique_ptr<APVTS::ButtonAttachment> onAtt; Plot plot; Rectangle<int> autoBox, fixBox, messageBox, knobBox;
};

// Explains the window and every control of the selected artist, in the order they appear.
struct HelpView : Component
{
    struct Card { String title, about; std::vector<std::pair<String, String>> lines; Rectangle<float> area; };
    struct Page : Component
    {
        static constexpr float pad = 14, label = 96;
        static float height (const String& t, float w, float size) { AttributedString a (t); a.setFont (font (size)); TextLayout l; l.createLayout (a, w); return std::ceil (l.getHeight()); }
        static void text (Graphics& g, const String& t, Rectangle<float> r, float size, Colour c) { AttributedString a (t); a.setFont (font (size)); a.setColour (c); a.draw (g, r); }
        void arrange (int width)
        {
            const float gap = 8, w = ((float) width - gap) / 2; float y[2] = { 0, 0 };
            for (auto& c : cards)
            {
                float h = pad * 2 + 22 + height (c.about, w - 2 * pad, 15) + 4; for (auto& l : c.lines) h += 6 + height (l.second, w - 2 * pad - label, 14);
                const int k = y[1] < y[0] ? 1 : 0; c.area = { (float) k * (w + gap), y[k], w, h }; y[k] += h + gap;
            }
            setSize (width, (int) std::ceil (jmax (y[0], y[1]) - gap));
        }
        void paint (Graphics& g) override
        {
            auto& t = theme (*this);
            for (auto& c : cards)
            {
                const auto b = c.area.reduced (0.5f); g.setColour (Colour (t.panel)); g.fillRoundedRectangle (b, 8); g.setColour (Colour (t.line)); g.drawRoundedRectangle (b, 8, 1);
                auto r = c.area.reduced (pad); g.setColour (Colour (t.text)); g.setFont (font (15, true)); g.drawText (c.title, r.removeFromTop (22), Justification::topLeft);
                text (g, c.about, r.removeFromTop (height (c.about, r.getWidth(), 15)), 15, Colour (t.text)); r.removeFromTop (4);
                for (auto& l : c.lines)
                {
                    r.removeFromTop (6); auto row = r.removeFromTop (height (l.second, r.getWidth() - label, 14)); g.setColour (Colour (t.cool)); g.setFont (font (12, true));
                    g.drawText (l.first, row.removeFromLeft (label).withHeight (17), Justification::centredLeft); text (g, l.second, row, 14, Colour (t.text));
                }
            }
        }
        std::vector<Card> cards;
    };
    HelpView() { setTitle ("Help"); view.setViewedComponent (&page, false); view.setScrollBarsShown (true, false); view.setScrollBarThickness (12); addAndMakeVisible (view); }
    void show (size_t a, bool app)
    {
        auto& cards = page.cards; cards.clear();
        cards.push_back ({ "THE WINDOW", "Signal runs from the top left to the bottom right. A dot beside a section's name turns it on or off. Hold the pointer over any control for a short explanation.", {
            { "Artist tabs", "Each artist or amp has its own controls, effects and sounds, and keeps its own settings while you switch." }, { "Sound menu", "Ready-made tones to start from. The song named under it is a pointer, not a copy." },
            { "Reset", "Puts every knob back to the selected sound. The EQ stays; it has its own Flat button." }, { "EQ", "Shapes the finished sound. \"EQ: on\" means it is active for this sound." }, { "Tuner", "Tunes the guitar. The output is muted until you close it, unless you turn that off." },
            { "Updates", "Looks for new sounds and versions. It says so when one is ready to install." },
            { "IN meter", "Your guitar. Hard strums should reach the shaded band." }, { "OUT meter", "The finished sound. Red means too loud: lower OUTPUT." }, { "HUMBUCKER", helpFor (a, "*humbucker") },
            { "Knobs", "Drag up or down. Double-click for the default, or click the number to type a value." } }, {} });
        for (auto& row : artists()[a].rows) for (auto& d : row)
        {
            Card c { d.title, helpFor (a, d.switchId != nullptr ? d.switchId : d.title), {}, {} };
            if (d.choiceId != nullptr) c.lines.push_back ({ "Menu", helpFor (a, d.choiceId) });
            for (auto* k : d.knobs) c.lines.push_back ({ Section::labelOf (a, k), helpFor (a, k) });
            cards.push_back (std::move (c));
        }
        Card c { "THICKEN", helpFor (a, "*thick"), { { "DOUBLE", helpFor (a, "*thickDouble") }, { "BASS", helpFor (a, "*thickBass") } }, {} };
        Card e { "EQ PAGE", helpFor (a, "eqOn"), { { "Listen", helpFor (a, "eqListen") }, { "Words", helpFor (a, "eqWords") }, { "Dots", helpFor (a, "eqDots") }, { "LOW CUT", helpFor (a, "eqLowCut") } }, {} };
        for (auto& b : eqBand) e.lines.push_back ({ String (b.name).toUpperCase(), helpFor (a, b.id) });
        e.lines.push_back ({ "HIGH CUT", helpFor (a, "eqHighCut") });
        if (app) cards.back().lines.push_back ({ "TEMPO", helpFor (a, "*tempo") });
        cards.push_back (std::move (c)); cards.push_back (std::move (e)); resized(); page.repaint(); view.setViewPosition (0, 0);
    }
    void resized() override { view.setBounds (getLocalBounds()); if (getWidth() > 0) page.arrange (getWidth() - 20); }
    Page page; Viewport view;
};

struct Panel : Component, private ChangeListener
{
    static constexpr int W = 1000, strip = 52, H = 700 + strip + 8;
    Panel (Processor& pr, Look& l) : p (pr), look (l), tunerView (pr), eqView (pr), thicken (pr.state)
    {
        for (size_t a = 0; a < artists().size(); ++a)
        {
            auto* b = tabs.add (new TextButton (artists()[a].name)); b->setClickingTogglesState (false); b->setTitle ("Artist: " + String (artists()[a].name));
            b->setConnectedEdges ((a > 0 ? Button::ConnectedOnLeft : 0) | (a + 1 < artists().size() ? Button::ConnectedOnRight : 0));
            b->onClick = [this, a] { p.selectArtist (a); tick(); }; addAndMakeVisible (b);
        }
        sounds.setTitle ("Sound"); sounds.onChange = [this] { const auto& all = lib->sounds[shown]; if (const int i = sounds.getSelectedId() - 1; isPositiveAndBelow (i, (int) all.size())) load (i); };
        prev.onClick = [this] { step (-1); }; next.onClick = [this] { step (1); }; prev.setTitle ("Previous sound"); next.setTitle ("Next sound");
        reset.setTooltip ("Put every control back to the selected sound"); reset.onClick = [this] { if (auto* s = lib->find (shown, p.soundName (shown))) p.applySound (shown, *s); };
        hb.setButtonText ("HUMBUCKER"); hb.setTooltip (helpFor (0, "*humbucker")); hbAtt = std::make_unique<APVTS::ButtonAttachment> (p.state, "humbucker", hb);
        update.onClick = [this] { if (p.updater->status().state == Updater::Available) p.updater->install(); else showMenu(); };
        for (Component* c : std::initializer_list<Component*> { &sounds, &prev, &next, &reset, &equal, &tune, &help, &hb, &update, &mIn, &mOut, &thicken }) addAndMakeVisible (c);
        equal.setTooltip ("Shapes the finished sound. It can set itself while you play."); equal.onClick = [this] { open (eqView.isVisible() ? nullptr : &eqView); }; addChildComponent (eqView);
        tune.setTooltip ("Tunes the guitar from its dry signal"); tune.onClick = [this] { open (tunerView.isVisible() ? nullptr : &tunerView); }; addChildComponent (tunerView);
        help.setTooltip ("Explains every control"); help.onClick = [this] { open (helpView.isVisible() ? nullptr : &helpView); }; addChildComponent (helpView);
        setSize (W, H); show (p.artist()); p.updater->addChangeListener (this); refreshUpdate(); p.updater->checkIfDue();
    }
    ~Panel() override { p.tuning = false; p.updater->removeChangeListener (this); }

    void show (size_t a)
    {
        shown = a; look.use (artists()[a].theme); for (size_t i = 0; i < artists().size(); ++i) tabs[(int) i]->setToggleState (i == a, dontSendNotification);
        sections.clear(); const bool app = p.wrapperType == AudioProcessor::wrapperType_Standalone;
        for (auto& row : artists()[a].rows) for (auto& d : row) addAndMakeVisible (sections.add (new Section (p.state, a, d, app)));
        if (app) { auto* out = sections.getLast(); out->addKnob (p.state, "tempo", "TEMPO", helpFor (a, "*tempo")); out->subtitle = "Level and app tempo"; }   // a DAW supplies its own tempo
        helpView.show (a, app); eqView.show (a); open (eqView.isVisible() ? (Component*) &eqView : tunerView.isVisible() ? (Component*) &tunerView : helpView.isVisible() ? &helpView : nullptr); refill(); resized(); getTopLevelComponent()->sendLookAndFeelChange(); getTopLevelComponent()->repaint();
    }
    void open (Component* page)      // the EQ, the tuner or the help in place of the controls, or null for the controls
    {
        tunerView.setVisible (page == &tunerView); helpView.setVisible (page == &helpView); eqView.setVisible (page == &eqView); equal.setToggleState (page == &eqView, dontSendNotification); tune.setToggleState (page == &tunerView, dontSendNotification); help.setToggleState (page == &helpView, dontSendNotification);
        for (auto* s : sections) s->setVisible (page == nullptr);
        thicken.setVisible (page == nullptr);
    }
    void refill()
    {
        lib = p.updater->library(); sounds.clear (dontSendNotification); int id = 0;
        for (auto& s : lib->sounds[shown]) sounds.addItem (s.name, ++id);
        name = {}; syncName();
    }
    void syncName()
    {
        const auto now = p.soundName (shown); if (now == name) return;
        name = now; int id = 0; const auto& all = lib->sounds[shown]; for (size_t i = 0; i < all.size(); ++i) if (all[i].name == now) id = (int) i + 1;
        if (id > 0) sounds.setSelectedId (id, dontSendNotification); else sounds.setText (now, dontSendNotification);   // a sound that was since removed keeps its saved settings
        repaint (0, 0, W, 130);
    }
    void load (int i) { const auto& s = lib->sounds[shown][(size_t) i]; if (s.name != p.soundName (shown)) p.applySound (shown, s); syncName(); }
    void step (int d) { const int n = (int) lib->sounds[shown].size(); const int i = sounds.getSelectedId() - 1; load (i < 0 ? 0 : (i + d + n) % n); }
    void tick()
    {
        mIn.feed (p.level[0].exchange (0)); mOut.feed (p.level[1].exchange (0)); tunerView.tick();
        if (p.artist() != shown) show (p.artist()); else syncName();
        eqView.tick(); equal.setButtonText (p.eq (shown).on ? "EQ: on" : "EQ");
    }

    void changeListenerCallback (ChangeBroadcaster*) override { if (p.updater->library() != lib) refill(); refreshUpdate(); }
    void refreshUpdate()
    {
        const auto s = p.updater->status(); String t ("Updates"), tip ("Version " TS_VERSION);
        if (s.state == Updater::Checking) t = "Checking...";
        if (s.state == Updater::Available) { t = "Update to " + s.version; tip = "Downloads and installs it now. Your sound keeps playing. " + s.notes; }
        if (s.state == Updater::Installing) t = "Updating " + String (roundToInt (s.progress * 100)) + "%";
        if (s.state == Updater::NeedsRestart) { t = "Restart to finish"; tip = "Version " + s.version + " is installed. Save your project and restart " + host() + " to use it."; }
        if (s.state == Updater::Failed) tip = s.message;
        update.setButtonText (t); update.setTooltip (tip); update.setToggleState (s.state == Updater::Available || s.state == Updater::NeedsRestart, dontSendNotification);
    }
    String host() const { return p.wrapperType == AudioProcessor::wrapperType_Standalone ? "Tone Shelf" : "your DAW"; }
    void showMenu()
    {
        const auto s = p.updater->status(); PopupMenu m; m.addSectionHeader ("Version " TS_VERSION ", sounds " + String (lib->revision));
        if (s.state == Updater::NeedsRestart) m.addItem ("Version " + s.version + " is installed. Restart " + host() + " to use it.", false, false, nullptr);
        if (s.message.isNotEmpty()) m.addItem (s.message, false, false, nullptr);
        auto& u = *p.updater; const bool busy = s.state == Updater::Checking || s.state == Updater::Installing;
        m.addItem ("Check for updates now", ! busy, false, [&u] { u.check(); });
        m.addItem ("Check automatically", true, u.autoCheck(), [&u] { u.setAutoCheck (! u.autoCheck()); });
        m.addItem ("Open the download page", [] { URL (Updater::releasePage()).launchInDefaultBrowser(); });
        m.setLookAndFeel (&look); m.showMenuAsync (PopupMenu::Options().withTargetComponent (update).withParentComponent (getParentComponent()));
    }

    void paint (Graphics& g) override
    {
        auto& c = look.c; g.fillAll (Colour (c.bg)); g.setColour (Colour (c.text)); g.setFont (font (24, true)); g.drawText ("Tone Shelf", 20, 14, 140, 32, Justification::centredLeft);
        if (auto* s = lib->find (shown, name))
        {
            g.setFont (font (14)); g.drawFittedText (s->note, 20, 94, 720, 18, Justification::centredLeft, 1);
            if (s->reference.isNotEmpty()) { g.setColour (Colour (c.cool)); g.setFont (font (14, true)); g.drawFittedText ("Reference: " + s->reference, 20, 112, 720, 18, Justification::centredLeft, 1); }
        }
    }
    void resized() override
    {
        auto top = Rectangle<int> (166, 14, 664, 32); const int w = jmin (150, top.getWidth() / jmax (1, tabs.size())); for (auto* t : tabs) t->setBounds (top.removeFromLeft (w));
        update.setBounds (W - 16 - 140, 14, 140, 32);
        prev.setBounds (20, 56, 32, 32); sounds.setBounds (58, 56, 260, 32); next.setBounds (324, 56, 32, 32); reset.setBounds (366, 56, 72, 32); equal.setBounds (446, 56, 72, 32); tune.setBounds (526, 56, 72, 32); help.setBounds (606, 56, 72, 32);
        for (Component* c : std::initializer_list<Component*> { &eqView, &tunerView, &helpView }) c->setBounds (Rectangle<int> (W, H).reduced (16).withTrimmedTop (122));
        mIn.setBounds (740, 58, 244, 16); mOut.setBounds (740, 80, 244, 16); hb.setBounds (768, 102, 130, 20);
        if (sections.isEmpty()) return;
        auto r = Rectangle<int> (W, H).reduced (16).withTrimmedTop (122); thicken.setBounds (r.removeFromBottom (strip)); r.removeFromBottom (8); const auto& rows = artists()[shown].rows; const int gap = 8, h = (r.getHeight() - gap * ((int) rows.size() - 1)) / (int) rows.size(); int i = 0;
        for (auto& row : rows)
        {
            auto q = r.removeFromTop (h); r.removeFromTop (gap); int total = 0; for (auto& d : row) total += d.weight;
            const int avail = q.getWidth() - gap * ((int) row.size() - 1); size_t k = 0;
            for (auto& d : row) { sections[i++]->setBounds (++k == row.size() ? q : q.removeFromLeft (avail * d.weight / total)); q.removeFromLeft (gap); }
        }
    }
    Processor& p; Look& look; size_t shown = 0; std::shared_ptr<const Library> lib; String name;
    OwnedArray<TextButton> tabs; OwnedArray<Section> sections; ComboBox sounds; TextButton prev { "<" }, next { ">" }, reset { "Reset" }, equal { "EQ" }, tune { "Tuner" }, help { "Help" }, update; ToggleButton hb; Meter mIn { "IN" }, mOut { "OUT" }; TunerView tunerView; EqView eqView; HelpView helpView; ThickenStrip thicken;
    std::unique_ptr<APVTS::ButtonAttachment> hbAtt;
};

class Editor : public AudioProcessorEditor, Timer
{
public:
    explicit Editor (Processor& pr) : AudioProcessorEditor (pr), p (pr), look (artists()[pr.artist()].theme)
    {
        const float s = p.scale; setLookAndFeel (&look); panel = std::make_unique<Panel> (pr, look); addAndMakeVisible (*panel); panel->sendLookAndFeelChange();
        setResizable (true, true); getConstrainer()->setFixedAspectRatio ((double) Panel::W / Panel::H); setResizeLimits (600, 600 * Panel::H / Panel::W, 2000, 2000 * Panel::H / Panel::W);
        setSize (roundToInt (Panel::W * s), roundToInt (Panel::H * s)); startTimerHz (30);
    }
    ~Editor() override { panel.reset(); setLookAndFeel (nullptr); }
    void paint (Graphics& g) override { g.fillAll (Colour (look.c.bg)); }
    void resized() override { p.scale = (float) getWidth() / (float) Panel::W; if (panel) panel->setTransform (AffineTransform::scale (p.scale)); }
private:
    void timerCallback() override { panel->tick(); }
    Processor& p; Look look; std::unique_ptr<Panel> panel; TooltipWindow tips { this };
};
AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
