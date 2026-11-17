// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_core/juce_core.h>

#include <initializer_list>
#include <string>
#include <utility>

// Small helpers for the JSON messages exchanged with relay and phones.
namespace audiotrackcast::json
{
inline juce::var object (std::initializer_list<std::pair<const char*, juce::var>> properties)
{
    auto* result = new juce::DynamicObject();
    for (const auto& [name, value] : properties)
        result->setProperty (name, value);
    return juce::var (result);
}

inline std::string toString (const juce::var& value)
{
    return juce::JSON::toString (value, true).toStdString();
}

inline juce::String fromUtf8 (const std::string& text)
{
    return juce::String::fromUTF8 (text.data(), (int) text.size());
}

inline juce::var parse (const std::string& text)
{
    return juce::JSON::parse (fromUtf8 (text));
}
} // namespace audiotrackcast::json
