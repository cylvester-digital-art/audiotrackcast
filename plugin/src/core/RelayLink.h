// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "Broadcaster.h"
#include "PeerHub.h"

#include <memory>

namespace audiotrackcast
{
// Internet mode: the signaling connection to the relay. Reconnects with
// backoff, and brings listeners announced by the relay into the PeerHub.
// Audio never passes through the relay, so phones that are connected keep
// playing while the relay is unreachable.
class RelayLink
{
public:
    explicit RelayLink (std::shared_ptr<PeerHub> hub);
    ~RelayLink();

    // Connects (or reconnects) to the relay at the given publish URL.
    void start (const juce::String& publishSocketUrl, int bitrate);
    void stop();

    Broadcaster::State getState (juce::String& message) const;

private:
    struct Impl;
    std::shared_ptr<Impl> impl;

    JUCE_DECLARE_NON_COPYABLE (RelayLink)
};
} // namespace audiotrackcast
