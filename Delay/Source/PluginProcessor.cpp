#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <limits>

namespace
{
constexpr float maximumDelayMs = 2000.0f;
constexpr float maximumFeedbackPercent = 95.0f;
constexpr float maximumDriftMs = 5.0f;

struct FactoryPreset
{
    const char* name;
    std::array<float, DelayAudioProcessor::controlIds.size()> values;
};

constexpr FactoryPreset factoryPresets[] {
    { "Classic Delay",    { 350, 35, 25,  0,  0,  0,  0 } },
    { "Clean Indie Echo", { 300, 28, 28, 28, 12, 22,  0 } },
    { "Tape Drift",       { 420, 48, 38, 62, 58, 28,  0 } },
    { "Shoegaze Wash",    { 520, 72, 58, 76, 34, 84, 12 } },
    { "Slow Bloom",       { 650, 52, 65, 58, 24, 73, 88 } },
};

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::NormalisableRange<float> delayRange { 1.0f, maximumDelayMs, 1.0f };
    delayRange.setSkewForCentre (350.0f);

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { DelayAudioProcessor::delayId, 1 }, "Delay", delayRange, 350.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { DelayAudioProcessor::feedbackId, 1 }, "Feedback",
        juce::NormalisableRange<float> { 0.0f, maximumFeedbackPercent, 1.0f }, 35.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { DelayAudioProcessor::mixId, 1 }, "Mix",
        juce::NormalisableRange<float> { 0.0f, 100.0f, 1.0f }, 25.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));
    const auto addPercent = [&layout] (const char* id, const char* name)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 2 }, name, juce::NormalisableRange<float> { 0.0f, 100.0f, 1.0f }, 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
    };
    addPercent (DelayAudioProcessor::toneId, "Tone");
    addPercent (DelayAudioProcessor::driftId, "Drift");
    addPercent (DelayAudioProcessor::spaceId, "Space");
    addPercent (DelayAudioProcessor::bloomId, "Bloom");
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { DelayAudioProcessor::holdId, 2 }, "Hold", false));
    return layout;
}

float envelopeCoefficient (double seconds, double sampleRate)
{
    return static_cast<float> (1.0 - std::exp (-1.0 / (seconds * sampleRate)));
}

float blend (float from, float to, float amount) noexcept
{
    return from * (1.0f - amount) + to * amount;
}
}

DelayAudioProcessor::DelayAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "DelayState", createParameterLayout())
{
}

bool DelayAudioProcessor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto output = layout.getMainOutputChannelSet();
    return (output == juce::AudioChannelSet::mono() || output == juce::AudioChannelSet::stereo())
        && layout.getMainInputChannelSet() == output;
}

double DelayAudioProcessor::getTailLengthSeconds() const
{
    if (hold.get() >= 0.5f)
        return std::numeric_limits<double>::infinity();

    // Allow for the longest decaying delay plus the reverb tail.
    const auto repeats = std::ceil (std::log (0.001) / std::log (maximumFeedbackPercent / 100.0));
    return (1.0 + repeats) * (maximumDelayMs + maximumDriftMs) / 1000.0 + 6.0;
}

void DelayAudioProcessor::prepareToPlay (double sampleRate, int)
{
    samplesPerMillisecond = sampleRate / 1000.0;
    delayBuffer.setSize (getTotalNumInputChannels(),
                         static_cast<int> (std::ceil ((maximumDelayMs + maximumDriftMs) * samplesPerMillisecond)) + 2);

    delay.ramp.reset (sampleRate, 0.05);
    for (auto* control : { &feedback, &mix, &tone, &drift, &space, &bloom, &hold })
        control->ramp.reset (sampleRate, 0.02);

    phaseIncrement = static_cast<float> (juce::MathConstants<double>::twoPi * 0.37 / sampleRate);
    toneCoefficient = static_cast<float> (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 1400.0 / sampleRate));
    fastAttack = envelopeCoefficient (0.002, sampleRate);
    slowAttack = envelopeCoefficient (0.12, sampleRate);
    envelopeRelease = envelopeCoefficient (0.16, sampleRate);

    juce::Reverb::Parameters reverbSettings;
    reverbSettings.roomSize = 0.88f;
    reverbSettings.damping = 0.65f;
    reverbSettings.width = 0.9f;
    reverbSettings.dryLevel = 0.0f;
    reverbSettings.wetLevel = 0.45f;
    reverb.setParameters (reverbSettings);
    reverb.setSampleRate (sampleRate);
    reset();
}

void DelayAudioProcessor::releaseResources()
{
    delayBuffer.setSize (0, 0);
}

void DelayAudioProcessor::reset()
{
    delayBuffer.clear();
    reverb.reset();
    channelStates = {};
    writePosition = 0;
    phase = 0.0f;
    delay.ramp.setCurrentAndTargetValue (getDelayInSamples());
    heldDelay = std::round (delay.ramp.getCurrentValue());
    for (auto* control : { &feedback, &mix, &tone, &drift, &space, &bloom })
        control->ramp.setCurrentAndTargetValue (control->get() / 100.0f);
    hold.ramp.setCurrentAndTargetValue (hold.get());
}

float DelayAudioProcessor::getDelayInSamples() const noexcept
{
    return juce::jmax (1.0f, static_cast<float> (std::round (delay.get()) * samplesPerMillisecond));
}

float DelayAudioProcessor::readDelay (const float* history, int length, float delayInSamples) const noexcept
{
    const auto wholeSamples = static_cast<int> (delayInSamples);
    const auto fraction = delayInSamples - static_cast<float> (wholeSamples);
    auto recent = writePosition - wholeSamples;
    if (recent < 0)
        recent += length;
    const auto older = recent == 0 ? length - 1 : recent - 1;
    return blend (history[recent], history[older], fraction);
}

void DelayAudioProcessor::updateTargets()
{
    delay.ramp.setTargetValue (getDelayInSamples());
    for (auto* control : { &feedback, &mix, &tone, &drift, &space, &bloom })
        control->ramp.setTargetValue (control->get() / 100.0f);

    const auto holdTarget = hold.get();
    if (holdTarget > 0.0f && hold.ramp.getTargetValue() == 0.0f)
        heldDelay = std::round (delay.ramp.getCurrentValue());
    hold.ramp.setTargetValue (holdTarget);
}

void DelayAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto channelCount = delayBuffer.getNumChannels();
    const auto bufferLength = delayBuffer.getNumSamples();
    if (bufferLength == 0)
        return;

    updateTargets();

    auto* const* audio = buffer.getArrayOfWritePointers();
    auto* const* history = delayBuffer.getArrayOfWritePointers();

    for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
    {
        const auto baseDelay = delay.ramp.getNextValue();
        const auto holdAmount = hold.ramp.getNextValue();
        const auto driftDepth = drift.ramp.getNextValue() * static_cast<float> (maximumDriftMs * samplesPerMillisecond);
        const auto feedbackGain = blend (feedback.ramp.getNextValue(), 1.0f, holdAmount);
        const auto toneAmount = tone.ramp.getNextValue() * (1.0f - holdAmount);
        const auto bloomAmount = bloom.ramp.getNextValue();
        const auto spaceAmount = space.ramp.getNextValue() * 0.85f;
        const auto wetGain = mix.ramp.getNextValue();
        std::array<float, 2> wetSignals {};

        for (int channel = 0; channel < channelCount; ++channel)
        {
            auto* delayData = history[channel];
            auto& state = channelStates[static_cast<size_t> (channel)];
            const auto modulation = channel == 0 ? std::sin (phase) : std::cos (phase);
            const auto movingDelay = juce::jmax (1.0f, baseDelay + driftDepth * modulation);
            const auto wet = readDelay (delayData, bufferLength, blend (movingDelay, heldDelay, holdAmount));

            state.lowPass += toneCoefficient * (wet - state.lowPass);
            const auto repeat = blend (wet, state.lowPass, toneAmount);
            delayData[writePosition] = audio[channel][sample] * (1.0f - holdAmount) + repeat * feedbackGain;

            // The ratio of slow to fast envelope softens an onset and recovers on sustained notes.
            const auto level = std::abs (wet);
            state.fastEnvelope += (level - state.fastEnvelope)
                * (level > state.fastEnvelope ? fastAttack : envelopeRelease);
            state.slowEnvelope += (level - state.slowEnvelope)
                * (level > state.slowEnvelope ? slowAttack : envelopeRelease);
            const auto swell = juce::jmin (1.0f, state.slowEnvelope / juce::jmax (1.0e-6f, state.fastEnvelope));
            wetSignals[static_cast<size_t> (channel)] = wet * blend (1.0f, swell, bloomAmount);
        }

        auto reverbSignals = wetSignals;
        if (channelCount == 2)
            reverb.processStereo (&reverbSignals[0], &reverbSignals[1], 1);
        else
            reverb.processMono (&reverbSignals[0], 1);

        for (int channel = 0; channel < channelCount; ++channel)
        {
            const auto index = static_cast<size_t> (channel);
            const auto ambience = blend (wetSignals[index], reverbSignals[index], spaceAmount);
            audio[channel][sample] = blend (audio[channel][sample], ambience, wetGain);
        }

        phase += phaseIncrement;
        if (phase >= juce::MathConstants<float>::twoPi)
            phase -= juce::MathConstants<float>::twoPi;

        if (++writePosition == bufferLength)
            writePosition = 0;
    }
}

juce::AudioProcessorEditor* DelayAudioProcessor::createEditor()
{
    return new DelayAudioProcessorEditor (*this);
}

juce::StringArray DelayAudioProcessor::getFactoryPresetNames() const
{
    juce::StringArray names;
    for (const auto& preset : factoryPresets)
        names.add (preset.name);
    return names;
}

void DelayAudioProcessor::applyFactoryPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, static_cast<int> (std::size (factoryPresets))))
        return;

    const auto setValue = [this] (const char* id, float value)
    {
        auto& parameter = *parameters.getParameter (id);
        const auto normalized = parameter.convertTo0to1 (value);
        if (juce::approximatelyEqual (parameter.getValue(), normalized))
            return;

        parameter.beginChangeGesture();
        parameter.setValueNotifyingHost (normalized);
        parameter.endChangeGesture();
    };

    setValue (holdId, 0.0f);
    const auto& preset = factoryPresets[index];
    for (size_t i = 0; i < controlIds.size(); ++i)
        setValue (controlIds[i], preset.values[i]);
}

int DelayAudioProcessor::findMatchingFactoryPreset() const
{
    std::array<float, controlIds.size()> values {};
    for (size_t i = 0; i < controlIds.size(); ++i)
        values[i] = parameters.getRawParameterValue (controlIds[i])->load (std::memory_order_relaxed);

    // JUCE's raw default values may differ slightly after normalization.
    const auto matches = [] (float value, float presetValue) { return std::abs (value - presetValue) < 0.01f; };
    for (size_t i = 0; i < std::size (factoryPresets); ++i)
        if (std::equal (values.begin(), values.end(), factoryPresets[i].values.begin(), matches))
            return static_cast<int> (i);

    return -1;
}

void DelayAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = parameters.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void DelayAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (parameters.state.getType()))
        {
            auto restored = juce::ValueTree::fromXml (*xml);
            for (const auto& defaultParameter : defaultState)
            {
                const auto id = defaultParameter.getProperty ("id");
                auto child = restored.getChildWithProperty ("id", id);

                // Older sessions lack ambience controls. A captured loop is transient.
                if (! child.isValid())
                    restored.appendChild (defaultParameter.createCopy(), nullptr);
                else if (id.toString() == holdId)
                    child.setProperty ("value", 0.0f, nullptr);
            }

            parameters.replaceState (restored);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DelayAudioProcessor();
}
