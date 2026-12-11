#pragma once

namespace terra_timing {
// A tape records pad changes by field. Each generation must play with
// the same CPU, display and drive timing it was recorded with.
enum class SaturnClock : unsigned char { Legacy = 5, V6 = 6, Disc = 7 };
inline SaturnClock saturn_clock = SaturnClock::Disc;
inline bool disc_timing() { return saturn_clock == SaturnClock::Disc; }
inline bool legacy_saturn_replay() { return saturn_clock == SaturnClock::Legacy; }

// STG_E also hosts the menus. Only the ending setup and page loop stream
// backdrops and draw text against the live beam.
inline bool ending_page(unsigned scene) {
    return disc_timing() && (scene == 0x0501 || scene == 0x0502);
}

// The initials dispatcher waits for the display and polls both pads
// before handing control to the high-score table.
inline bool leaving_initials(unsigned scene) {
    return disc_timing() && scene == 0x0c02;
}

inline bool rankings_page(unsigned scene) {
    return disc_timing() && (scene == 0x0901 || scene == 0x0902);
}
}
