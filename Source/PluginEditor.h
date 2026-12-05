#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "UI/JawBreakerLookAndFeel.h"
#include "UI/GeminiBadge.h"

class JawBreakerAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                             private juce::Timer
{
public:
    explicit JawBreakerAudioProcessorEditor (JawBreakerAudioProcessor&);
    ~JawBreakerAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    void drawSideAudioJacks (juce::Graphics& g) const;
    void drawEnclosureBody (juce::Graphics& g, juce::Rectangle<float> boxBounds) const;
    void drawPowerLed (juce::Graphics& g, juce::Point<float> centre) const;
    void drawSilkscreenGraphics (juce::Graphics& g, juce::Rectangle<float> plateBounds) const;
    static void drawLeftArrow (juce::Graphics& g, juce::Rectangle<float> area);

    JawBreakerAudioProcessor& audioProcessor;

    jawbreaker::ui::StompKnob levelKnob { "LEVEL" };
    jawbreaker::ui::StompKnob heavyKnob { "HEAVY" };
    jawbreaker::ui::StompKnob breakKnob { "BREAK" };
    jawbreaker::ui::FootswitchButton bypassFootswitch;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> levelAttachment;
    std::unique_ptr<SliderAttachment> heavyAttachment;
    std::unique_ptr<SliderAttachment> breakAttachment;
    std::unique_ptr<ButtonAttachment> bypassAttachment;

    float ledGlowAmount = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JawBreakerAudioProcessorEditor)
};
