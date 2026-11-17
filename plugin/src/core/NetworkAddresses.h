// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <juce_core/juce_core.h>

#include <vector>

namespace audiotrackcast
{
// An IPv4 address of this computer that phones on the same network can reach.
struct LanAddress
{
    juce::String address;       // e.g. "192.168.1.20"
    juce::String interfaceName; // e.g. "en0" or "Wi-Fi"
    int rank = 0;               // lower is more likely the right one

    bool operator== (const LanAddress&) const = default;
};

// The computer's IPv4 addresses, best first: private home/office ranges
// before link-local and others; VPN and virtual adapters last. Loopback and
// interfaces that are down are left out.
std::vector<LanAddress> findLanAddresses();
} // namespace audiotrackcast
