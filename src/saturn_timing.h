#pragma once

namespace terra_timing {
// Older Saturn tapes recorded controller changes against the pre-v6 clock.
inline bool legacy_saturn_replay = false;

// STG_E also hosts the menus. Only the ending setup and page loop stream
// backdrops and draw text against the live beam.
inline bool ending_page(unsigned scene) {
    return !legacy_saturn_replay && (scene == 0x0501 || scene == 0x0502);
}

// The initials dispatcher waits for the display and polls both pads
// before handing control to the high-score table.
inline bool leaving_initials(unsigned scene) {
    return !legacy_saturn_replay && scene == 0x0c02;
}

inline bool rankings_page(unsigned scene) {
    return !legacy_saturn_replay && (scene == 0x0901 || scene == 0x0902);
}
}
