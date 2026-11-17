// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

// Draws a QR code for a text (the listener URL) with a white quiet zone.
class QrCodeView : public juce::Component
{
public:
    void setText (const juce::String& text);
    void setPlaceholder (const juce::String& text);
    void paint (juce::Graphics&) override;

private:
    juce::String current;
    juce::String placeholder;
    int size = 0;
    std::vector<bool> modules;
};
