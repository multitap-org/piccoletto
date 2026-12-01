// Words: why a connection or a pairing failed.

#include "host_texts.h"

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
    if (hosts->pair.still_known)
    {
        return "REMOVE THIS PHONE ON IT FIRST";
    }
    return hosts_refusal_text(hosts->link.refusal);
}

const char* hosts_failure_text(const Hosts* hosts)
{
    if (hosts->guest.ended)
    {
        return "THE HOST ENDED THE STREAM";
    }
    return hosts_refusal_text(hosts->link.refusal);
}
