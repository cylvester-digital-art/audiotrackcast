// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace ui
{
// On/off switch with a sliding knob, like a hardware toggle. A ToggleButton,
// so it works with AudioProcessorValueTreeState::ButtonAttachment.
class ToggleSwitch : public juce::ToggleButton,
                     private juce::Timer
{
public:
    ToggleSwitch();
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    void buttonStateChanged() override;
    void clicked() override;
    void timerCallback() override;
    float position = 0.0f; // 0 = off, 1 = on (animated)
};

// A row of mutually exclusive choices (mode, quality).
class SegmentedControl : public juce::Component
{
public:
    void setItems (const juce::StringArray& items);
    void setSelectedIndex (int index, juce::NotificationType = juce::sendNotificationSync);
    int getSelectedIndex() const { return selected; }
    std::function<void (int)> onChange;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    int indexAt (juce::Point<int>) const;
    juce::StringArray items;
    int selected = 0;
    int hovered = -1;
};

// Language codes in one colour; the active one is underlined.
class LanguageSwitch : public juce::Component,
                       private juce::ChangeListener
{
public:
    LanguageSwitch();
    ~LanguageSwitch() override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    int getIdealWidth() const;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    int indexAt (juce::Point<int>) const;
};

// Stereo peak meter with smooth ballistics, a peak-hold line per channel and a
// clip indicator that stays lit until it is clicked.
class LevelMeter : public juce::Component
{
public:
    // Called once per screen refresh on the message thread: returns the
    // highest sample of a channel since the last call, and whether anything
    // reached 0 dBFS since the last call.
    std::function<float (int channel)> takePeak;
    std::function<bool()> takeClipped;

    LevelMeter();
    void paint (juce::Graphics&) override;

    // Fixed levels for screenshots (the snapshot tool has no screen refresh).
    void showLevels (float leftDb, float rightDb, float holdLeftDb, float holdRightDb);
    void mouseUp (const juce::MouseEvent&) override;

private:
    void update (double timestamp);
    juce::Rectangle<float> clipArea() const;
    float yForDb (float db, juce::Rectangle<float> bars) const;

    static constexpr float floorDb = -60.0f;
    struct Channel
    {
        float db = floorDb;     // displayed level
        float holdDb = floorDb; // peak-hold line
        double holdUntil = 0.0;
    };
    Channel channels[2];
    bool clipLit = false;
    double lastTimestamp = 0.0;
    juce::VBlankAttachment vblank;
};

// A "?" in a circle that opens the documentation in the browser.
class HelpButton : public juce::Button
{
public:
    explicit HelpButton (juce::String url);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    void clicked() override;
    juce::String url;
};

// The CYLVESTER logo with "developed by"; opens cylvester.com.
class LogoLink : public juce::Component,
                 private juce::ChangeListener
{
public:
    LogoLink();
    ~LogoLink() override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { repaint(); }
    std::unique_ptr<juce::Drawable> drawable;
};
} // namespace ui
