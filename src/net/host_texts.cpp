// Words: why a connection or a pairing failed. By multitap-net's keys
// (net_client_refusal_key, net_pair_flow.h's notices), the same keys piccolo
// uses (u20, u33), so the words can't drift; strings.txt has one entry per
// key. Named by Str: the app shows them in its language (piccoletto_text),
// the log in English.

#include "host_texts.h"

#include "net_pair_flow.h"

Str hosts_key_text(const char* key)
{
    // A plain walk of the table (a hundred keys): only when a notice or a
    // refusal is shown, never for every row of a list.
    const LocalizedString* table = piccoletto_strings_table();
    uint32_t count = static_cast<uint32_t>(Str::count);
    for (uint32_t i = 0; key != nullptr && key[0] != '\0' && i < count; i++)
    {
        if (std::strcmp(table[i].key, key) == 0)
        {
            return static_cast<Str>(i);
        }
    }
    return HOSTS_NO_TEXT;
}

Str hosts_refusal_text(NetClientRefusal refusal)
{
    return hosts_key_text(net_client_refusal_key(refusal));
}

Str hosts_pair_failure_text(const Hosts* hosts)
{
    if (hosts->pair.still_known)
    {
        return hosts_key_text(net_pair_notice_key(NetPairNotice::refused, NetClientRefusal::unknown_host));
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
