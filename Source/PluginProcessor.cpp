#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr double kKnobSmoothingSeconds   = 0.015; // 15 ms zipper-free knob smoothing
    constexpr double kBypassSmoothingSeconds = 0.008; // 8 ms pop-free 3PDT footswitch crossfade
}

JawBreakerAudioProcessor::JawBreakerAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "JawBreakerParameters", createParameterLayout())
{
    levelParamRaw   = apvts.getRawParameterValue (kParamLevel);
    heavyParamRaw   = apvts.getRawParameterValue (kParamHeavy);
    breakParamRaw   = apvts.getRawParameterValue (kParamBreak);
    bypassParamRaw  = apvts.getRawParameterValue (kParamBypass);
    bypassParameter = apvts.getParameter (kParamBypass);
}

juce::AudioProcessorValueTreeState::ParameterLayout JawBreakerAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    auto percentFormatter = [] (float value, int) -> juce::String
    {
        return juce::String (value * 10.0f, 1);
    };

    auto percentParser = [] (const juce::String& text) -> float
    {
        return juce::jlimit (0.0f, 1.0f, text.getFloatValue() / 10.0f);
    };

    // Default knob positions match Reference Photo (LEVEL ~5.5, HEAVY ~5.0, BREAK ~5.5)
    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kParamLevel, 1 },
        "LEVEL",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.55f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction (percentFormatter)
            .withValueFromStringFunction (percentParser)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kParamHeavy, 1 },
        "HEAVY",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.50f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction (percentFormatter)
            .withValueFromStringFunction (percentParser)));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { kParamBreak, 1 },
        "BREAK",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f),
        0.55f,
        juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction (percentFormatter)
            .withValueFromStringFunction (percentParser)));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { kParamBypass, 1 },
        "Bypass",
        false));

    return { params.begin(), params.end() };
}

bool JawBreakerAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& mainIn  = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();

    if (mainIn.isDisabled() || mainOut.isDisabled())
        return false;

    const bool inMonoOrStereo  = (mainIn  == juce::AudioChannelSet::mono()
                               || mainIn  == juce::AudioChannelSet::stereo());
    const bool outMonoOrStereo = (mainOut == juce::AudioChannelSet::mono()
                               || mainOut == juce::AudioChannelSet::stereo());

    if (! inMonoOrStereo || ! outMonoOrStereo)
        return false;

    // Logic Pro standard guitar track layouts:
    //   1) Mono-in   -> Mono-out   (1 -> 1)
    //   2) Mono-in   -> Stereo-out (1 -> 2)
    //   3) Stereo-in -> Stereo-out (2 -> 2)
    if (mainIn == juce::AudioChannelSet::stereo() && mainOut == juce::AudioChannelSet::mono())
        return false;

    return true;
}

void JawBreakerAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const double safeSr  = (sampleRate > 8000.0) ? sampleRate : 48000.0;
    const int safeBlock  = std::max (samplesPerBlock, 4096);

    for (auto& ch : channelCircuits)
        ch.prepare (safeSr, safeBlock);

    setLatencySamples (channelCircuits[0].getLatencySamples());

    levelSmoothed.reset (safeSr, kKnobSmoothingSeconds);
    heavySmoothed.reset (safeSr, kKnobSmoothingSeconds);
    breakSmoothed.reset (safeSr, kKnobSmoothingSeconds);
    activeBlendSmoothed.reset (safeSr, kBypassSmoothingSeconds);

    levelSmoothed.setCurrentAndTargetValue (levelParamRaw->load());
    heavySmoothed.setCurrentAndTargetValue (heavyParamRaw->load());
    breakSmoothed.setCurrentAndTargetValue (breakParamRaw->load());
    activeBlendSmoothed.setCurrentAndTargetValue (isEffectBypassed() ? 0.0f : 1.0f);

    levelRampBuffer.assign (static_cast<size_t> (safeBlock), 0.0f);
    heavyRampBuffer.assign (static_cast<size_t> (safeBlock), 0.0f);
    breakRampBuffer.assign (static_cast<size_t> (safeBlock), 0.0f);
    blendRampBuffer.assign (static_cast<size_t> (safeBlock), 0.0f);

    wasStereoInput = (getTotalNumInputChannels() > 1);
}

void JawBreakerAudioProcessor::releaseResources()
{
    for (auto& ch : channelCircuits)
        ch.reset();
}

bool JawBreakerAudioProcessor::isEffectBypassed() const noexcept
{
    return bypassParamRaw != nullptr && bypassParamRaw->load() >= 0.5f;
}

void JawBreakerAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer,
                                                     juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();
    const int numSamples             = buffer.getNumSamples();

    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (totalNumInputChannels == 1 && totalNumOutputChannels >= 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);
}

void JawBreakerAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();
    const int numSamples             = buffer.getNumSamples();

    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear (ch, 0, numSamples);

    if (numSamples <= 0 || totalNumInputChannels <= 0 || totalNumOutputChannels <= 0)
        return;

    levelSmoothed.setTargetValue (levelParamRaw->load());
    heavySmoothed.setTargetValue (heavyParamRaw->load());
    breakSmoothed.setTargetValue (breakParamRaw->load());
    activeBlendSmoothed.setTargetValue (isEffectBypassed() ? 0.0f : 1.0f);

    const bool isStereoIn = (totalNumInputChannels >= 2 && totalNumOutputChannels >= 2);
    if (isStereoIn && ! wasStereoInput)
        channelCircuits[1].reset();
    wasStereoInput = isStereoIn;

    const int maxChunk = static_cast<int> (levelRampBuffer.size());
    if (maxChunk <= 0)
        return;

    int sampleOffset = 0;
    while (sampleOffset < numSamples)
    {
        const int chunk = std::min (numSamples - sampleOffset, maxChunk);

        for (int i = 0; i < chunk; ++i)
        {
            const auto idx = static_cast<size_t> (i);
            levelRampBuffer[idx] = levelSmoothed.getNextValue();
            heavyRampBuffer[idx] = heavySmoothed.getNextValue();
            breakRampBuffer[idx] = breakSmoothed.getNextValue();
            blendRampBuffer[idx] = activeBlendSmoothed.getNextValue();
        }

        // Process Left / Mono input channel
        channelCircuits[0].processChannel (buffer.getWritePointer (0, sampleOffset),
                                           chunk,
                                           levelSmoothed,
                                           heavySmoothed,
                                           breakSmoothed,
                                           activeBlendSmoothed,
                                           false,
                                           levelRampBuffer.data(),
                                           heavyRampBuffer.data(),
                                           breakRampBuffer.data(),
                                           blendRampBuffer.data());

        if (totalNumOutputChannels >= 2)
        {
            if (isStereoIn)
            {
                // True Stereo-in / Stereo-out: process Right channel through matched analog circuit
                channelCircuits[1].processChannel (buffer.getWritePointer (1, sampleOffset),
                                                   chunk,
                                                   levelSmoothed,
                                                   heavySmoothed,
                                                   breakSmoothed,
                                                   activeBlendSmoothed,
                                                   false,
                                                   levelRampBuffer.data(),
                                                   heavyRampBuffer.data(),
                                                   breakRampBuffer.data(),
                                                   blendRampBuffer.data());
            }
            else
            {
                // Mono-in / Stereo-out: copy processed mono guitar signal to Right output channel
                buffer.copyFrom (1, sampleOffset, buffer, 0, sampleOffset, chunk);
            }
        }

        sampleOffset += chunk;
    }
}

void JawBreakerAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto state = apvts.copyState();
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void JawBreakerAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xmlState = getXmlFromBinary (data, sizeInBytes))
    {
        if (xmlState->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
    }
}

juce::AudioProcessorEditor* JawBreakerAudioProcessor::createEditor()
{
    return new JawBreakerAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new JawBreakerAudioProcessor();
}
