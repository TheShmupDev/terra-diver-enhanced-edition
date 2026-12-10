#include "../src/desktop/window_size.h"
#include <cstdlib>
static void check(bool ok) { if (!ok) std::abort(); }
int main() {
    using namespace terra_window_size;
    check(client_for(parse("legacy")) == Size{960,720});
    check(client_for(parse("", 5)) == Size{1600,1200});
    check(client_for(parse("10x")) == Size{3200,2400});
    check(client_for(parse("1x")) == Size{320,240});
    check(parse("custom:865x575") == Choice{0,{865,575}});
    check(encode(parse("custom:865x575")) == "custom:865x575");
    check(parse("custom") == Choice{});
    for (auto bad : {"0x","11x","custom:0x720","custom:-1x720","custom:720","custom:9999999999x720","junk"})
        check(parse(bad, 2) == Choice{2,{}});
    check(!fits(client_for({8,{}}), {1920,1080}) && fits({960,720},{1900,1020}));
    check(safe_fallback({624,432}) == Size{320,240});
    check(safe_fallback({304,172}) == Size{229,171});
    check(safe_fallback({}) == base_client);
}
