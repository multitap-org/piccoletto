// Words: why a connection or a pairing failed. The same as piccolo's for the
// same case (Andrés, 2026-11-30: n5, n7, u21); those piccolo has no case for
// (a plain no, the guest link's) are piccoletto's. Named by Str: the app
// shows them in its language (piccoletto_text), the log in English.

#include "host_texts.h"

Str hosts_refusal_text(NetClientRefusal refusal)
{
    switch (refusal)
    {
    case NetClientRefusal::none:           return HOSTS_NO_TEXT;
    case NetClientRefusal::not_paired:     return Str::refusal_not_paired;
    case NetClientRefusal::pairing_closed: return Str::refusal_pairing_closed;
    case NetClientRefusal::wrong_code:     return Str::pair_too_many;
    case NetClientRefusal::refused:        return Str::refusal_refused;
    case NetClientRefusal::unknown_host:   return Str::refusal_unknown_host;
    case NetClientRefusal::connection:     return Str::refusal_connection;
    // Across the internet (through the beacon).
    case NetClientRefusal::beacon_unreachable: return Str::refusal_beacon_unreachable;
    case NetClientRefusal::host_offline:   return Str::refusal_host_offline;
    case NetClientRefusal::no_route:       return Str::refusal_no_route;
    // Guest links.
    case NetClientRefusal::guest_full:     return Str::refusal_guest_full;
    case NetClientRefusal::guest_link:     return Str::refusal_guest_link;
    case NetClientRefusal::guest_kicked:   return Str::refusal_guest_kicked;
    }
    return HOSTS_NO_TEXT;
}

Str hosts_pair_failure_text(const Hosts* hosts)
{
    if (hosts->pair.still_known)
    {
        return Str::pair_remove_first;
    }
    return hosts_refusal_text(hosts->link.refusal);
}

Str hosts_failure_text(const Hosts* hosts)
{
    if (hosts->guest.ended)
    {
        return Str::guest_host_ended;
    }
    return hosts_refusal_text(hosts->link.refusal);
}

const char* hosts_text_english(Str text)
{
    if (text == HOSTS_NO_TEXT)
    {
        return "";
    }
    return piccoletto_strings_table()[static_cast<uint32_t>(text)].english;
}
