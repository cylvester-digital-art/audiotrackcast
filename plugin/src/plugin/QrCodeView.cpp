// SPDX-License-Identifier: AGPL-3.0-or-later
#include "QrCodeView.h"

#include "Theme.h"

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
        g.setColour (ui::colour::deep);
        g.fillRoundedRectangle (area, 6.0f);
        g.setColour (ui::colour::faint);
        g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);
        g.setColour (ui::colour::soft);
        g.setFont (ui::bodyFont (15.0f));
        g.drawFittedText (placeholder, area.reduced (16.0f).toNearestInt(), juce::Justification::centred, 4);
        return;
    }

    g.setColour (ui::colour::white);
    g.fillRoundedRectangle (area, 6.0f);

    constexpr int quietZone = 2;
    const auto cell = std::floor (side / (float) (size + 2 * quietZone));
    const auto drawn = cell * (float) size;
    const auto origin = area.getCentre() - juce::Point<float> (drawn, drawn) * 0.5f;

    g.setColour (ui::colour::black);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            if (modules[(size_t) (y * size + x)])
                g.fillRect (origin.x + (float) x * cell, origin.y + (float) y * cell, cell, cell);
}

juce::Image QrCodeView::renderImage (int minimumPixels) const
{
    if (size == 0)
        return {};

    constexpr int quietZone = 4; // modules, as the QR standard asks for
    const int modulesAcross = size + 2 * quietZone;
    const int scale = (minimumPixels + modulesAcross - 1) / modulesAcross;
    const int pixels = modulesAcross * scale;

    juce::Image image (juce::Image::RGB, pixels, pixels, false);
    juce::Graphics g (image);
    g.fillAll (juce::Colours::white);
    g.setColour (juce::Colours::black);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            if (modules[(size_t) (y * size + x)])
                g.fillRect ((x + quietZone) * scale, (y + quietZone) * scale, scale, scale);
    return image;
}
