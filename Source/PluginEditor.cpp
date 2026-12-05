#include "PluginEditor.h"

JawBreakerAudioProcessorEditor::JawBreakerAudioProcessorEditor (JawBreakerAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p)
{
    addAndMakeVisible (levelKnob);
    addAndMakeVisible (heavyKnob);
    addAndMakeVisible (breakKnob);
    addAndMakeVisible (bypassFootswitch);

    auto& apvts = audioProcessor.getAPVTS();
    levelAttachment  = std::make_unique<SliderAttachment> (apvts, JawBreakerAudioProcessor::kParamLevel,  levelKnob);
    heavyAttachment  = std::make_unique<SliderAttachment> (apvts, JawBreakerAudioProcessor::kParamHeavy,  heavyKnob);
    breakAttachment  = std::make_unique<SliderAttachment> (apvts, JawBreakerAudioProcessor::kParamBreak,  breakKnob);
    bypassAttachment = std::make_unique<ButtonAttachment> (apvts, JawBreakerAudioProcessor::kParamBypass, bypassFootswitch);

    levelKnob.setDoubleClickReturnValue (true, 0.55);
    heavyKnob.setDoubleClickReturnValue (true, 0.50);
    breakKnob.setDoubleClickReturnValue (true, 0.55);

    ledGlowAmount = audioProcessor.isEffectBypassed() ? 0.0f : 1.0f;

    setOpaque (true);
    setSize (420, 560);
    startTimerHz (60);
}

JawBreakerAudioProcessorEditor::~JawBreakerAudioProcessorEditor()
{
    stopTimer();
}

void JawBreakerAudioProcessorEditor::timerCallback()
{
    const float target = audioProcessor.isEffectBypassed() ? 0.0f : 1.0f;
    const float next   = ledGlowAmount + (target - ledGlowAmount) * (target > ledGlowAmount ? 0.35f : 0.22f);

    if (std::abs (next - ledGlowAmount) > 0.002f)
    {
        ledGlowAmount = next;
        repaint (150, 20, 120, 90);
    }
    else if (ledGlowAmount != target)
    {
        ledGlowAmount = target;
        repaint (150, 20, 120, 90);
    }
}

void JawBreakerAudioProcessorEditor::resized()
{
    // StompKnob includes 22px top space for subtle hover readout pill; knob disc center is at y = 166
    constexpr int kKnobWidth  = 96;
    constexpr int kKnobHeight = 118; // 22px tooltip headroom + 96px square knob area
    constexpr int kKnobTop    = 166 - 22 - (96 / 2); // 96

    levelKnob.setBounds (94  - kKnobWidth / 2, kKnobTop, kKnobWidth, kKnobHeight);
    heavyKnob.setBounds (210 - kKnobWidth / 2, kKnobTop, kKnobWidth, kKnobHeight);
    breakKnob.setBounds (326 - kKnobWidth / 2, kKnobTop, kKnobWidth, kKnobHeight);

    // Lower-center 3PDT chrome footswitch
    bypassFootswitch.setBounds (210 - 38, 386 - 38, 76, 76);
}

void JawBreakerAudioProcessorEditor::drawSideAudioJacks (juce::Graphics& g) const
{
    auto drawSingleJack = [&g] (float xEdge, float cy, bool isLeftSide)
    {
        const float dir = isLeftSide ? -1.0f : 1.0f;

        // Inner dark fiber washer against enclosure side wall
        const juce::Rectangle<float> washer (
            isLeftSide ? xEdge - 3.5f : xEdge,
            cy - 20.0f, 3.5f, 40.0f);
        g.setColour (juce::Colour (0xFF232229));
        g.fillRoundedRectangle (washer, 1.0f);

        // Chrome hex nut side profile
        const juce::Rectangle<float> nut (
            isLeftSide ? xEdge - 10.5f : xEdge + 3.5f,
            cy - 16.5f, 7.0f, 33.0f);
        juce::ColourGradient nutGrad (
            juce::Colour (0xFFF4F6FA), nut.getX(), nut.getY(),
            juce::Colour (0xFF5D6370), nut.getX(), nut.getBottom(),
            false);
        nutGrad.addColour (0.28, juce::Colour (0xFFDCE0E8));
        nutGrad.addColour (0.55, juce::Colour (0xFF8C929E));
        nutGrad.addColour (0.80, juce::Colour (0xFFC8CDD6));
        g.setGradientFill (nutGrad);
        g.fillRoundedRectangle (nut, 1.8f);
        g.setColour (juce::Colour (0xFF3A3D46));
        g.drawRoundedRectangle (nut, 1.8f, 0.8f);

        //Nut facet lines
        g.setColour (juce::Colours::black.withAlpha (0.28f));
        g.drawHorizontalLine (juce::roundToInt (cy - 7.5f), nut.getX() + 0.5f, nut.getRight() - 0.5f);
        g.drawHorizontalLine (juce::roundToInt (cy + 7.5f), nut.getX() + 0.5f, nut.getRight() - 0.5f);

        // Threaded chrome jack sleeve tip
        const juce::Rectangle<float> sleeve (
            isLeftSide ? xEdge - 15.0f : xEdge + 10.5f,
            cy - 11.5f, 4.5f, 23.0f);
        juce::ColourGradient sleeveGrad (
            juce::Colour (0xFFE5E9F0), sleeve.getX(), sleeve.getY(),
            juce::Colour (0xFF6B707C), sleeve.getX(), sleeve.getBottom(),
            false);
        sleeveGrad.addColour (0.5, juce::Colour (0xFFAFB5C0));
        g.setGradientFill (sleeveGrad);
        g.fillRoundedRectangle (sleeve, 1.4f);
        juce::ignoreUnused (dir);
    };

    drawSingleJack (19.0f,  274.0f, true);  // Left:  OUT jack
    drawSingleJack (401.0f, 274.0f, false); // Right: IN jack
}

void JawBreakerAudioProcessorEditor::drawEnclosureBody (juce::Graphics& g, juce::Rectangle<float> boxBounds) const
{
    // 1. Studio ambient dark backdrop
    {
        juce::ColourGradient bgGrad (
            juce::Colour (0xFF1B1922), 210.0f, 0.0f,
            juce::Colour (0xFF0E0D13), 210.0f, 560.0f,
            false);
        g.setGradientFill (bgGrad);
        g.fillAll();
    }

    // Soft drop shadow beneath aluminum stompbox
    for (int i = 5; i >= 1; --i)
    {
        const float exp = static_cast<float> (i) * 2.2f;
        g.setColour (juce::Colours::black.withAlpha (0.09f * static_cast<float> (6 - i)));
        g.fillRoundedRectangle (boxBounds.expanded (exp * 0.45f).translated (0.0f, exp * 0.65f), 20.0f);
    }

    // 2. Die-cast silver aluminum outer enclosure rim & chamfered bevel
    {
        juce::ColourGradient silverRim (
            juce::Colour (0xFFF2F5FA), boxBounds.getX(), boxBounds.getY(),
            juce::Colour (0xFF777E8B), boxBounds.getRight(), boxBounds.getBottom(),
            false);
        silverRim.addColour (0.25, juce::Colour (0xFFD8DDE6));
        silverRim.addColour (0.55, juce::Colour (0xFFB5BCC8));
        silverRim.addColour (0.82, juce::Colour (0xFF939AA7));
        g.setGradientFill (silverRim);
        g.fillRoundedRectangle (boxBounds, 18.0f);

        // Crisp machined aluminum outer highlight edge
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.drawRoundedRectangle (boxBounds.reduced (0.6f), 17.5f, 1.0f);

        // Inner bevel lip between silver enclosure and inset purple faceplate
        const auto lipBounds = boxBounds.reduced (5.2f);
        juce::ColourGradient lipGrad (
            juce::Colour (0xFF5D626E), lipBounds.getX(), lipBounds.getY(),
            juce::Colour (0xFFE6EAF2), lipBounds.getRight(), lipBounds.getBottom(),
            false);
        g.setGradientFill (lipGrad);
        g.fillRoundedRectangle (lipBounds, 13.8f);
    }

    // 3. Signature Boot-Leg Metallic Royal Purple Faceplate
    const auto plateBounds = boxBounds.reduced (6.8f);
    {
        juce::ColourGradient purpleBase (
            juce::Colour (0xFF7329CC), plateBounds.getCentreX() - 40.0f, plateBounds.getY() + 30.0f,
            juce::Colour (0xFF4C148F), plateBounds.getCentreX() + 50.0f, plateBounds.getBottom(),
            false);
        purpleBase.addColour (0.38, juce::Colour (0xFF631FB6));
        purpleBase.addColour (0.72, juce::Colour (0xFF5719A3));
        g.setGradientFill (purpleBase);
        g.fillRoundedRectangle (plateBounds, 12.2f);

        // Subtle metallic sheen highlight across upper-middle panel
        juce::Graphics::ScopedSaveState clipState (g);
        juce::Path plateClip;
        plateClip.addRoundedRectangle (plateBounds, 12.2f);
        g.reduceClipRegion (plateClip);

        juce::ColourGradient sheen (
            juce::Colour (0x24D8B4FF), plateBounds.getX() + 30.0f, plateBounds.getY() + 20.0f,
            juce::Colour (0x00631FB6), plateBounds.getRight() - 20.0f, plateBounds.getCentreY() + 90.0f,
            true);
        g.setGradientFill (sheen);
        g.fillRect (plateBounds);

        // Subtle brushed vertical metallic luster lines (pure vector, ultra-subtle)
        for (int x = static_cast<int> (plateBounds.getX()); x < static_cast<int> (plateBounds.getRight()); x += 3)
        {
            const float phase = std::sin (static_cast<float> (x) * 0.37f) * 0.5f + 0.5f;
            g.setColour (juce::Colours::white.withAlpha (0.008f + 0.009f * phase));
            g.drawVerticalLine (x, plateBounds.getY(), plateBounds.getBottom());
        }

        // Edge depth vignette inside faceplate border
        g.setColour (juce::Colour (0x551A0436));
        g.drawRoundedRectangle (plateBounds.reduced (0.5f), 12.0f, 1.8f);
    }
}

void JawBreakerAudioProcessorEditor::drawPowerLed (juce::Graphics& g, juce::Point<float> centre) const
{
    // 1. Ambient red glow cast onto metallic purple panel when ON
    if (ledGlowAmount > 0.01f)
    {
        juce::ColourGradient outerBloom (
            juce::Colour (0xFFFF2438).withAlpha (0.42f * ledGlowAmount), centre.x, centre.y,
            juce::Colour (0x00FF2438), centre.x + 36.0f, centre.y + 36.0f,
            true);
        g.setGradientFill (outerBloom);
        g.fillEllipse (centre.x - 36.0f, centre.y - 36.0f, 72.0f, 72.0f);
    }

    // 2. Sculpted black plastic LED bezel holder
    const float bezelR = 13.0f;
    g.setColour (juce::Colours::black.withAlpha (0.48f));
    g.fillEllipse (centre.x - bezelR + 0.8f, centre.y - bezelR + 2.2f, bezelR * 2.0f, bezelR * 2.0f);

    {
        juce::ColourGradient bezelGrad (
            juce::Colour (0xFF3A3742), centre.x - bezelR * 0.7f, centre.y - bezelR * 0.7f,
            juce::Colour (0xFF0A090E), centre.x + bezelR * 0.8f, centre.y + bezelR * 0.8f,
            false);
        bezelGrad.addColour (0.5, juce::Colour (0xFF1A1820));
        g.setGradientFill (bezelGrad);
        g.fillEllipse (centre.x - bezelR, centre.y - bezelR, bezelR * 2.0f, bezelR * 2.0f);

        g.setColour (juce::Colour (0xFF07060A));
        g.fillEllipse (centre.x - bezelR * 0.74f, centre.y - bezelR * 0.74f,
                       bezelR * 1.48f, bezelR * 1.48f);
    }

    // 3. 5mm Red Dome LED (interpolates between unlit ruby lens and glowing scarlet LED)
    const float lensR = 8.4f;
    {
        const auto offTop = juce::Colour (0xFF4D0B18);
        const auto offBot = juce::Colour (0xFF1C0308);
        const auto onTop  = juce::Colour (0xFFFF6B5E);
        const auto onBot  = juce::Colour (0xFFD90B1C);

        juce::ColourGradient lensGrad (
            offTop.interpolatedWith (onTop, ledGlowAmount), centre.x - lensR * 0.35f, centre.y - lensR * 0.45f,
            offBot.interpolatedWith (onBot, ledGlowAmount), centre.x + lensR * 0.65f, centre.y + lensR * 0.70f,
            true);
        g.setGradientFill (lensGrad);
        g.fillEllipse (centre.x - lensR, centre.y - lensR, lensR * 2.0f, lensR * 2.0f);
    }

    if (ledGlowAmount > 0.02f)
    {
        // Hot emitter core when lit
        juce::ColourGradient hotCore (
            juce::Colour (0xFFFFE6DC).withAlpha (0.92f * ledGlowAmount), centre.x - 1.2f, centre.y - 1.5f,
            juce::Colour (0x00FF3B30), centre.x + 5.5f, centre.y + 5.5f,
            true);
        g.setGradientFill (hotCore);
        g.fillEllipse (centre.x - 6.0f, centre.y - 6.0f, 12.0f, 12.0f);
    }

    // Crisp glass specular dot (visible whether LED is ON or OFF)
    g.setColour (juce::Colours::white.withAlpha (0.42f + 0.30f * ledGlowAmount));
    g.fillEllipse (centre.x - 4.2f, centre.y - 4.8f, 3.6f, 2.4f);
}

void JawBreakerAudioProcessorEditor::drawLeftArrow (juce::Graphics& g, juce::Rectangle<float> area)
{
    const float cy    = area.getCentreY();
    const float leftX = area.getX() + 2.0f;
    const float rightX = area.getRight() - 2.0f;
    const float headW = 6.5f;
    const float headH = 5.2f;

    juce::Path arrow;
    arrow.startNewSubPath (rightX, cy);
    arrow.lineTo (leftX + 1.0f, cy);

    arrow.startNewSubPath (leftX + headW, cy - headH);
    arrow.lineTo (leftX, cy);
    arrow.lineTo (leftX + headW, cy + headH);

    g.strokePath (arrow, juce::PathStrokeType (2.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
}

void JawBreakerAudioProcessorEditor::drawSilkscreenGraphics (juce::Graphics& g, juce::Rectangle<float> plateBounds) const
{
    const auto silkWhite = juce::Colour (0xFFF5F2FA);

    // 1. "ON" below power LED
    g.setColour (silkWhite);
    g.setFont (juce::Font (juce::FontOptions (15.5f).withStyle ("Bold")).withHorizontalScale (1.06f));
    g.drawText ("ON", juce::Rectangle<int> (180, 79, 60, 20), juce::Justification::centred, false);

    // 2. Knob labels: LEVEL, HEAVY, BREAK
    const auto knobFont = juce::Font (juce::FontOptions (15.5f).withStyle ("Bold"))
                              .withHorizontalScale (1.08f)
                              .withExtraKerningFactor (0.04f);
    g.setFont (knobFont);
    g.drawText ("LEVEL", juce::Rectangle<int> (94  - 48, 214, 96, 22), juce::Justification::centred, false);
    g.drawText ("HEAVY", juce::Rectangle<int> (210 - 48, 214, 96, 22), juce::Justification::centred, false);
    g.drawText ("BREAK", juce::Rectangle<int> (326 - 48, 214, 96, 22), juce::Justification::centred, false);

    // 3. "OUT <-" (left) and "IN <-" (right) matching Reference Image 3
    const auto ioFont = juce::Font (juce::FontOptions (19.0f).withStyle ("Bold")).withHorizontalScale (1.05f);
    g.setFont (ioFont);
    g.drawText ("OUT", juce::Rectangle<int> (34, 245, 56, 22), juce::Justification::centredLeft, false);
    g.drawText ("IN",  juce::Rectangle<int> (336, 245, 50, 22), juce::Justification::centredRight, false);

    drawLeftArrow (g, juce::Rectangle<float> (35.0f, 270.0f, 20.0f, 14.0f));
    drawLeftArrow (g, juce::Rectangle<float> (365.0f, 270.0f, 20.0f, 14.0f));

    // 4. Iconic "Boot-Leg." vintage bold screen-printed display logotype
    {
        juce::GlyphArrangement bootGlyphs;
        const auto serifDisplayFont = juce::Font (juce::FontOptions{}
                                                      .withName ("Georgia")
                                                      .withHeight (49.0f)
                                                      .withStyle ("Bold"))
                                          .withHorizontalScale (1.03f)
                                          .withExtraKerningFactor (-0.015f);
        bootGlyphs.addLineOfText (serifDisplayFont, "Boot-Leg.", 0.0f, 0.0f);

        juce::Path bootPath;
        bootGlyphs.createPath (bootPath);

        const auto pathBounds = bootPath.getBounds();
        const float targetCx  = plateBounds.getCentreX() + 2.0f;
        const float targetCy  = 292.0f;
        bootPath.applyTransform (juce::AffineTransform::translation (
            targetCx - pathBounds.getCentreX(),
            targetCy - pathBounds.getCentreY()));

        // Subtle screen-print ink shadow
        g.setColour (juce::Colour (0x3815032B));
        g.fillPath (bootPath, juce::AffineTransform::translation (0.8f, 1.4f));

        // Rounded screen-print ink thickening reproduces the chunky organic Boot-Leg. silhouette
        g.setColour (silkWhite);
        g.fillPath (bootPath);
        g.strokePath (bootPath, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 5. "HAND MADE IN TOKYO,OSAKA" subtitle
    {
        const auto subFont = juce::Font (juce::FontOptions (10.2f).withStyle ("Bold"))
                                 .withHorizontalScale (0.98f)
                                 .withExtraKerningFactor (0.05f);
        g.setFont (subFont);
        g.setColour (silkWhite.withAlpha (0.95f));
        g.drawText ("HAND MADE IN TOKYO, OSAKA",
                    juce::Rectangle<int> (80, 322, 260, 16),
                    juce::Justification::centred,
                    false);
    }

    // 6. Bottom heavy wide "Jaw Breaker" logotype + "JBK-1.0" model number
    {
        juce::GlyphArrangement jbGlyphs;
        const auto jbFont = juce::Font (juce::FontOptions{}
                                            .withName ("Futura")
                                            .withHeight (37.5f)
                                            .withStyle ("Bold"))
                                .withHorizontalScale (1.10f)
                                .withExtraKerningFactor (0.005f);
        jbGlyphs.addLineOfText (jbFont, "Jaw Breaker", 0.0f, 0.0f);

        juce::Path jbPath;
        jbGlyphs.createPath (jbPath);

        const auto rawBounds = jbPath.getBounds();
        const float maxW     = plateBounds.getWidth() - 32.0f;
        const float scaleX   = (rawBounds.getWidth() > maxW) ? (maxW / rawBounds.getWidth()) : 1.0f;

        jbPath.applyTransform (
            juce::AffineTransform::translation (-rawBounds.getCentreX(), -rawBounds.getCentreY())
                .scaled (scaleX, 1.0f)
                .translated (plateBounds.getCentreX(), 476.0f));

        g.setColour (juce::Colour (0x3815032B));
        g.fillPath (jbPath, juce::AffineTransform::translation (0.8f, 1.4f));

        g.setColour (silkWhite);
        g.fillPath (jbPath);
        g.strokePath (jbPath, juce::PathStrokeType (1.15f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Model code "JBK-1.0" at bottom right under "Breaker"
        const auto modelFont = juce::Font (juce::FontOptions (14.5f).withStyle ("Bold"))
                                   .withHorizontalScale (1.05f)
                                   .withExtraKerningFactor (0.04f);
        g.setFont (modelFont);
        g.drawText ("JBK-1.0",
                    juce::Rectangle<int> (292, 502, 92, 20),
                    juce::Justification::centredRight,
                    false);
    }

    // 7. Custom inlaid full-color vector Gemini four-pointed star badge (bottom-left corner)
    jawbreaker::ui::GeminiBadge::draw (g, juce::Rectangle<float> (40.0f, 500.0f, 22.0f, 22.0f));
}

void JawBreakerAudioProcessorEditor::paint (juce::Graphics& g)
{
    const juce::Rectangle<float> boxBounds (19.0f, 14.0f, 382.0f, 532.0f);
    const auto plateBounds = boxBounds.reduced (6.8f);

    drawEnclosureBody (g, boxBounds);
    drawSideAudioJacks (g);
    drawPowerLed (g, { 210.0f, 61.0f });
    drawSilkscreenGraphics (g, plateBounds);
}
