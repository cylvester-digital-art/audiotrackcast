// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_core/juce_core.h>

// Checks the streaming code without a DAW, a phone or the internet (CI runs
// it on macOS and Windows). Prints one line per check; returns 0 if all pass.
// `only`: run one group (see the list in SelfTest.cpp), empty = all.
int selfTest (const juce::String& only);
