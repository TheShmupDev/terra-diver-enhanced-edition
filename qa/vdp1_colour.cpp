#include "../src/vdp1_colour.h"

using namespace vdp1_colour;

static_assert(transparent_direct(0x3fff) && !transparent_direct(0x4000));
static_assert(end_direct(0x4000) && end_direct(0x7fff) && !end_direct(0x8000));
static_assert(!end_direct(0x3fff) && !transparent_direct(0xffff));
static_assert(composite(0x003f, 0x8000, 0) == 0x003f);
static_assert(composite(0x003f, 0xffff, 1) == 0xbdef);
static_assert(composite(0xffff, 0x0431, 1) == 0x0431);
static_assert(composite(0x003f, 0x8000, 2) == 0x000f);
static_assert(composite(0x001f, 0x801f, 3) == 0x001f);
static_assert(composite(0xffff, 0x1234, 3) == 0xffff);
static_assert(composite(0xffff, 0xffff, 5) == 0);
static_assert(composite(0x801f, 0xfc00, 7) == 0xbc0f);

int main() {}
