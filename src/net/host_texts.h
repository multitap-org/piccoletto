#pragma once

// Words: why a connection or a pairing failed, as Str (the screens translate
// them; the network layer holds no language).
// (host_texts.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

Str hosts_refusal_text(NetClientRefusal refusal);
