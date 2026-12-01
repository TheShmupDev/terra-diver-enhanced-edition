#pragma once

namespace terra_timing {
// Only the combat dispatcher uses this option. Device waits and vertical
// blanking still advance at the edition's normal rate.
inline bool no_slowdown = false;
}
