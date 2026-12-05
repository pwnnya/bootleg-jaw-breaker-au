#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "DSP/JawBreakerCircuit.h"
#include <array>
#include <vector>

class JawBreakerAudioProcessor final : public juce::AudioProcessor
{
public:
    static constexpr const char* kParamLevel  = "level";
    static constexpr const char* kParamHeavy  = "heavy";
    static constexpr const char* kParamBreak  = "break";
    static constexpr const char* kParamBypass = "bypass";

    JawBreakerAudioProcessor();
    ~JawBreakerAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

#ifdef JucePlugin_Name
    const juce::String getName() const override { return JucePlugin_Name; }
#else
    const juce::String getName() const override { return "Jaw Breaker"; }
#endif

    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "JBK-1.0 Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParameter; }

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    bool isEffectBypassed() const noexcept;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    juce::AudioProcessorValueTreeState apvts;

    std::atomic<float>* levelParamRaw  = nullptr;
    std::atomic<float>* heavyParamRaw  = nullptr;
    std::atomic<float>* breakParamRaw  = nullptr;
    std::atomic<float>* bypassParamRaw = nullptr;
    juce::AudioProcessorParameter* bypassParameter = nullptr;

    std::array<jawbreaker::dsp::JawBreakerChannelCircuit, 2> channelCircuits;

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> levelSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> heavySmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> breakSmoothed;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> activeBlendSmoothed;

    std::vector<float> levelRampBuffer;
    std::vector<float> heavyRampBuffer;
    std::vector<float> breakRampBuffer;
    std::vector<float> blendRampBuffer;

    bool wasStereoInput = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JawBreakerAudioProcessor)
};
