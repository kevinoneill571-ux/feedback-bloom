#include "PluginEditor.h"

using namespace juce;

namespace
{
    const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    String noteName (int midi) { return String (noteNames[midi % 12]) + String (midi / 12 - 1); }

    std::function<String (double)> formatFor (const String& id)
    {
        if (id == "distance") return [] (double v) { return String (v, 2) + " m"; };
        if (id == "angle")    return [] (double v) { return String (v * 5.0, 2) + " ms"; };
        if (id == "feedback" || id == "drive") return [] (double v) { return String (v, 2) + "x"; };
        if (id == "focus")    return [] (double v) { return String (v, 1); };
        if (id == "release" || id == "sustain") return [] (double v) { return String (v, 1) + " s"; };
        if (id == "compThreshold" || id == "limitCeiling") return [] (double v) { return String (v, 1) + " dB"; };
        if (id == "compSplit") return [] (double v) { return String (roundToInt (v)) + " Hz"; };
        if (id == "tone")     return [] (double v) { return String (roundToInt (600.0 * std::pow (2.0, v * 4.5))) + " Hz"; };
        return [] (double v) { return String (roundToInt (v * 100.0)) + "%"; };
    }
}

// ---------------------------------------------------------------------------
BloomLookAndFeel::BloomLookAndFeel()
{
    setColour (Slider::textBoxTextColourId, ui::dim);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (ComboBox::backgroundColourId, ui::panel2);
    setColour (ComboBox::outlineColourId, ui::line);
    setColour (ComboBox::textColourId, ui::text);
    setColour (ComboBox::arrowColourId, ui::accent);
    setColour (PopupMenu::backgroundColourId, ui::panel2);
    setColour (PopupMenu::highlightedBackgroundColourId, ui::accent);
    setColour (PopupMenu::highlightedTextColourId, Colour (0xff1a1006));
    setColour (ToggleButton::textColourId, ui::text);
    setColour (ToggleButton::tickColourId, ui::accent);
    setColour (ToggleButton::tickDisabledColourId, ui::dim);
    setColour (TextButton::textColourOffId, ui::text);
    setColour (TextButton::textColourOnId, ui::text);
    setColour (TooltipWindow::backgroundColourId, ui::panel2);
}

void BloomLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                         float a0, float a1, Slider&)
{
    auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float r = jmin (b.getWidth(), b.getHeight()) / 2.0f, cx = b.getCentreX(), cy = b.getCentreY();
    const float ang = a0 + pos * (a1 - a0), track = 4.0f;

    Path bgArc; bgArc.addCentredArc (cx, cy, r - track, r - track, 0, a0, a1, true);
    g.setColour (ui::line); g.strokePath (bgArc, PathStrokeType (track, PathStrokeType::curved, PathStrokeType::rounded));
    Path valArc; valArc.addCentredArc (cx, cy, r - track, r - track, 0, a0, ang, true);
    g.setColour (ui::accent); g.strokePath (valArc, PathStrokeType (track, PathStrokeType::curved, PathStrokeType::rounded));

    const float kr = r - track * 2.5f;
    g.setGradientFill (ColourGradient (Colour (0xff3a3a3a), cx, cy - kr, Colour (0xff1e1e1e), cx, cy + kr, false));
    g.fillEllipse (cx - kr, cy - kr, kr * 2, kr * 2);
    g.setColour (Colour (0xff0e0e0e)); g.drawEllipse (cx - kr, cy - kr, kr * 2, kr * 2, 1.0f);
    Path ptr; ptr.addRoundedRectangle (-1.5f, -kr + 3.0f, 3.0f, kr * 0.45f, 1.5f);
    g.setColour (ui::gold); g.fillPath (ptr, AffineTransform::rotation (ang).translated (cx, cy));
}

void BloomLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = down || b.getToggleState();
    g.setColour (on ? ui::red : (over ? Colour (0xff2e2e2e) : ui::panel2));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (on ? ui::red.brighter (0.3f) : Colour (0xff444444));
    g.drawRoundedRectangle (r, 8.0f, 1.0f);
}

// ---------------------------------------------------------------------------
void StringsDisplay::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (Colour (0xff0c0c0c)); g.fillRoundedRectangle (b, 8.0f);
    const int N = fb::FeedbackLoop::numStrings;
    const float labelH = 14.0f, H = b.getHeight() - labelH - 6.0f, bw = (b.getWidth() - 8.0f) / (float) N;
    g.setFont (FontOptions (10.0f));
    for (int i = 0; i < N; ++i)
    {
        const float e = jmin (1.0f, std::sqrt (loop.meterEnergy[(size_t) i].load() * 6.0f));
        const float gt = loop.meterGate[(size_t) i].load();
        const float h = jmax (1.0f, e * H);
        const float x = 4.0f + (float) i * bw;
        if (gt > 0.05f)
            g.setColour (Colour::fromFloatRGBA (1.0f, (210.0f - gt * 90.0f) / 255.0f, (122.0f - gt * 80.0f) / 255.0f,
                                                0.35f + 0.65f * jmin (1.0f, e * 2.0f)));
        else
            g.setColour (ui::cool.withAlpha (0.5f));
        g.fillRect (x + 1.0f, 4.0f + H - h, bw - 2.0f, h);
        const int midi = fb::FeedbackLoop::lowNote + i;
        if (midi % 12 == 0)
        {
            g.setColour (ui::dim);
            g.drawText (noteName (midi), Rectangle<float> (x, b.getBottom() - labelH - 2.0f, 30.0f, labelH), Justification::left);
        }
    }
}

// ---------------------------------------------------------------------------
FeedbackBloomEditor::FeedbackBloomEditor (FeedbackBloomProcessor& p)
    : AudioProcessorEditor (p), proc (p), strings (p.loop)
{
    setLookAndFeel (&lnf);

    auto make = [this] (const char* id, const char* label, const char* tip) {
        auto k = std::make_unique<Knob>();
        k->id = id; k->label = label;
        k->slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k->slider.setTextBoxStyle (Slider::TextBoxBelow, true, 90, 16);
        k->slider.setTooltip (tip);
        k->slider.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        k->slider.setColour (Slider::textBoxTextColourId, ui::dim);
        k->att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->slider);
        k->slider.textFromValueFunction = formatFor (id);
        k->slider.updateText();
        addAndMakeVisible (k->slider);
        knobs.push_back (std::move (k));
        return knobs.back().get();
    };

    groups = {
        { "PLAYER", { make ("distance", "Distance", "Closer = more feedback, shorter delay"),
                      make ("angle", "Angle", "Shifts the loop's phase: picks which harmonic blooms"),
                      make ("sway", "Sway", "Slow body movement: makes harmonics jump") }, {} },
        { "LOOP", { make ("feedback", "Feedback", "Loop gain. Whether a note blooms also depends on Angle"),
                    make ("harmonic", "Harmonic", "Favour upper harmonics (octave, 12th)"),
                    make ("focus", "Focus", "Low = every string rings in, high = only the played notes"),
                    make ("release", "Release", "How long a note keeps feeding after it fades") }, {} },
        { "STRINGS", { make ("sustain", "Sustain", "String ring time: longer = slower, smoother bloom"),
                       make ("sympathy", "Sympathy", "How much the input itself sets the strings ringing") }, {} },
        { "AMP", { make ("drive", "Drive", "Grit and compression"),
                   make ("tone", "Tone", "Amp tone"),
                   make ("squeal", "Squeal", "The ugly microphonic pickup whistle") }, {} },
        { "DYNAMICS", { make ("compThreshold", "Threshold", "Overtone compressor: lower = more taming. Watch Comp GR"),
                        make ("overtoneFocus", "Focus", "0% = compress the whole sound, 100% = only the band above Split"),
                        make ("compSplit", "Split", "Where the overtone band starts"),
                        make ("compSpeed", "Speed", "Slow and smooth, or fast and grabby"),
                        make ("limitCeiling", "Limiter", "Output peak limiter ceiling: nothing gets past it") }, {} },
        { "OUTPUT", { make ("mix", "Mix", "Dry / amp balance"),
                      make ("output", "Volume", "Output level") }, {} },
    };

    addAndMakeVisible (strings);

    int id = 1;
    for (auto& pr : FeedbackBloomProcessor::presets()) presetBox.addItem (pr.name, id++);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    dampButton.setTooltip ("Hand on the strings: hold to choke the loop");
    dampButton.onStateChange = [this] { const bool down = dampButton.isDown(); if (down != dampHeld) setDamp (down); };
    addAndMakeVisible (dampButton);

    holdButton.setTooltip ("Keep feeding the strings forever");
    holdAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "hold", holdButton);
    addAndMakeVisible (holdButton);

    setSize (1100, 594);
    startTimerHz (30);
}

FeedbackBloomEditor::~FeedbackBloomEditor() { setLookAndFeel (nullptr); }

void FeedbackBloomEditor::setDamp (bool on)
{
    dampHeld = on;
    if (auto* prm = proc.apvts.getParameter ("damp"))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (on ? 1.0f : 0.0f);
        prm->endChangeGesture();
    }
}

void FeedbackBloomEditor::timerCallback()
{
    const int N = fb::FeedbackLoop::numStrings;
    int best = 0;
    for (int i = 0; i < N; ++i)
        if (proc.loop.meterEnergy[(size_t) i].load() > proc.loop.meterEnergy[(size_t) best].load()) best = i;
    loudest = proc.loop.meterEnergy[(size_t) best].load() > 0.002f
                ? noteName (fb::FeedbackLoop::lowNote + best) + "  " + String (fb::FeedbackLoop::noteFrequency (best), 1) + " Hz"
                : String ("-");
    const float db = Decibels::gainToDecibels (proc.loop.meterRms.load(), -100.0f);
    level = db < -70.0f ? String ("silent") : String (db, 1) + " dBFS";
    compGr = jmax (proc.loop.meterCompGr.load(), compGr * 0.85f);
    limitGr = jmax (proc.loop.meterLimitGr.load(), limitGr * 0.85f);
    dampButton.setToggleState (proc.apvts.getRawParameterValue ("damp")->load() > 0.5f, dontSendNotification);
    strings.repaint();
    repaint (0, 222, getWidth(), 24);
}

void FeedbackBloomEditor::paint (Graphics& g)
{
    g.fillAll (ui::bg);
    g.setColour (ui::text); g.setFont (FontOptions (22.0f, Font::bold));
    g.drawText ("FEEDBACK", 22, 14, 120, 28, Justification::left);
    g.setColour (ui::accent);
    g.drawText ("BLOOM", 134, 14, 100, 28, Justification::left);
    g.setColour (ui::dim); g.setFont (FontOptions (12.0f));
    g.drawText ("amp > room > strings feedback loop", 236, 14, 300, 28, Justification::left);

    g.setFont (FontOptions (13.0f));
    g.setColour (ui::dim);  g.drawText ("Loudest string:", 22, 222, 100, 24, Justification::left);
    g.setColour (ui::text); g.drawText (loudest, 122, 222, 160, 24, Justification::left);
    g.setColour (ui::dim);  g.drawText ("Output:", 300, 222, 60, 24, Justification::left);
    g.setColour (ui::text); g.drawText (level, 356, 222, 120, 24, Justification::left);
    auto grMeter = [&] (int x, const char* name, float db) {
        g.setColour (ui::dim); g.drawText (name, x, 222, 70, 24, Justification::left);
        const Rectangle<float> track ((float) x + 70.0f, 231.0f, 120.0f, 6.0f);
        g.setColour (ui::line); g.fillRoundedRectangle (track, 3.0f);
        g.setColour (ui::gold); g.fillRoundedRectangle (track.withWidth (track.getWidth() * jmin (1.0f, db / 20.0f)), 3.0f);
        g.setColour (ui::text); g.drawText (String (db < 0.05f ? 0.0f : -db, 1) + " dB", x + 196, 222, 60, 24, Justification::left);
    };
    grMeter (500, "Comp GR", compGr);
    grMeter (780, "Limiter GR", limitGr);

    for (auto& grp : groups)
    {
        g.setColour (ui::panel); g.fillRoundedRectangle (grp.area.toFloat(), 10.0f);
        g.setColour (ui::line);  g.drawRoundedRectangle (grp.area.toFloat().reduced (0.5f), 10.0f, 1.0f);
        g.setColour (ui::gold);  g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (grp.title, grp.area.getX() + 12, grp.area.getY() + 6, 120, 16, Justification::left);
        g.setColour (ui::text); g.setFont (FontOptions (12.5f));
        for (auto* k : grp.knobs)
        {
            auto sb = k->slider.getBounds();
            g.drawText (k->label, sb.getX(), sb.getY() - 16, sb.getWidth(), 16, Justification::centred);
        }
    }
}

void FeedbackBloomEditor::resized()
{
    presetBox.setBounds (getWidth() - 222, 16, 200, 26);
    strings.setBounds (22, 56, getWidth() - 44 - 190, 160);
    dampButton.setBounds (getWidth() - 22 - 176, 56, 176, 120);
    holdButton.setBounds (getWidth() - 22 - 176, 184, 176, 28);

    const int knobH = 104, pad = 12, groupGap = 14, top1 = 252, top2 = 252 + knobH + 50 + groupGap;
    auto layoutRow = [&] (std::initializer_list<int> idx, int top) {
        // stretch knobs so every row fills the editor's width
        int count = 0; for (int gi : idx) count += (int) groups[(size_t) gi].knobs.size();
        const int ng = (int) idx.size();
        const int knobW = (getWidth() - 44 - groupGap * (ng - 1) - pad * 2 * ng) / count;
        int x = 22;
        for (int gi : idx)
        {
            auto& grp = groups[(size_t) gi];
            const int w = pad * 2 + knobW * (int) grp.knobs.size();
            grp.area = { x, top, w, knobH + 50 };
            for (size_t k = 0; k < grp.knobs.size(); ++k)
                grp.knobs[k]->slider.setBounds (x + pad + (int) k * knobW, top + 40, knobW, knobH);
            x += w + groupGap;
        }
    };
    layoutRow ({ 0, 1, 2 }, top1);
    layoutRow ({ 3, 4, 5 }, top2);
}
