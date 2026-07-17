// =============================================================================
//  Aura X — ui/AuraLookAndFeel.h
//
//  Design language (Phase 1 foundation):
//    * Deep charcoal surfaces (#121216 bg, #1C1C22 panels), rounded 12px
//    * One accent: aurora teal (#4FD8C4), warm coral (#FF7A6B) for warnings
//    * Large rotary knobs: thin 270° track, glowing value arc, no skeuomorphism
//    * SF-adjacent geometric sans (falls back to system font)
//  Rendering targets 120 FPS via JUCE's VBlank-synced repaints; heavy visuals
//  (scope/spectrum) move to an OpenGL context in Phase 4.
// =============================================================================
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace aura::ui {

// Palette per docs/DESIGN.md — near-black indigo, aurora teal + violet.
struct Palette
{
    static constexpr uint32_t bg        = 0xFF0D0D13;
    static constexpr uint32_t panel     = 0xFF17171F;
    static constexpr uint32_t panelHi   = 0xFF212129;
    static constexpr uint32_t stroke    = 0xFF2E2E3A;
    static constexpr uint32_t text      = 0xFFECECF2;
    static constexpr uint32_t textDim   = 0xFF8B8B98;
    static constexpr uint32_t accent    = 0xFF4FD8C4;   // aurora teal
    static constexpr uint32_t accent2   = 0xFF7C6FE8;   // aurora violet
    static constexpr uint32_t accentDim = 0xFF2A7A70;
    static constexpr uint32_t warn      = 0xFFFF7A6B;
};

class AuraLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    AuraLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, juce::Colour (Palette::bg));
        setColour (juce::Slider::textBoxTextColourId,     juce::Colour (Palette::text));
        setColour (juce::Slider::textBoxOutlineColourId,  juce::Colours::transparentBlack);
        setColour (juce::Label::textColourId,             juce::Colour (Palette::textDim));
        setColour (juce::ComboBox::backgroundColourId,    juce::Colour (Palette::panelHi));
        setColour (juce::ComboBox::textColourId,          juce::Colour (Palette::text));
        setColour (juce::ComboBox::outlineColourId,       juce::Colour (Palette::stroke));
        setColour (juce::PopupMenu::backgroundColourId,   juce::Colour (Palette::panel));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (Palette::accentDim));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                           float pos, float startAngle, float endAngle,
                           juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
        const auto centre = bounds.getCentre();
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const float angle  = startAngle + pos * (endAngle - startAngle);
        const float lineW  = juce::jmax (2.5f, radius * 0.10f);
        const float arcR   = radius - lineW * 0.5f;

        // Track
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colour (Palette::stroke));
        g.strokePath (track, { lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });

        // Value arc with subtle glow
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, angle, true);
        g.setColour (juce::Colour (Palette::accent).withAlpha (0.25f));
        g.strokePath (value, { lineW * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
        g.setColour (juce::Colour (Palette::accent));
        g.strokePath (value, { lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });

        // Pointer dot
        const float dotR = lineW * 0.9f;
        const auto dot = centre.getPointOnCircumference (arcR - lineW * 1.8f, angle);
        g.setColour (slider.isMouseOverOrDragging() ? juce::Colour (Palette::text)
                                                    : juce::Colour (Palette::textDim));
        g.fillEllipse (dot.x - dotR, dot.y - dotR, dotR * 2.0f, dotR * 2.0f);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool,
                       int, int, int, int, juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
        g.setColour (juce::Colour (Palette::panelHi));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (juce::Colour (box.hasKeyboardFocus (true) ? Palette::accent : Palette::stroke));
        g.drawRoundedRectangle (r, 8.0f, 1.0f);

        juce::Path arrow;
        const float ax = width - 16.0f, ay = height * 0.5f;
        arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
        g.setColour (juce::Colour (Palette::textDim));
        g.fillPath (arrow);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return getUIFont (14.0f); }
    juce::Font getLabelFont (juce::Label&) override       { return getUIFont (12.0f); }

    static juce::Font getUIFont (float height)
    {
        return juce::Font (juce::FontOptions().withHeight (height)
                                              .withName (juce::Font::getDefaultSansSerifFontName()));
    }
};

} // namespace aura::ui
