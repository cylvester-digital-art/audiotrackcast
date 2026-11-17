// SPDX-License-Identifier: AGPL-3.0-or-later
#ifdef _WIN32
 #include <winsock2.h>
 #include <ws2tcpip.h>
 #include <iphlpapi.h>
#else
 #include <arpa/inet.h>
 #include <ifaddrs.h>
 #include <net/if.h>
 #include <netinet/in.h>
 #include <sys/socket.h>
#endif

#include "NetworkAddresses.h"

#include <algorithm>

namespace audiotrackcast
{
namespace
{
juce::String formatIPv4 (const in_addr& address)
{
    const auto* b = reinterpret_cast<const unsigned char*> (&address);
    return juce::String (b[0]) + "." + juce::String (b[1]) + "." + juce::String (b[2]) + "." + juce::String (b[3]);
}

int rangeRank (const in_addr& address)
{
    const auto* b = reinterpret_cast<const unsigned char*> (&address);
    if (b[0] == 192 && b[1] == 168)
        return 0;
    if (b[0] == 10 || (b[0] == 172 && b[1] >= 16 && b[1] <= 31))
        return 1;
    if (b[0] == 169 && b[1] == 254)
        return 3; // link-local: direct cable or no DHCP
    return 4;     // public, carrier-grade NAT (often VPNs like Tailscale), …
}

bool looksVirtual (const juce::String& name)
{
    static const juce::StringArray prefixes { "utun", "ipsec", "ppp", "tun", "tap", "wg", "zt", "bridge",
                                              "vmnet", "vboxnet", "docker", "veth", "llw", "awdl", "anpi" };
    for (const auto& prefix : prefixes)
        if (name.startsWithIgnoreCase (prefix))
            return true;
    static const juce::StringArray words { "virtual", "vpn", "hyper-v", "vethernet", "vmware", "virtualbox",
                                           "tailscale", "wireguard", "zerotier", "loopback", "tunnel" };
    for (const auto& word : words)
        if (name.containsIgnoreCase (word))
            return true;
    return false;
}
} // namespace

std::vector<LanAddress> findLanAddresses()
{
    std::vector<LanAddress> result;

    auto add = [&result] (const in_addr& address, const juce::String& name, bool isVirtual) {
        const auto text = formatIPv4 (address);
        if (text.startsWith ("127.") || text == "0.0.0.0")
            return;
        for (const auto& existing : result)
            if (existing.address == text)
                return;
        result.push_back ({ text, name, rangeRank (address) + (isVirtual ? 10 : 0) });
    };

#ifdef _WIN32
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buffer;
    ULONG error = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 3 && error == ERROR_BUFFER_OVERFLOW; ++attempt)
    {
        buffer.resize (size);
        error = GetAdaptersAddresses (AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                      nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*> (buffer.data()), &size);
    }
    if (error != NO_ERROR)
        return result;

    for (auto* adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES*> (buffer.data()); adapter != nullptr; adapter = adapter->Next)
    {
        if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
            continue;

        const juce::String friendly (adapter->FriendlyName);
        const juce::String description (adapter->Description);
        const bool isVirtual = adapter->IfType == IF_TYPE_PPP || adapter->IfType == IF_TYPE_TUNNEL
                            || looksVirtual (friendly) || looksVirtual (description);

        for (auto* unicast = adapter->FirstUnicastAddress; unicast != nullptr; unicast = unicast->Next)
        {
            const auto* raw = unicast->Address.lpSockaddr;
            if (raw != nullptr && raw->sa_family == AF_INET)
                add (reinterpret_cast<const sockaddr_in*> (raw)->sin_addr, friendly, isVirtual);
        }
    }
#else
    ifaddrs* list = nullptr;
    if (getifaddrs (&list) != 0)
        return result;

    for (auto* entry = list; entry != nullptr; entry = entry->ifa_next)
    {
        if (entry->ifa_addr == nullptr || entry->ifa_addr->sa_family != AF_INET)
            continue;
        if ((entry->ifa_flags & IFF_UP) == 0 || (entry->ifa_flags & IFF_RUNNING) == 0 || (entry->ifa_flags & IFF_LOOPBACK) != 0)
            continue;

        const juce::String name (entry->ifa_name);
        const bool isVirtual = (entry->ifa_flags & IFF_POINTOPOINT) != 0 || looksVirtual (name);
        add (reinterpret_cast<const sockaddr_in*> (entry->ifa_addr)->sin_addr, name, isVirtual);
    }
    freeifaddrs (list);
#endif

    std::stable_sort (result.begin(), result.end(), [] (const LanAddress& a, const LanAddress& b) { return a.rank < b.rank; });
    return result;
}
} // namespace audiotrackcast
