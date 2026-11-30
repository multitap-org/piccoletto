// Words: an address typed, why a connection or a pairing failed.

#include "host_texts.h"

bool hosts_parse_address(const char* text, NetAddress* address)
{
    char host[PAIR_HOST_TEXT];
    std::snprintf(host, sizeof(host), "%s", text);
    uint16_t port = NET_DEFAULT_PORT;
    char* colon = std::strrchr(host, ':');
    if (colon != nullptr)
    {
        *colon = '\0';
        long number = std::strtol(colon + 1, nullptr, 10);
        if (number <= 0 || number > 65535)
        {
            return false;
        }
        port = static_cast<uint16_t>(number);
    }
    return host[0] != '\0' && net_address_from_text(host, port, address);
}

const char* hosts_refusal_text(NetClientRefusal refusal)
{
    switch (refusal)
    {
    case NetClientRefusal::none:           return "";
    case NetClientRefusal::not_paired:     return "IT FORGOT THIS PHONE: PAIR AGAIN";
    case NetClientRefusal::pairing_closed: return "IT TAKES NO NEW DEVICES";
    case NetClientRefusal::wrong_code:     return "THE CODE WAS TYPED WRONG TOO OFTEN";
    case NetClientRefusal::refused:        return "IT SAID NO";
    case NetClientRefusal::unknown_host:   return "NOT THE DEVICE YOU PAIRED WITH";
    case NetClientRefusal::connection:     return "CAN'T REACH IT";
    // Across the internet (through the beacon).
    case NetClientRefusal::beacon_unreachable: return "NO ANSWER FROM THE INTERNET SERVER";
    case NetClientRefusal::host_offline:   return "IT ISN'T ONLINE";
    case NetClientRefusal::no_route:       return "COULDN'T CONNECT DIRECTLY TO THE HOST'S NETWORK";
    // Guest links.
    case NetClientRefusal::guest_full:     return "SESSION FULL: ALL SEATS ARE TAKEN";
    case NetClientRefusal::guest_link:     return "THIS SESSION ENDED, OR THE HOST MADE A NEW LINK";
    case NetClientRefusal::guest_kicked:   return "THE HOST REMOVED YOU FROM THIS SESSION";
    }
    return "";
}

const char* hosts_pair_failure_text(const Hosts* hosts)
{
    if (hosts->refusal_still_known)
    {
        return "REMOVE THIS PHONE ON IT FIRST";
    }
    return hosts_refusal_text(hosts->refusal);
}

const char* hosts_failure_text(const Hosts* hosts)
{
    if (hosts->guest_ended)
    {
        return "THE HOST ENDED THE STREAM";
    }
    return hosts_refusal_text(hosts->refusal);
}
