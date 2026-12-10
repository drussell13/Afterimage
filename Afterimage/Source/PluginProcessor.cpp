#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
constexpr float maximumDelayMs = 2000.0f;
constexpr float maximumFeedbackPercent = 95.0f;
constexpr float maximumDriftMs = 5.0f;
constexpr float doublerWindowMs = 14.0f;
constexpr std::array<float, 2> doublerBaseMs { 9.0f, 15.0f };
constexpr float maximumDoublerMs = doublerBaseMs[1] + doublerWindowMs;

struct FactoryPreset
{
    AfterimageAudioProcessor::FactoryPresetInfo info;
    std::array<float, AfterimageAudioProcessor::controlIds.size()> values;
};

// Values follow controlIds: Delay, Feedback, Mix, Tone, Drift, Space, Bloom, Doubler.
constexpr FactoryPreset factoryPresets[] {
    { { "Classic Delay",    "Guitar" }, { 350, 35, 25,  0,  0,  0,  0,  0 } },
    { { "Clean Indie Echo", "Guitar" }, { 300, 28, 28, 28, 12, 22,  0,  0 } },
    { { "Tape Drift",       "Guitar" }, { 420, 48, 38, 62, 58, 28,  0,  0 } },
    { { "Shoegaze Wash",    "Guitar" }, { 520, 72, 58, 76, 34, 84, 12,  0 } },
    { { "Slow Bloom",       "Guitar" }, { 650, 52, 65, 58, 24, 73, 88,  0 } },
    { { "Wide Guitar",      "Guitar" }, { 310, 24, 22, 32, 10, 24,  0, 72 } },
    { { "Dotted Riff 120",  "Guitar" }, { 375, 43, 35, 22,  0,  8,  0,  0 } },
    { { "Pick Halo",        "Guitar" }, { 105, 15, 24, 52,  8, 68,  0,  0 } },
    { { "Fuzz Afterglow",   "Guitar" }, { 480, 62, 39, 88, 22, 67, 35, 28 } },
    { { "Glass Arpeggios",  "Guitar" }, { 235, 33, 29, 18, 26, 38,  0, 36 } },
    { { "Close Slap",       "Vocal"  }, {  92,  0, 17,  0,  0,  0,  0,  0 } },
    { { "Lead Pocket",      "Vocal"  }, { 245, 22, 14, 54,  0, 24,  0,  0 } },
    { { "Vocal Double",     "Vocal"  }, { 350,  0,  0,  0,  0,  0,  0, 68 } },
    { { "Last Word Throw",  "Vocal"  }, { 460, 54, 48, 77, 12, 41,  0,  0 } },
    { { "Ghost Doubles",    "Vocal"  }, { 175, 24, 32, 59, 25, 72, 38, 45 } },
    { { "Pocket Slap",      "Bass"   }, {  77,  0, 11,  0,  0,  0,  0,  0 } },
    { { "Dub Pocket",       "Bass"   }, { 285, 46, 17, 85,  0, 14,  0,  0 } },
    { { "Fretless Trail",   "Bass"   }, { 390, 27, 18, 69, 10, 46, 26,  0 } },
    { { "Bass Harmonics",   "Bass"   }, { 210, 20, 24, 31, 14, 56, 12, 24 } },
    { { "Subtle Pick Echo", "Bass"   }, { 125, 13, 12, 42,  0,  0,  0,  0 } },
};

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::NormalisableRange<float> delayRange { 1.0f, maximumDelayMs, 1.0f };
    delayRange.setSkewForCentre (350.0f);

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { AfterimageAudioProcessor::delayId, 1 }, "Delay", delayRange, 350.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { AfterimageAudioProcessor::feedbackId, 1 }, "Feedback",
        juce::NormalisableRange<float> { 0.0f, maximumFeedbackPercent, 1.0f }, 35.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { AfterimageAudioProcessor::mixId, 1 }, "Mix",
        juce::NormalisableRange<float> { 0.0f, 100.0f, 1.0f }, 25.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%")));
    const auto addPercent = [&layout] (const char* id, const char* name, int versionHint)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, versionHint }, name, juce::NormalisableRange<float> { 0.0f, 100.0f, 1.0f }, 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("%")));
    };
    addPercent (AfterimageAudioProcessor::toneId, "Tone", 2);
    addPercent (AfterimageAudioProcessor::driftId, "Drift", 2);
    addPercent (AfterimageAudioProcessor::spaceId, "Space", 2);
    addPercent (AfterimageAudioProcessor::bloomId, "Bloom", 2);
    addPercent (AfterimageAudioProcessor::doublerId, "Doubler", 3);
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

float readDelay (const float* history, int length, int writePosition, float delayInSamples) noexcept
{
    const auto wholeSamples = static_cast<int> (delayInSamples);
    const auto fraction = delayInSamples - static_cast<float> (wholeSamples);
    auto recent = writePosition - wholeSamples;
    if (recent < 0)
        recent += length;
    const auto older = recent == 0 ? length - 1 : recent - 1;
    return blend (history[recent], history[older], fraction);
}
}

void AfterimageAudioProcessor::StereoDoubler::prepare (double sampleRate)
{
    const auto samplesPerMs = sampleRate / 1000.0;
    windowSamples = static_cast<float> (doublerWindowMs * samplesPerMs);
    history.setSize (1, static_cast<int> (std::ceil (maximumDoublerMs * samplesPerMs)) + 2);
    for (size_t channel = 0; channel < baseDelays.size(); ++channel)
    {
        baseDelays[channel] = static_cast<float> (doublerBaseMs[channel] * samplesPerMs);
        const auto cents = channel == 0 ? -5.0 : 5.0;
        const auto pitchRatio = std::exp2 (cents / 1200.0);
        steps[channel] = (1.0 - pitchRatio) / windowSamples;
    }
}

void AfterimageAudioProcessor::StereoDoubler::reset()
{
    history.clear();
    writePosition = 0;
    phases = { 0.25, 0.75 };
}

void AfterimageAudioProcessor::StereoDoubler::process (std::array<float, 2>& input, float amount) noexcept
{
    auto* samples = history.getWritePointer (0);
    const auto length = history.getNumSamples();
    samples[writePosition] = (input[0] + input[1]) * 0.5f;

    for (size_t channel = 0; channel < phases.size(); ++channel)
    {
        auto& voicePhase = phases[channel];
        if (amount > 0.0f)
        {
            // Two read heads reset half a cycle apart. Each wraps at zero gain.
            const auto first = static_cast<float> (voicePhase);
            const auto second = first < 0.5f ? first + 0.5f : first - 0.5f;
            const auto secondGain = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::twoPi * first);
            const auto firstVoice = readDelay (samples, length, writePosition, baseDelays[channel] + windowSamples * first);
            const auto secondVoice = readDelay (samples, length, writePosition, baseDelays[channel] + windowSamples * second);
            const auto voice = blend (firstVoice, secondVoice, secondGain);
            input[channel] = blend (input[channel], voice, amount * 0.24f);
        }

        voicePhase += steps[channel];
        if (voicePhase < 0.0)
            voicePhase += 1.0;
        else if (voicePhase >= 1.0)
            voicePhase -= 1.0;
    }

    if (++writePosition == length)
        writePosition = 0;
}

AfterimageAudioProcessor::AfterimageAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "DelayState", createParameterLayout())
{
}

bool AfterimageAudioProcessor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto output = layout.getMainOutputChannelSet();
    const auto input = layout.getMainInputChannelSet();
    return (input == juce::AudioChannelSet::mono() && output == juce::AudioChannelSet::mono())
        || ((input == juce::AudioChannelSet::mono() || input == juce::AudioChannelSet::stereo())
            && output == juce::AudioChannelSet::stereo());
}

double AfterimageAudioProcessor::getTailLengthSeconds() const
{
    // Allow for the longest decaying delay plus the reverb tail.
    const auto repeats = std::ceil (std::log (0.001) / std::log (maximumFeedbackPercent / 100.0));
    return (1.0 + repeats) * (maximumDelayMs + maximumDriftMs) / 1000.0 + 6.0 + maximumDoublerMs / 1000.0;
}

void AfterimageAudioProcessor::prepareToPlay (double sampleRate, int)
{
    samplesPerMillisecond = sampleRate / 1000.0;
    delayBuffer.setSize (getTotalNumOutputChannels(),
                         static_cast<int> (std::ceil ((maximumDelayMs + maximumDriftMs) * samplesPerMillisecond)) + 2);

    delay.ramp.reset (sampleRate, 0.05);
    for (auto* control : { &feedback, &mix, &tone, &drift, &space, &bloom, &doublerAmount })
        control->ramp.reset (sampleRate, 0.02);

    if (getTotalNumOutputChannels() == 2)
        doubler.prepare (sampleRate);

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

void AfterimageAudioProcessor::releaseResources()
{
    delayBuffer.setSize (0, 0);
    doubler.history.setSize (0, 0);
}

void AfterimageAudioProcessor::reset()
{
    delayBuffer.clear();
    doubler.reset();
    reverb.reset();
    channelStates = {};
    writePosition = 0;
    phase = 0.0f;
    delay.ramp.setCurrentAndTargetValue (getDelayInSamples());
    for (auto* control : { &feedback, &mix, &tone, &drift, &space, &bloom, &doublerAmount })
        control->ramp.setCurrentAndTargetValue (control->get() / 100.0f);
}

float AfterimageAudioProcessor::getDelayInSamples() const noexcept
{
    return juce::jmax (1.0f, static_cast<float> (std::round (delay.get()) * samplesPerMillisecond));
}

void AfterimageAudioProcessor::updateTargets()
{
    delay.ramp.setTargetValue (getDelayInSamples());
    for (auto* control : { &feedback, &mix, &tone, &drift, &space, &bloom, &doublerAmount })
        control->ramp.setTargetValue (control->get() / 100.0f);
}

void AfterimageAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto channelCount = delayBuffer.getNumChannels();
    const auto bufferLength = delayBuffer.getNumSamples();
    if (bufferLength == 0)
        return;

    updateTargets();

    auto* const* audio = buffer.getArrayOfWritePointers();
    auto* const* history = delayBuffer.getArrayOfWritePointers();
    const auto stereoInput = getTotalNumInputChannels() == 2;

    for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
    {
        const auto baseDelay = delay.ramp.getNextValue();
        const auto driftDepth = drift.ramp.getNextValue() * static_cast<float> (maximumDriftMs * samplesPerMillisecond);
        const auto feedbackGain = feedback.ramp.getNextValue();
        const auto toneAmount = tone.ramp.getNextValue();
        const auto bloomAmount = bloom.ramp.getNextValue();
        const auto spaceAmount = space.ramp.getNextValue() * 0.85f;
        const auto wetGain = mix.ramp.getNextValue();
        const auto doubling = doublerAmount.ramp.getNextValue();
        std::array<float, 2> drySignals { audio[0][sample], stereoInput ? audio[1][sample] : audio[0][sample] };
        if (channelCount == 2)
            doubler.process (drySignals, doubling);

        std::array<float, 2> wetSignals {};

        for (int channel = 0; channel < channelCount; ++channel)
        {
            auto* delayData = history[channel];
            auto& state = channelStates[static_cast<size_t> (channel)];
            const auto modulation = channel == 0 ? std::sin (phase) : std::cos (phase);
            const auto movingDelay = juce::jmax (1.0f, baseDelay + driftDepth * modulation);
            const auto wet = readDelay (delayData, bufferLength, writePosition, movingDelay);

            state.lowPass += toneCoefficient * (wet - state.lowPass);
            const auto repeat = blend (wet, state.lowPass, toneAmount);
            delayData[writePosition] = drySignals[static_cast<size_t> (channel)] + repeat * feedbackGain;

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
            audio[channel][sample] = blend (drySignals[index], ambience, wetGain);
        }

        phase += phaseIncrement;
        if (phase >= juce::MathConstants<float>::twoPi)
            phase -= juce::MathConstants<float>::twoPi;

        if (++writePosition == bufferLength)
            writePosition = 0;
    }
}

juce::AudioProcessorEditor* AfterimageAudioProcessor::createEditor()
{
    return new AfterimageAudioProcessorEditor (*this);
}

std::vector<AfterimageAudioProcessor::FactoryPresetInfo> AfterimageAudioProcessor::getFactoryPresets()
{
    std::vector<FactoryPresetInfo> presets;
    presets.reserve (std::size (factoryPresets));
    for (const auto& preset : factoryPresets)
        presets.push_back (preset.info);
    return presets;
}

void AfterimageAudioProcessor::applyFactoryPreset (int index)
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

    const auto& preset = factoryPresets[index];
    for (size_t i = 0; i < controlIds.size(); ++i)
        setValue (controlIds[i], preset.values[i]);
}

int AfterimageAudioProcessor::findMatchingFactoryPreset() const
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

void AfterimageAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = parameters.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void AfterimageAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (parameters.state.getType()))
        {
            auto restored = juce::ValueTree::fromXml (*xml);
            const auto oldHold = restored.getChildWithProperty ("id", "hold");
            if (oldHold.isValid())
                restored.removeChild (oldHold, nullptr);

            for (const auto& defaultParameter : defaultState)
            {
                const auto id = defaultParameter.getProperty ("id");
                const auto child = restored.getChildWithProperty ("id", id);

                // Older sessions can lack newer controls.
                if (! child.isValid())
                    restored.appendChild (defaultParameter.createCopy(), nullptr);
            }

            parameters.replaceState (restored);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AfterimageAudioProcessor();
}
