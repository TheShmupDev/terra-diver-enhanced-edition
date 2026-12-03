#pragma once

namespace saturn_loading {
inline bool enabled = false;
inline bool accelerating = false;

inline bool in_transition() {
#ifdef TERRA_STV
    return false;
#else
    if (!enabled || g_cfg.sync >= 0 || g_cfg.realtime) return false;
    // Rev A uses a separate state to load each screen before accepting input.
    switch (ld16(0x0608ffb8)) {
    case 0x0200: // Title
    case 0x0400: // Briefing
    case 0x0601: // Campaign stage assets
    case 0x0701: // Training stage assets
    case 0x0800: // Training menu
    case 0x0b00: // Pilot select
    case 0x1000: // Options
        return true;
    case 0x0203: {
        // Options starts its blocking overlay read while still on the title
        // carousel. The GFS manager holds the active request at offset 0xb4.
        const auto manager = ld32(0x060da038);
        return manager >= 0x06000000 && manager <= 0x060fff48 && ld32(manager + 0xb4) != 0;
    }
    default:
        return false;
    }
#endif
}
}
