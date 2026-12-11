// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// CYLVESTER CI for the plugin window: palette black and white, one accent
// (orange), Zalando Sans Expanded Black for headings and Atkinson Hyperlegible
// Next for everything else. Dark first, like a broadcast monitor.
namespace ui
{
namespace colour
{
const juce::Colour black { 0xff141414 };   // palette black: window
const juce::Colour white { 0xfffffafa };   // palette white
const juce::Colour accent { 0xffe64600 };  // palette orange: on air, live, clip
const juce::Colour green { 0xff00ffb4 };   // palette green: transmitting, ready
const juce::Colour deep { 0xff0c0c0c };    // recessed areas (meter, fields)
const juce::Colour strong = white.withAlpha (0.86f);
const juce::Colour soft = white.withAlpha (0.50f);
const juce::Colour faint = white.withAlpha (0.14f);
const juce::Colour line = white.withAlpha (0.08f);
} // namespace colour

juce::Font headingFont (float height);
juce::Font bodyFont (float height);
std::unique_ptr<juce::Drawable> logo(); // "CYLVESTER digital art support", white

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    void fillTextEditorBackground (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool down, int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    juce::Font getPopupMenuFont() override;

    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;
};
} // namespace ui
