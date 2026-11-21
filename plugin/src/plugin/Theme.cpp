// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Theme.h"

#include "UiAssets.h"

namespace ui
{
namespace
{
juce::Typeface::Ptr headingTypeface()
{
    static const auto typeface = juce::Typeface::createSystemTypefaceFor (
        UiAssets::zalandosansexpandedblack_ttf, (size_t) UiAssets::zalandosansexpandedblack_ttfSize);
    return typeface;
}

juce::Typeface::Ptr bodyTypeface()
{
    static const auto typeface = juce::Typeface::createSystemTypefaceFor (
        UiAssets::atkinsonhyperlegiblenextregular_ttf, (size_t) UiAssets::atkinsonhyperlegiblenextregular_ttfSize);
    return typeface;
}
} // namespace

juce::Font headingFont (float height)
{
    return juce::Font (juce::FontOptions (headingTypeface()).withHeight (height).withKerningFactor (0.12f));
}

juce::Font bodyFont (float height)
{
    return juce::Font (juce::FontOptions (bodyTypeface()).withHeight (height));
}

std::unique_ptr<juce::Drawable> logo()
{
    return juce::Drawable::createFromImageData (UiAssets::cylvesterdigitalartsupport_svg,
                                                (size_t) UiAssets::cylvesterdigitalartsupport_svgSize);
}

LookAndFeel::LookAndFeel()
{
    using namespace colour;
    setColour (juce::ResizableWindow::backgroundColourId, black);

    setColour (juce::TextButton::buttonColourId, black);
    setColour (juce::TextButton::buttonOnColourId, black);
    setColour (juce::TextButton::textColourOffId, strong);
    setColour (juce::TextButton::textColourOnId, strong);

    setColour (juce::TextEditor::backgroundColourId, deep);
    setColour (juce::TextEditor::textColourId, strong);
    setColour (juce::TextEditor::highlightColourId, white.withAlpha (0.22f));
    setColour (juce::TextEditor::highlightedTextColourId, white);
    setColour (juce::TextEditor::outlineColourId, faint);
    setColour (juce::TextEditor::focusedOutlineColourId, soft);
    setColour (juce::CaretComponent::caretColourId, white);

    setColour (juce::ComboBox::backgroundColourId, deep);
    setColour (juce::ComboBox::textColourId, strong);
    setColour (juce::ComboBox::outlineColourId, faint);
    setColour (juce::ComboBox::arrowColourId, soft);

    setColour (juce::PopupMenu::backgroundColourId, deep);
    setColour (juce::PopupMenu::textColourId, strong);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, white.withAlpha (0.08f));
    setColour (juce::PopupMenu::highlightedTextColourId, white);

    setColour (juce::Label::textColourId, soft);

    setColour (juce::AlertWindow::backgroundColourId, black);
    setColour (juce::AlertWindow::textColourId, strong);
    setColour (juce::AlertWindow::outlineColourId, faint);
}

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont (const juce::Font& font)
{
    // Every font without an explicit typeface is the body font.
    if (font.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return bodyTypeface();
    return juce::LookAndFeel_V4::getTypefaceForFont (font);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool highlighted, bool down)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const float alpha = ! button.isEnabled() ? 0.06f : down ? 0.30f : highlighted ? 0.22f : 0.14f;
    if (down)
    {
        g.setColour (colour::white.withAlpha (0.05f));
        g.fillRoundedRectangle (bounds, 4.0f);
    }
    g.setColour (colour::white.withAlpha (alpha));
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
}

juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int)
{
    return bodyFont (15.0f);
}

void LookAndFeel::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    g.setColour (editor.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (juce::Rectangle<int> (width, height).toFloat(), 4.0f);
}

void LookAndFeel::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& editor)
{
    const bool focused = editor.hasKeyboardFocus (true) && ! editor.isReadOnly();
    g.setColour (focused ? colour::soft : colour::faint);
    g.drawRoundedRectangle (juce::Rectangle<int> (width, height).toFloat().reduced (0.5f), 4.0f, 1.0f);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<int> (width, height).toFloat();
    g.setColour (colour::deep);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (box.hasKeyboardFocus (true) ? colour::soft : colour::faint);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);

    // Chevron
    const auto centre = juce::Point<float> ((float) width - 14.0f, (float) height * 0.5f);
    juce::Path chevron;
    chevron.startNewSubPath (centre.x - 4.0f, centre.y - 2.0f);
    chevron.lineTo (centre.x, centre.y + 2.0f);
    chevron.lineTo (centre.x + 4.0f, centre.y - 2.0f);
    g.setColour (colour::soft);
    g.strokePath (chevron, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font LookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return bodyFont (15.0f);
}

void LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 30, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (colour::deep);
    g.setColour (colour::faint);
    g.drawRect (0, 0, width, height);
}

juce::Font LookAndFeel::getPopupMenuFont()
{
    return bodyFont (16.0f);
}

juce::Font LookAndFeel::getAlertWindowTitleFont()
{
    return headingFont (14.0f);
}

juce::Font LookAndFeel::getAlertWindowMessageFont()
{
    return bodyFont (16.0f);
}

juce::Font LookAndFeel::getAlertWindowFont()
{
    return bodyFont (16.0f);
}
} // namespace ui
