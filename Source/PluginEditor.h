#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace ui
{
    const juce::Colour bg     { 0xff121212 };
    const juce::Colour panel  { 0xff1c1c1c };
    const juce::Colour panel2 { 0xff242424 };
    const juce::Colour line   { 0xff333333 };
    const juce::Colour text   { 0xffe8e4dc };
    const juce::Colour dim    { 0xff9a958c };
    const juce::Colour accent { 0xffff8a3d };
    const juce::Colour gold   { 0xffffd27a };
    const juce::Colour cool   { 0xff6fc3df };
    const juce::Colour red    { 0xffc0392b };
}

class BloomLookAndFeel : public juce::LookAndFeel_V4
{
public:
    BloomLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
};

// 56 bars, one per string (A1..E6): height = how hard it rings, orange = being fed back.
class StringsDisplay : public juce::Component
{
public:
    explicit StringsDisplay (fb::FeedbackLoop& l) : loop (l) {}
    void paint (juce::Graphics&) override;
private:
    fb::FeedbackLoop& loop;
};

class FeedbackBloomEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FeedbackBloomEditor (FeedbackBloomProcessor&);
    ~FeedbackBloomEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setDamp (bool on);

    struct Knob
    {
        juce::String id, label;
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    struct Group { juce::String title; std::vector<Knob*> knobs; juce::Rectangle<int> area; };

    FeedbackBloomProcessor& proc;
    BloomLookAndFeel lnf;
    StringsDisplay strings;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<Group> groups;
    juce::ComboBox presetBox;
    juce::TextButton dampButton { "DAMP" };
    juce::ToggleButton holdButton { "Hold" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> holdAtt;
    juce::String loudest, level;
    bool dampHeld = false;
    float compGr = 0, limitGr = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FeedbackBloomEditor)
};
