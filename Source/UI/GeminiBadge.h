#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace jawbreaker::ui
{

/**
 * High-precision vector Gemini full-color four-pointed concave star badge,
 * styled to blend naturally like an anodized custom-shop emblem on the purple enclosure.
 */
struct GeminiBadge
{
    static juce::Path createFourPointStarPath (juce::Point<float> center, float radiusX, float radiusY, float pinch = 0.17f)
    {
        juce::Path star;
        const float cx = center.x;
        const float cy = center.y;
        const float kx = radiusX * pinch;
        const float ky = radiusY * pinch;

        // Top point -> Right point -> Bottom point -> Left point -> Close
        // Smooth tangent-continuous cubic Beziers for authentic Gemini astroid curvature
        star.startNewSubPath (cx, cy - radiusY);

        star.cubicTo (cx,            cy - ky,
                      cx + kx,       cy,
                      cx + radiusX,  cy);

        star.cubicTo (cx + kx,       cy,
                      cx,            cy + ky,
                      cx,            cy + radiusY);

        star.cubicTo (cx,            cy + ky,
                      cx - kx,       cy,
                      cx - radiusX,  cy);

        star.cubicTo (cx - kx,       cy,
                      cx,            cy - ky,
                      cx,            cy - radiusY);

        star.closeSubPath();
        return star;
    }

    static void draw (juce::Graphics& g, juce::Rectangle<float> bounds)
    {
        juce::Graphics::ScopedSaveState state (g);

        const auto center = bounds.getCentre();
        const float rx    = bounds.getWidth() * 0.46f;
        const float ry    = bounds.getHeight() * 0.50f;

        // 1. Subtle recessed shadow & ambient iridescent halo into the purple metal
        {
            juce::ColourGradient ambientGlow (
                juce::Colour (0x387B9DFF), center.x, center.y,
                juce::Colour (0x005C1BA8), center.x + rx * 1.45f, center.y + ry * 1.45f,
                true);
            g.setGradientFill (ambientGlow);
            g.fillEllipse (bounds.expanded (3.5f));
        }

        const auto shadowPath = createFourPointStarPath (center.translated (0.0f, 0.9f), rx, ry, 0.175f);
        g.setColour (juce::Colour (0x5514032A));
        g.fillPath (shadowPath);

        // 2. Primary Gemini multi-stop diagonal spectrum fill (Blue -> Violet -> Coral Rose -> Warm Gold)
        const auto starPath = createFourPointStarPath (center, rx, ry, 0.175f);
        {
            juce::ColourGradient mainGrad (
                juce::Colour (0xFF478CFF), center.x - rx * 0.85f, center.y - ry * 0.85f,
                juce::Colour (0xFFF4AF68), center.x + rx * 0.85f, center.y + ry * 0.85f,
                false);
            mainGrad.addColour (0.34, juce::Colour (0xFF8E74F8));
            mainGrad.addColour (0.68, juce::Colour (0xFFE26987));

            g.setGradientFill (mainGrad);
            g.fillPath (starPath);
        }

        // 3. Secondary cross-axis radial tint for authentic 2D four-corner Gemini richness
        {
            juce::Graphics::ScopedSaveState clipState (g);
            g.reduceClipRegion (starPath);

            juce::ColourGradient cyanAccent (
                juce::Colour (0x7559C3FF), center.x - rx * 0.45f, center.y + ry * 0.45f,
                juce::Colour (0x0059C3FF), center.x + rx * 0.55f, center.y - ry * 0.35f,
                true);
            g.setGradientFill (cyanAccent);
            g.fillRect (bounds.expanded (2.0f));

            // Soft luminous core
            juce::ColourGradient coreGlow (
                juce::Colour (0x50FFFFFF), center.x - rx * 0.10f, center.y - ry * 0.12f,
                juce::Colour (0x00FFFFFF), center.x + rx * 0.52f, center.y + ry * 0.52f,
                true);
            g.setGradientFill (coreGlow);
            g.fillRect (bounds);
        }

        // 4. Delicate anodized metallic rim so it sits naturally in the purple enclosure
        juce::ColourGradient rimGrad (
            juce::Colour (0x90FFFFFF), center.x - rx, center.y - ry,
            juce::Colour (0x38D9B8FF), center.x + rx, center.y + ry,
            false);
        g.setGradientFill (rimGrad);
        g.strokePath (starPath, juce::PathStrokeType (0.75f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
};

} // namespace jawbreaker::ui
