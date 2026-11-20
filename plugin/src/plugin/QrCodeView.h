// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

// Draws a QR code for a text (the listener URL): black modules on white, so
// every phone camera reads it.
class QrCodeView : public juce::Component
{
public:
    void setText (const juce::String& text);
    void setPlaceholder (const juce::String& text);
    void paint (juce::Graphics&) override;

    bool hasCode() const { return size > 0; }

    // Pure black and white image for printing or projecting: whole pixels
    // per module and the standard quiet zone of 4 modules, at least
    // `minimumPixels` wide.
    juce::Image renderImage (int minimumPixels) const;

private:
    juce::String current;
    juce::String placeholder;
    int size = 0;
    std::vector<bool> modules;
};
