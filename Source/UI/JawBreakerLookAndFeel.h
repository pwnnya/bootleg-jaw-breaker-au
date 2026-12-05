#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace jawbreaker::ui
{

/**
 * Custom classic black fluted stompbox knob with white pointer indicator,
 * Shift-fine-drag, mouse wheel fine tune, double-click reset, and subtle floating readout.
 */
class StompKnob final : public juce::Slider,
                        private juce::Timer
{
public:
    explicit StompKnob (const juce::String& paramLabel)
        : labelText (paramLabel)
    {
        setSliderStyle (juce::Slider::RotaryVerticalDrag);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setRotaryParameters (juce::MathConstants<float>::pi * 1.24f,
                             juce::MathConstants<float>::pi * 2.76f,
                             true);
        setMouseDragSensitivity (145);
        setScrollWheelEnabled (true);
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        startTimerHz (60);
    }

    ~StompKnob() override
    {
        stopTimer();
    }

    bool hitTest (int x, int y) override
    {
        const auto knobArea = getKnobSquareBounds();
        const auto centre   = knobArea.getCentre();
        const float radius  = knobArea.getWidth() * 0.50f;
        const float dx      = static_cast<float> (x) - centre.x;
        const float dy      = static_cast<float> (y) - centre.y;
        return (dx * dx + dy * dy) <= (radius * radius);
    }

    void mouseEnter (const juce::MouseEvent& e) override
    {
        isHovering = true;
        juce::Slider::mouseEnter (e);
    }

    void mouseExit (const juce::MouseEvent& e) override
    {
        isHovering = false;
        juce::Slider::mouseExit (e);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        isDraggingKnob = true;
        setMouseDragSensitivity (e.mods.isShiftDown() ? 420 : 145);
        juce::Slider::mouseDown (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        setMouseDragSensitivity (e.mods.isShiftDown() ? 420 : 145);
        juce::Slider::mouseDrag (e);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        isDraggingKnob = false;
        juce::Slider::mouseUp (e);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        wheelHoldFrames = 38; // Keep subtle tooltip visible ~0.6s after wheel tweak
        juce::WheelDetailsFineHelper::apply (*this, e, wheel);
    }

    void paint (juce::Graphics& g) override
    {
        const auto knobBounds = getKnobSquareBounds();
        const auto centre     = knobBounds.getCentre();
        const float outerR    = knobBounds.getWidth() * 0.45f;

        const float normVal = static_cast<float> (valueToProportionOfLength (getValue()));
        const auto rotaryParams = getRotaryParameters();
        const float angle = rotaryParams.startAngleRadians
                          + normVal * (rotaryParams.endAngleRadians - rotaryParams.startAngleRadians);

        // 1. Multi-layer cast shadow onto purple metallic faceplate
        for (int i = 4; i >= 1; --i)
        {
            const float spread = static_cast<float> (i) * 1.9f;
            const float alpha  = 0.11f * static_cast<float> (5 - i);
            g.setColour (juce::Colours::black.withAlpha (alpha));
            g.fillEllipse (centre.x - outerR - spread * 0.35f + 1.2f,
                           centre.y - outerR - spread * 0.25f + 5.2f + spread * 0.45f,
                           (outerR + spread * 0.35f) * 2.0f,
                           (outerR + spread * 0.35f) * 2.0f);
        }

        // 2. Base recessed bushing shadow ring
        g.setColour (juce::Colour (0x99120324));
        g.fillEllipse (centre.x - outerR - 1.2f, centre.y - outerR - 1.2f,
                       (outerR + 1.2f) * 2.0f, (outerR + 1.2f) * 2.0f);

        // 3. Classic 7-lobe fluted black phenolic skirt (rotates with knob angle)
        juce::Path flutedSkirt;
        constexpr int kNumSteps  = 140;
        constexpr int kNumFlutes = 7;
        for (int i = 0; i < kNumSteps; ++i)
        {
            const float theta = juce::MathConstants<float>::twoPi * static_cast<float> (i) / static_cast<float> (kNumSteps);
            const float rel   = theta - angle;
            const float flute = 0.965f + 0.035f * std::cos (static_cast<float> (kNumFlutes) * rel);
            const float r     = outerR * flute;
            const float px    = centre.x + r * std::sin (theta);
            const float py    = centre.y - r * std::cos (theta);

            if (i == 0)
                flutedSkirt.startNewSubPath (px, py);
            else
                flutedSkirt.lineTo (px, py);
        }
        flutedSkirt.closeSubPath();

        // Glossy phenolic black body fill with studio directional lighting (world-space)
        {
            juce::ColourGradient skirtGrad (
                juce::Colour (0xFF3A3942), centre.x - outerR * 0.65f, centre.y - outerR * 0.75f,
                juce::Colour (0xFF09080C), centre.x + outerR * 0.70f, centre.y + outerR * 0.80f,
                false);
            skirtGrad.addColour (0.42, juce::Colour (0xFF17161C));
            g.setGradientFill (skirtGrad);
            g.fillPath (flutedSkirt);
        }

        // Subtle silver-violet rim catchlight on skirt edge
        {
            juce::ColourGradient skirtRim (
                juce::Colour (0x66D6C8EA), centre.x - outerR * 0.7f, centre.y - outerR * 0.8f,
                juce::Colour (0x22000000), centre.x + outerR * 0.7f, centre.y + outerR * 0.8f,
                false);
            g.setGradientFill (skirtRim);
            g.strokePath (flutedSkirt, juce::PathStrokeType (1.0f));
        }

        // 4. Inner chamfered bevel & glossy black dome cap
        const float capR = outerR * 0.77f;
        {
            juce::ColourGradient bevelGrad (
                juce::Colour (0xFF08070B), centre.x - capR, centre.y - capR,
                juce::Colour (0xFF2E2C36), centre.x + capR, centre.y + capR,
                false);
            g.setGradientFill (bevelGrad);
            g.fillEllipse (centre.x - capR - 1.5f, centre.y - capR - 1.5f,
                           (capR + 1.5f) * 2.0f, (capR + 1.5f) * 2.0f);

            juce::ColourGradient domeGrad (
                juce::Colour (0xFF35333E), centre.x - capR * 0.55f, centre.y - capR * 0.65f,
                juce::Colour (0xFF0D0C10), centre.x + capR * 0.65f, centre.y + capR * 0.70f,
                true);
            domeGrad.addColour (0.55, juce::Colour (0xFF18171E));
            g.setGradientFill (domeGrad);
            g.fillEllipse (centre.x - capR, centre.y - capR, capR * 2.0f, capR * 2.0f);
        }

        // Studio glossy specular arc on top-left of black dome (matches shop photo gloss)
        {
            juce::Path glossArc;
            glossArc.addCentredArc (centre.x, centre.y, capR * 0.80f, capR * 0.80f,
                                    0.0f, -0.85f, -0.18f, true);
            g.setColour (juce::Colours::white.withAlpha (0.16f));
            g.strokePath (glossArc, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 5. Crisp white pointer indicator line (from inner dome toward skirt edge)
        {
            const float sinA = std::sin (angle);
            const float cosA = std::cos (angle);

            const juce::Point<float> pInner (centre.x + (outerR * 0.28f) * sinA,
                                             centre.y - (outerR * 0.28f) * cosA);
            const juce::Point<float> pOuter (centre.x + (outerR * 0.93f) * sinA,
                                             centre.y - (outerR * 0.93f) * cosA);

            // Subtle groove shadow around pointer
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.drawLine (juce::Line<float> (pInner, pOuter), 4.6f);

            // White inlaid pointer line
            juce::Path ptr;
            ptr.startNewSubPath (pInner);
            ptr.lineTo (pOuter);
            g.setColour (juce::Colour (0xFFF7F5FA));
            g.strokePath (ptr, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 6. Subtle floating value readout pill above knob on hover / drag / wheel
        if (tooltipAlpha > 0.01f)
        {
            const float displayVal = static_cast<float> (getValue()) * 10.0f;
            const juce::String readout = labelText + "  " + juce::String (displayVal, 1);

            const juce::Rectangle<float> pillRect (centre.x - 39.0f, 1.5f, 78.0f, 19.0f);
            g.setColour (juce::Colour (0xFF16062C).withAlpha (0.82f * tooltipAlpha));
            g.fillRoundedRectangle (pillRect, 9.5f);

            g.setColour (juce::Colour (0xFFEADCF8).withAlpha (0.26f * tooltipAlpha));
            g.drawRoundedRectangle (pillRect, 9.5f, 0.85f);

            g.setColour (juce::Colour (0xFFF8F4FF).withAlpha (0.92f * tooltipAlpha));
            g.setFont (juce::Font (juce::FontOptions (11.0f).withStyle ("Bold")));
            g.drawText (readout, pillRect.toNearestInt(), juce::Justification::centred, false);
        }
    }

private:
    struct WheelDetailsFineHelper
    {
        static void apply (juce::Slider& s, const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
        {
            const double delta = (std::abs (wheel.deltaY) > std::abs (wheel.deltaX)) ? wheel.deltaY : wheel.deltaX;
            if (std::abs (delta) < 1.0e-5)
                return;

            const double scale = e.mods.isShiftDown() ? 0.012 : 0.045;
            const double next  = juce::jlimit (s.getMinimum(), s.getMaximum(), s.getValue() + delta * scale);
            s.setValue (next, juce::sendNotificationSync);
        }
    };

    juce::Rectangle<float> getKnobSquareBounds() const noexcept
    {
        auto b = getLocalBounds().toFloat();
        b.removeFromTop (22.0f); // Reserved space for subtle floating value pill
        const float side = std::min (b.getWidth(), b.getHeight());
        return b.withSizeKeepingCentre (side, side);
    }

    void timerCallback() override
    {
        if (wheelHoldFrames > 0)
            --wheelHoldFrames;

        const bool shouldShow = isHovering || isDraggingKnob || (wheelHoldFrames > 0);
        const float target    = shouldShow ? 1.0f : 0.0f;
        const float next      = tooltipAlpha + (target - tooltipAlpha) * (shouldShow ? 0.28f : 0.14f);

        if (std::abs (next - tooltipAlpha) > 0.003f)
        {
            tooltipAlpha = next;
            repaint();
        }
        else if (tooltipAlpha != target)
        {
            tooltipAlpha = target;
            repaint();
        }
    }

    juce::String labelText;
    bool  isHovering      = false;
    bool  isDraggingKnob  = false;
    int   wheelHoldFrames = 0;
    float tooltipAlpha    = 0.0f;
};

/**
 * Heavy-duty machined chrome 3PDT stompbox footswitch (toggles Bypass parameter).
 */
class FootswitchButton final : public juce::ToggleButton
{
public:
    FootswitchButton()
    {
        setClickingTogglesState (true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    bool hitTest (int x, int y) override
    {
        const auto c   = getLocalBounds().toFloat().getCentre();
        const float r  = std::min (getWidth(), getHeight()) * 0.46f;
        const float dx = static_cast<float> (x) - c.x;
        const float dy = static_cast<float> (y) - c.y;
        return (dx * dx + dy * dy) <= (r * r);
    }

    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override
    {
        const auto bounds  = getLocalBounds().toFloat();
        const auto centre  = bounds.getCentre();
        const float hexR   = std::min (bounds.getWidth(), bounds.getHeight()) * 0.44f;

        // 1. Cast shadow on faceplate
        g.setColour (juce::Colours::black.withAlpha (0.42f));
        g.fillEllipse (centre.x - hexR * 0.98f + 1.5f,
                       centre.y - hexR * 0.94f + 4.8f,
                       hexR * 1.96f,
                       hexR * 1.96f);

        // 2. Outer black/dark metal dress washer ring
        g.setColour (juce::Colour (0xFF231C2E));
        g.fillEllipse (centre.x - hexR * 1.02f, centre.y - hexR * 1.02f, hexR * 2.04f, hexR * 2.04f);

        // 3. Machined 6-sided hexagonal chrome nut
        juce::Path hexPath;
        for (int i = 0; i < 6; ++i)
        {
            const float a = juce::MathConstants<float>::pi / 6.0f
                          + static_cast<float> (i) * (juce::MathConstants<float>::pi / 3.0f);
            const float px = centre.x + hexR * std::cos (a);
            const float py = centre.y + hexR * std::sin (a);
            if (i == 0)
                hexPath.startNewSubPath (px, py);
            else
                hexPath.lineTo (px, py);
        }
        hexPath.closeSubPath();
        const auto roundedHex = hexPath.createPathWithRoundedCorners (4.2f);

        {
            juce::ColourGradient nutGrad (
                juce::Colour (0xFFF4F6FA), centre.x - hexR * 0.8f, centre.y - hexR * 0.85f,
                juce::Colour (0xFF5D626E), centre.x + hexR * 0.85f, centre.y + hexR * 0.85f,
                false);
            nutGrad.addColour (0.35, juce::Colour (0xFFD2D7E0));
            nutGrad.addColour (0.65, juce::Colour (0xFF8C929E));
            nutGrad.addColour (0.85, juce::Colour (0xFFC2C8D2));
            g.setGradientFill (nutGrad);
            g.fillPath (roundedHex);

            g.setColour (juce::Colour (0xFF393B44));
            g.strokePath (roundedHex, juce::PathStrokeType (1.1f));
        }

        // 4. Stepped chrome threaded collar & inner shadow recess
        const float collarR = hexR * 0.76f;
        {
            juce::ColourGradient collarGrad (
                juce::Colour (0xFF3B3E47), centre.x - collarR, centre.y - collarR,
                juce::Colour (0xFFE3E7F0), centre.x + collarR, centre.y + collarR,
                false);
            collarGrad.addColour (0.5, juce::Colour (0xFF8D93A0));
            g.setGradientFill (collarGrad);
            g.fillEllipse (centre.x - collarR, centre.y - collarR, collarR * 2.0f, collarR * 2.0f);

            g.setColour (juce::Colour (0xFF1A1B20));
            g.fillEllipse (centre.x - collarR * 0.82f, centre.y - collarR * 0.82f,
                           collarR * 1.64f, collarR * 1.64f);
        }

        // 5. Central brushed silver plunger actuator (depresses slightly on click)
        const float pressOffset = shouldDrawButtonAsDown ? 1.4f : 0.0f;
        const float plungerR    = hexR * (shouldDrawButtonAsDown ? 0.54f : 0.56f);
        const juce::Point<float> pCentre (centre.x, centre.y + pressOffset);

        if (! shouldDrawButtonAsDown)
        {
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.fillEllipse (pCentre.x - plungerR, pCentre.y - plungerR + 2.2f,
                           plungerR * 2.0f, plungerR * 2.0f);
        }

        {
            juce::ColourGradient capRim (
                juce::Colour (0xFFFAFAFE), pCentre.x - plungerR * 0.75f, pCentre.y - plungerR * 0.75f,
                juce::Colour (0xFF7B808C), pCentre.x + plungerR * 0.85f, pCentre.y + plungerR * 0.85f,
                false);
            capRim.addColour (0.50, juce::Colour (0xFFC8CDD6));
            g.setGradientFill (capRim);
            g.fillEllipse (pCentre.x - plungerR, pCentre.y - plungerR, plungerR * 2.0f, plungerR * 2.0f);

            const float faceR = plungerR * 0.84f;
            juce::ColourGradient faceGrad (
                juce::Colour (0xFFEFF2F7), pCentre.x - faceR * 0.45f, pCentre.y - faceR * 0.55f,
                juce::Colour (0xFF9EA4B0), pCentre.x + faceR * 0.75f, pCentre.y + faceR * 0.75f,
                true);
            faceGrad.addColour (0.60, juce::Colour (0xFFC7CCD6));
            g.setGradientFill (faceGrad);
            g.fillEllipse (pCentre.x - faceR, pCentre.y - faceR, faceR * 2.0f, faceR * 2.0f);
        }

        if (shouldDrawButtonAsHighlighted)
        {
            g.setColour (juce::Colours::white.withAlpha (0.14f));
            g.fillEllipse (pCentre.x - plungerR, pCentre.y - plungerR, plungerR * 2.0f, plungerR * 2.0f);
        }
    }
};

} // namespace jawbreaker::ui
