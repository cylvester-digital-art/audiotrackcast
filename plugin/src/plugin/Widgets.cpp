// SPDX-License-Identifier: AGPL-3.0-or-later
#include "Widgets.h"

#include "Strings.h"
#include "Theme.h"

namespace ui
{
// --- ToggleSwitch ------------------------------------------------------------

ToggleSwitch::ToggleSwitch()
{
    setClickingTogglesState (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void ToggleSwitch::buttonStateChanged()
{
    startTimerHz (60);
}

void ToggleSwitch::clicked()
{
    startTimerHz (60);
}

void ToggleSwitch::timerCallback()
{
    const float target = getToggleState() ? 1.0f : 0.0f;
    position += (target - position) * 0.35f;
    if (std::abs (target - position) < 0.01f)
    {
        position = target;
        stopTimer();
    }
    repaint();
}

void ToggleSwitch::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    if (! isTimerRunning())
        position = getToggleState() ? 1.0f : 0.0f;

    auto bounds = getLocalBounds().toFloat();
    const auto track = bounds.removeFromLeft (46.0f).withSizeKeepingCentre (46.0f, 24.0f);
    const float radius = track.getHeight() * 0.5f;

    const auto off = colour::white.withAlpha (highlighted ? 0.16f : 0.11f);
    g.setColour (off.interpolatedWith (colour::green, position));
    g.fillRoundedRectangle (track, radius);

    const float knobSize = track.getHeight() - 6.0f;
    const float x = track.getX() + 3.0f + position * (track.getWidth() - knobSize - 6.0f);
    // White knob when off; dark on the bright green when on.
    g.setColour (colour::white.withAlpha (0.55f).interpolatedWith (colour::black, position));
    g.fillEllipse (x, track.getY() + 3.0f, knobSize, knobSize);

    auto label = getLocalBounds().withTrimmedLeft (58);
    g.setColour (getToggleState() ? colour::white : colour::soft);
    g.setFont (bodyFont (17.0f));
    g.drawText (getButtonText(), label, juce::Justification::centredLeft);
}

// --- SegmentedControl ----------------------------------------------------------

void SegmentedControl::setItems (const juce::StringArray& newItems)
{
    items = newItems;
    repaint();
}

void SegmentedControl::setSelectedIndex (int index, juce::NotificationType notification)
{
    index = juce::jlimit (0, juce::jmax (0, items.size() - 1), index);
    if (index == selected)
        return;
    selected = index;
    repaint();
    if (notification != juce::dontSendNotification && onChange)
        onChange (selected);
}

int SegmentedControl::indexAt (juce::Point<int> p) const
{
    if (items.isEmpty() || ! getLocalBounds().contains (p))
        return -1;
    return juce::jlimit (0, items.size() - 1, p.x * items.size() / juce::jmax (1, getWidth()));
}

void SegmentedControl::mouseDown (const juce::MouseEvent& e)
{
    if (const int index = indexAt (e.getPosition()); index >= 0)
        setSelectedIndex (index);
}

void SegmentedControl::mouseMove (const juce::MouseEvent& e)
{
    if (const int index = indexAt (e.getPosition()); index != hovered)
    {
        hovered = index;
        repaint();
    }
}

void SegmentedControl::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

void SegmentedControl::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (colour::deep);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (colour::faint);
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
    if (items.isEmpty())
        return;

    const float segment = bounds.getWidth() / (float) items.size();
    g.setFont (bodyFont (15.0f));
    for (int i = 0; i < items.size(); ++i)
    {
        const auto cell = juce::Rectangle<float> (bounds.getX() + segment * (float) i, bounds.getY(), segment, bounds.getHeight());
        if (i == selected)
        {
            g.setColour (colour::white.withAlpha (0.13f));
            g.fillRoundedRectangle (cell.reduced (2.0f), 3.0f);
        }
        else if (i > 0 && i != selected + 1)
        {
            g.setColour (colour::line);
            g.drawVerticalLine ((int) cell.getX(), cell.getY() + 6.0f, cell.getBottom() - 6.0f);
        }
        g.setColour (i == selected ? colour::white : i == hovered ? colour::strong : colour::soft);
        g.drawText (items[i], cell.toNearestInt(), juce::Justification::centred);
    }
}

// --- LanguageSwitch --------------------------------------------------------------

namespace
{
constexpr int languageCell = 42;
}

LanguageSwitch::LanguageSwitch()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    Language::get().addChangeListener (this);
}

LanguageSwitch::~LanguageSwitch()
{
    Language::get().removeChangeListener (this);
}

void LanguageSwitch::changeListenerCallback (juce::ChangeBroadcaster*)
{
    repaint();
}

int LanguageSwitch::getIdealWidth() const
{
    return languageCell * (int) languages().size();
}

int LanguageSwitch::indexAt (juce::Point<int> p) const
{
    const int index = (p.x - (getWidth() - getIdealWidth())) / languageCell;
    return index >= 0 && index < (int) languages().size() ? index : -1;
}

void LanguageSwitch::paint (juce::Graphics& g)
{
    const int left = getWidth() - getIdealWidth();
    g.setFont (headingFont (12.0f));
    g.setColour (colour::strong); // one colour for all languages
    for (int i = 0; i < (int) languages().size(); ++i)
    {
        const auto cell = juce::Rectangle<int> (left + i * languageCell, 0, languageCell, getHeight());
        g.drawText (languages()[(size_t) i].name, cell, juce::Justification::centred);
        if (i == Language::get().index())
            g.fillRect (cell.getCentreX() - 7, cell.getCentreY() + 9, 14, 1);
    }
}

void LanguageSwitch::mouseUp (const juce::MouseEvent& e)
{
    if (const int index = indexAt (e.getPosition()); index >= 0)
        Language::get().set (index);
}

// --- LevelMeter --------------------------------------------------------------------

namespace
{
constexpr float releaseDbPerSecond = 22.0f; // smooth fall
constexpr double holdSeconds = 1.6;
constexpr float holdFallDbPerSecond = 30.0f;
constexpr float scaleMarks[] { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f };
} // namespace

LevelMeter::LevelMeter() : vblank (this, [this] (double timestamp) { update (timestamp); })
{
    setRepaintsOnMouseActivity (false);
}

void LevelMeter::update (double timestamp)
{
    const float dt = lastTimestamp > 0.0 ? (float) juce::jlimit (0.0, 0.1, timestamp - lastTimestamp) : 0.0f;
    lastTimestamp = timestamp;

    bool changed = false;
    for (int ch = 0; ch < 2; ++ch)
    {
        auto& c = channels[ch];
        const float peak = takePeak ? takePeak (ch) : 0.0f;
        const float peakDb = juce::Decibels::gainToDecibels (peak, floorDb);
        const auto before = std::make_pair (c.db, c.holdDb);

        // Instant attack, steady release.
        c.db = peakDb >= c.db ? peakDb : juce::jmax (peakDb, c.db - releaseDbPerSecond * dt);

        if (peakDb >= c.holdDb)
        {
            c.holdDb = peakDb;
            c.holdUntil = timestamp + holdSeconds;
        }
        else if (timestamp > c.holdUntil)
        {
            c.holdDb = juce::jmax (c.db, c.holdDb - holdFallDbPerSecond * dt);
        }
        changed = changed || before != std::make_pair (c.db, c.holdDb);
    }

    if (takeClipped && takeClipped() && ! clipLit)
    {
        clipLit = true;
        changed = true;
    }
    if (changed)
        repaint();
}

void LevelMeter::showLevels (float leftDb, float rightDb, float holdLeftDb, float holdRightDb)
{
    channels[0].db = leftDb;
    channels[1].db = rightDb;
    channels[0].holdDb = holdLeftDb;
    channels[1].holdDb = holdRightDb;
    repaint();
}

juce::Rectangle<float> LevelMeter::clipArea() const
{
    return getLocalBounds().toFloat().removeFromTop (12.0f).withTrimmedLeft (30.0f);
}

float LevelMeter::yForDb (float db, juce::Rectangle<float> bars) const
{
    const float fraction = juce::jlimit (0.0f, 1.0f, (db - floorDb) / -floorDb);
    return bars.getBottom() - fraction * bars.getHeight();
}

void LevelMeter::mouseUp (const juce::MouseEvent& e)
{
    if (clipLit && clipArea().expanded (4.0f).contains (e.position))
    {
        clipLit = false;
        repaint();
    }
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    // Clip indicator: a small bar above the meter, lit (accent) until clicked.
    const auto clip = clipArea();
    g.setColour (clipLit ? colour::accent : colour::white.withAlpha (0.07f));
    g.fillRoundedRectangle (clip, 2.0f);

    bounds.removeFromTop (20.0f);
    bounds.removeFromBottom (6.0f); // room for the lowest scale mark
    auto scale = bounds.removeFromLeft (26.0f);
    bounds.removeFromLeft (4.0f);
    const auto bars = bounds;
    const float gap = 3.0f;
    const float barWidth = (bars.getWidth() - gap) * 0.5f;

    // Scale
    g.setFont (bodyFont (12.0f));
    for (const float mark : scaleMarks)
    {
        const float y = yForDb (mark, bars);
        g.setColour (colour::soft.withMultipliedAlpha (0.8f));
        g.drawText (juce::String ((int) std::abs (mark)), scale.withY (y - 7.0f).withHeight (14.0f).toNearestInt(),
                    juce::Justification::centredRight);
        g.setColour (colour::line);
        g.drawHorizontalLine ((int) y, bars.getX(), bars.getRight());
    }

    for (int ch = 0; ch < 2; ++ch)
    {
        const auto& c = channels[ch];
        const auto bar = juce::Rectangle<float> (bars.getX() + (float) ch * (barWidth + gap), bars.getY(), barWidth, bars.getHeight());
        g.setColour (colour::deep);
        g.fillRect (bar);

        // Level: white, slightly brighter in the top range.
        const float top = yForDb (c.db, bar);
        if (top < bar.getBottom())
        {
            const auto filled = bar.withTop (top);
            juce::ColourGradient gradient (colour::white.withAlpha (0.62f), 0.0f, bar.getBottom(),
                                           colour::white.withAlpha (0.92f), 0.0f, bar.getY(), false);
            g.setGradientFill (gradient);
            g.fillRect (filled);
        }

        // Peak hold line
        if (c.holdDb > floorDb + 0.5f)
        {
            g.setColour (c.holdDb >= -0.1f ? colour::accent : colour::white);
            g.fillRect (bar.getX(), yForDb (c.holdDb, bar) - 1.0f, bar.getWidth(), 2.0f);
        }
    }
}

// --- HelpButton ------------------------------------------------------------------

HelpButton::HelpButton (juce::String docsUrl) : juce::Button ("?"), url (std::move (docsUrl))
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void HelpButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto circle = getLocalBounds().toFloat().withSizeKeepingCentre (24.0f, 24.0f);
    // Same colour as the language switch.
    g.setColour (colour::strong.withMultipliedAlpha (down ? 0.7f : 1.0f));
    if (highlighted)
    {
        g.setColour (colour::white.withAlpha (0.08f));
        g.fillEllipse (circle);
        g.setColour (colour::strong);
    }
    g.drawEllipse (circle.reduced (0.75f), 1.5f);
    g.setFont (headingFont (12.0f).withExtraKerningFactor (0.0f));
    g.drawText ("?", circle.translated (0.5f, 0.0f), juce::Justification::centred);
}

void HelpButton::clicked()
{
    juce::URL (url).launchInDefaultBrowser();
}

// --- LogoLink ---------------------------------------------------------------------

LogoLink::LogoLink() : drawable (logo())
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    Language::get().addChangeListener (this);
}

LogoLink::~LogoLink()
{
    Language::get().removeChangeListener (this);
}

void LogoLink::paint (juce::Graphics& g)
{
    const float alpha = isMouseOver() ? 0.85f : 0.5f;
    auto bounds = getLocalBounds().toFloat();
    g.setColour (colour::white.withAlpha (alpha * 0.8f));
    g.setFont (bodyFont (12.0f));
    g.drawText (tr (Text::developedBy), bounds.removeFromTop (15.0f), juce::Justification::centred);
    bounds.removeFromTop (4.0f);
    if (drawable != nullptr)
        drawable->drawWithin (g, bounds, juce::RectanglePlacement::centred, alpha);
}

void LogoLink::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition()))
        juce::URL ("https://cylvester.com").launchInDefaultBrowser();
}
} // namespace ui
