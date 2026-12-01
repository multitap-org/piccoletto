// Words: why a connection or a pairing failed. The same as piccolo's for the
// same case (Andrés, 2026-11-30: n5, n7, u21); those piccolo has no case for
// (a plain no, the guest link's) are piccoletto's.

#include "host_texts.h"

const char* hosts_refusal_text(NetClientRefusal refusal)
{
    switch (refusal)
    {
    case NetClientRefusal::none:           return "";
    case NetClientRefusal::not_paired:     return "DEVICE UNPAIRED, PAIR AGAIN";
    case NetClientRefusal::pairing_closed: return "IT ISN'T PAIRING NOW: OPEN PAIRING ON IT FIRST.";
    case NetClientRefusal::wrong_code:     return "TOO MANY WRONG PAIRING ATTEMPTS";
    case NetClientRefusal::refused:        return "HOST REFUSED PAIRING REQUEST";
    case NetClientRefusal::unknown_host:   return "IT ISN'T THE PICCOLO WE PAIRED WITH.";
    case NetClientRefusal::connection:     return "COULDN'T CONNECT.";
    // Across the internet (through the beacon).
    case NetClientRefusal::beacon_unreachable: return "NO ANSWER FROM THE BEACON SERVER.";
    case NetClientRefusal::host_offline:   return "IT ISN'T ONLINE (INTERNET ON THERE?).";
    case NetClientRefusal::no_route:       return "THE NETWORKS DIDN'T LET US THROUGH.";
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
