#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <cmath>

namespace SpectralSuite::Theme
{

// Shared Dark Matte Palette (LMMS X / SpectralQ4 / PitchCraft)
inline const juce::Colour kBgObsidian   { 0xff111418 };
inline const juce::Colour kSurfaceSlate { 0xff1a1f26 };
inline const juce::Colour kSurfaceRaise { 0xff222831 };
inline const juce::Colour kBorderMuted  { 0xff2c3440 };
inline const juce::Colour kGridLine     { 0xff202630 };
inline const juce::Colour kTextPrimary  { 0xffe6edf3 };
inline const juce::Colour kTextMuted    { 0xff8b949e };

inline const juce::Colour kAccentCyan   { 0xff2ad1c9 }; // SpectralQ4 primary / analyzer
inline const juce::Colour kAccentAmber  { 0xfff29f4b }; // Dynamic / PitchCraft highlight
inline const juce::Colour kAccentCoral  { 0xfff06a5e }; // Spectral / Clip / Alert
inline const juce::Colour kBlobTerra    { 0xffe07a5f }; // PitchCraft pitch blobs

class DarkMatteLookAndFeel : public juce::LookAndFeel_V4
{
public:
    DarkMatteLookAndFeel()
    {
        setColour(juce::ResizableWindow::backgroundColourId, kBgObsidian);
        setColour(juce::Label::textColourId, kTextPrimary);
        setColour(juce::TextButton::buttonColourId, kSurfaceRaise);
        setColour(juce::TextButton::buttonOnColourId, kAccentCyan.withAlpha(0.28f));
        setColour(juce::TextButton::textColourOffId, kTextPrimary);
        setColour(juce::TextButton::textColourOnId, kAccentCyan);
        setColour(juce::ComboBox::backgroundColourId, kSurfaceSlate);
        setColour(juce::ComboBox::textColourId, kTextPrimary);
        setColour(juce::ComboBox::outlineColourId, kBorderMuted);
        setColour(juce::ComboBox::arrowColourId, kTextMuted);
        setColour(juce::PopupMenu::backgroundColourId, kSurfaceSlate);
        setColour(juce::PopupMenu::textColourId, kTextPrimary);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, kAccentCyan.withAlpha(0.22f));
        setColour(juce::PopupMenu::highlightedTextColourId, kTextPrimary);
        setColour(juce::Slider::textBoxTextColourId, kTextPrimary);
        setColour(juce::Slider::textBoxBackgroundColourId, kSurfaceSlate);
        setColour(juce::Slider::textBoxOutlineColourId, kBorderMuted);
        setColour(juce::ToggleButton::textColourId, kTextPrimary);
        setColour(juce::ToggleButton::tickColourId, kAccentCyan);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(4.0f);
        const auto radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto cx = bounds.getCentreX();
        const auto cy = bounds.getCentreY();
        const auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
        const auto activeColour = accent.isTransparent() ? kAccentCyan : accent;

        // Track background arc
        juce::Path bgArc;
        bgArc.addCentredArc(cx, cy, radius - 3.0f, radius - 3.0f, 0.0f,
                            rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(kBorderMuted);
        g.strokePath(bgArc, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));

        // Active value arc
        juce::Path valArc;
        valArc.addCentredArc(cx, cy, radius - 3.0f, radius - 3.0f, 0.0f,
                             rotaryStartAngle, angle, true);
        g.setColour(activeColour);
        g.strokePath(valArc, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved,
                                                    juce::PathStrokeType::rounded));

        // Center body
        const float bodyR = radius - 8.5f;
        if (bodyR > 2.0f)
        {
            g.setColour(kSurfaceRaise);
            g.fillEllipse(cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f);
            g.setColour(kBorderMuted);
            g.drawEllipse(cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.0f);

            // Indicator needle
            juce::Path needle;
            const float px = cx + std::sin(angle) * (bodyR - 2.0f);
            const float py = cy - std::cos(angle) * (bodyR - 2.0f);
            needle.startNewSubPath(cx, cy);
            needle.lineTo(px, py);
            g.setColour(activeColour);
            g.strokePath(needle, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved,
                                                        juce::PathStrokeType::rounded));
        }
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool isMouseOverButton, bool isButtonDown) override
    {
        auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
        auto fill = backgroundColour;
        if (isButtonDown) fill = fill.brighter(0.12f);
        else if (isMouseOverButton) fill = fill.brighter(0.06f);

        g.setColour(fill);
        g.fillRoundedRectangle(bounds, 5.0f);
        g.setColour(button.getToggleState() ? kAccentCyan.withAlpha(0.75f) : kBorderMuted);
        g.drawRoundedRectangle(bounds, 5.0f, 1.0f);
    }
};

} // namespace SpectralSuite::Theme
