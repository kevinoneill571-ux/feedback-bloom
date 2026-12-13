#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
    std::unique_ptr<AudioParameterFloat> flt (const char* id, const char* name, float lo, float hi, float def,
                                              const char* unit, float skewCentre = -1.0f)
    {
        NormalisableRange<float> r (lo, hi);
        if (skewCentre > 0) r.setSkewForCentre (skewCentre);
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
                                                      AudioParameterFloatAttributes().withLabel (unit));
    }
}

AudioProcessorValueTreeState::ParameterLayout FeedbackBloomProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (flt ("distance", "Distance", 0.1f, 4.0f, 1.0f, "m", 1.0f));
    l.add (flt ("angle",    "Angle",    0.0f, 1.0f, 0.5f, ""));
    l.add (flt ("sway",     "Sway",     0.0f, 1.0f, 0.2f, ""));
    l.add (flt ("feedback", "Feedback", 0.0f, 3.0f, 1.4f, "x"));
    l.add (flt ("harmonic", "Harmonic Pull", 0.0f, 1.0f, 0.25f, ""));
    l.add (flt ("focus",    "Focus",    0.5f, 6.0f, 2.0f, "", 2.0f));
    l.add (flt ("release",  "Release",  0.2f, 10.0f, 4.0f, "s", 2.5f));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "hold", 1 }, "Hold", false));
    l.add (flt ("sustain",  "Sustain",  0.5f, 15.0f, 5.0f, "s", 4.0f));
    l.add (flt ("sympathy", "Sympathetic Ring", 0.0f, 1.0f, 0.2f, ""));
    l.add (flt ("drive",    "Drive",    1.0f, 40.0f, 8.0f, "x", 8.0f));
    l.add (flt ("tone",     "Tone",     0.0f, 1.0f, 0.55f, ""));
    l.add (flt ("squeal",   "Pickup Squeal", 0.0f, 1.0f, 0.0f, ""));
    l.add (flt ("mix",      "Mix",      0.0f, 1.0f, 1.0f, ""));
    l.add (flt ("output",   "Output",   0.0f, 1.0f, 0.5f, ""));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "damp", 1 }, "Damp", false));
    l.add (flt ("compThreshold", "Comp Threshold", -30.0f, 6.0f, -3.0f, "dB"));
    l.add (flt ("overtoneFocus", "Overtone Focus", 0.0f, 1.0f, 0.8f, ""));
    l.add (flt ("compSplit",     "Comp Split",     200.0f, 3000.0f, 600.0f, "Hz", 700.0f));
    l.add (flt ("compSpeed",     "Comp Speed",     0.0f, 1.0f, 0.4f, ""));
    l.add (flt ("limitCeiling",  "Limiter Ceiling", -12.0f, 0.0f, -1.0f, "dB"));
    return l;
}

const std::vector<BloomPreset>& FeedbackBloomProcessor::presets()
{
    static const std::vector<BloomPreset> list {
        { "Default", { { "distance", 1.0f }, { "angle", 0.5f }, { "sway", 0.2f }, { "feedback", 1.4f }, { "harmonic", 0.25f },
                       { "focus", 2.0f }, { "release", 4.0f }, { "sustain", 5.0f }, { "sympathy", 0.2f }, { "drive", 8.0f },
                       { "tone", 0.55f }, { "squeal", 0.0f }, { "mix", 1.0f },
                       { "compThreshold", -3.0f }, { "overtoneFocus", 0.8f }, { "compSplit", 600.0f }, { "compSpeed", 0.4f }, { "limitCeiling", -1.0f } } },
        { "Gentle Bloom", { { "distance", 1.2f }, { "angle", 0.55f }, { "sway", 0.15f }, { "feedback", 1.4f }, { "harmonic", 0.15f },
                            { "focus", 2.5f }, { "release", 3.0f }, { "sustain", 6.0f }, { "sympathy", 0.15f }, { "drive", 6.0f },
                            { "tone", 0.5f }, { "squeal", 0.0f }, { "mix", 1.0f },
                            { "compThreshold", -3.0f }, { "overtoneFocus", 0.8f }, { "compSplit", 600.0f }, { "compSpeed", 0.4f }, { "limitCeiling", -1.0f } } },
        { "Octave Jumper", { { "distance", 1.0f }, { "angle", 0.0f }, { "sway", 0.4f }, { "feedback", 2.4f }, { "harmonic", 0.6f },
                             { "focus", 2.0f }, { "release", 5.0f }, { "sustain", 8.0f }, { "sympathy", 0.2f }, { "drive", 12.0f },
                             { "tone", 0.65f }, { "squeal", 0.0f }, { "mix", 1.0f },
                             { "compThreshold", -6.0f }, { "overtoneFocus", 0.8f }, { "compSplit", 600.0f }, { "compSpeed", 0.4f }, { "limitCeiling", -1.0f } } },
        { "Wall of Sound", { { "distance", 0.4f }, { "angle", 0.1f }, { "sway", 0.3f }, { "feedback", 2.2f }, { "harmonic", 0.4f },
                             { "focus", 0.8f }, { "release", 8.0f }, { "sustain", 10.0f }, { "sympathy", 0.5f }, { "drive", 25.0f },
                             { "tone", 0.6f }, { "squeal", 0.0f }, { "mix", 1.0f },
                             { "compThreshold", -6.0f }, { "overtoneFocus", 0.8f }, { "compSplit", 600.0f }, { "compSpeed", 0.4f }, { "limitCeiling", -1.0f } } },
        { "Squealer", { { "distance", 0.3f }, { "angle", 0.0f }, { "sway", 0.2f }, { "feedback", 1.0f }, { "harmonic", 0.3f },
                        { "focus", 2.0f }, { "release", 2.0f }, { "sustain", 4.0f }, { "sympathy", 0.2f }, { "drive", 20.0f },
                        { "tone", 0.75f }, { "squeal", 0.5f }, { "mix", 1.0f },
                        { "compThreshold", -3.0f }, { "overtoneFocus", 0.8f }, { "compSplit", 600.0f }, { "compSpeed", 0.4f }, { "limitCeiling", -1.0f } } },
        { "No Feedback", { { "feedback", 0.0f }, { "drive", 3.0f }, { "squeal", 0.0f }, { "sympathy", 0.1f }, { "mix", 1.0f },
                         { "compThreshold", 6.0f }, { "overtoneFocus", 0.8f }, { "compSplit", 600.0f }, { "compSpeed", 0.4f }, { "limitCeiling", -1.0f } } },
    };
    return list;
}

FeedbackBloomProcessor::FeedbackBloomProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
}

bool FeedbackBloomProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet(), in = layouts.getMainInputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo()) return false;
    return in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
}

fb::Params FeedbackBloomProcessor::readParams() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    fb::Params p;
    p.distance = v ("distance"); p.angle = v ("angle"); p.sway = v ("sway"); p.feedback = v ("feedback");
    p.harmonic = v ("harmonic"); p.focus = v ("focus"); p.release = v ("release"); p.hold = v ("hold") > 0.5f;
    p.sustain = v ("sustain"); p.sympathy = v ("sympathy"); p.drive = v ("drive"); p.tone = v ("tone");
    p.squeal = v ("squeal"); p.mix = v ("mix"); p.out = v ("output"); p.damp = v ("damp") > 0.5f;
    p.compThreshold = v ("compThreshold"); p.overtoneFocus = v ("overtoneFocus"); p.compSplit = v ("compSplit");
    p.compSpeed = v ("compSpeed"); p.limitCeiling = v ("limitCeiling");
    return p;
}

void FeedbackBloomProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    mono.setSize (1, samplesPerBlock);
    loop.setParams (readParams());
    loop.prepare (sampleRate);
    setLatencySamples (loop.getLatencySamples());
}

void FeedbackBloomProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels();
    if (mono.getNumSamples() < n) mono.setSize (1, n, false, false, true);

    loop.setParams (readParams());

    // The loop is mono (one guitar, one amp): sum the inputs, process, copy to every output.
    float* m = mono.getWritePointer (0);
    FloatVectorOperations::clear (m, n);
    for (int c = 0; c < inCh; ++c)
        FloatVectorOperations::addWithMultiply (m, buffer.getReadPointer (c), 1.0f / (float) inCh, n);
    loop.process (m, m, n);
    for (int c = 0; c < outCh; ++c)
        buffer.copyFrom (c, 0, m, n);
}

int FeedbackBloomProcessor::getNumPrograms() { return (int) presets().size(); }
const String FeedbackBloomProcessor::getProgramName (int i) { return isPositiveAndBelow (i, getNumPrograms()) ? presets()[(size_t) i].name : ""; }

void FeedbackBloomProcessor::setCurrentProgram (int i)
{
    if (! isPositiveAndBelow (i, getNumPrograms())) return;
    currentProgram = i;
    for (auto& [id, value] : presets()[(size_t) i].values)
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void FeedbackBloomProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void FeedbackBloomProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = ValueTree::fromXml (*xml);
            currentProgram = state.getProperty ("program", 0);
            apvts.replaceState (state);
        }
}

AudioProcessorEditor* FeedbackBloomProcessor::createEditor() { return new FeedbackBloomEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FeedbackBloomProcessor(); }
