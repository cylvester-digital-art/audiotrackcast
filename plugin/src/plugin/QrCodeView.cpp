// SPDX-License-Identifier: AGPL-3.0-or-later
#include "QrCodeView.h"

#include <qrcodegen.hpp>

void QrCodeView::setText (const juce::String& text)
{
    if (text == current)
        return;
    current = text;
    modules.clear();
    size = 0;

    if (text.isNotEmpty())
    {
        const auto qr = qrcodegen::QrCode::encodeText (text.toRawUTF8(), qrcodegen::QrCode::Ecc::MEDIUM);
        size = qr.getSize();
        modules.resize ((size_t) (size * size));
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                modules[(size_t) (y * size + x)] = qr.getModule (x, y);
    }
    repaint();
}

void QrCodeView::setPlaceholder (const juce::String& text)
{
    placeholder = text;
    repaint();
}

void QrCodeView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto side = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto area = juce::Rectangle<float> (side, side).withCentre (bounds.getCentre());

    if (size == 0)
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRoundedRectangle (area, 10.0f);
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.setFont (juce::FontOptions (13.0f));
        g.drawFittedText (placeholder, area.reduced (16.0f).toNearestInt(), juce::Justification::centred, 4);
        return;
    }

    g.setColour (juce::Colours::white);
    g.fillRoundedRectangle (area, 10.0f);

    constexpr int quietZone = 2;
    const auto cell = std::floor (side / (float) (size + 2 * quietZone));
    const auto drawn = cell * (float) size;
    const auto origin = area.getCentre() - juce::Point<float> (drawn, drawn) * 0.5f;

    g.setColour (juce::Colours::black);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            if (modules[(size_t) (y * size + x)])
                g.fillRect (origin.x + (float) x * cell, origin.y + (float) y * cell, cell, cell);
}
