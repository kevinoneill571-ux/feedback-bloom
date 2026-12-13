#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "FeedbackLoop.h"

struct BloomPreset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;   // parameter id → real value
};

class FeedbackBloomProcessor : public juce::AudioProcessor
{
public:
    FeedbackBloomProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { loop.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static const std::vector<BloomPreset>& presets();

    juce::AudioProcessorValueTreeState apvts;
    fb::FeedbackLoop loop;

private:
    fb::Params readParams() const;
    juce::AudioBuffer<float> mono;
    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FeedbackBloomProcessor)
};
