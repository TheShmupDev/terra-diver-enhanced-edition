// Compatibility for arcade C++ generated before the Sega-only editions.
#pragma once
namespace stv_rank {
inline constexpr bool enabled = false;
inline constexpr unsigned base(unsigned, unsigned, unsigned) { return 0; }
inline constexpr unsigned increase(unsigned) { return 0; }
}
