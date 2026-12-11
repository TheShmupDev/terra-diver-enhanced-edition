// Standalone startup-policy check; this does not certify driver or GPU output.
#include "../src/desktop/mac_crt_renderer.h"
#include <cassert>
int main() {
    const char* mac[]{"metal", "opengl", "gpu", "software"};
    auto driver = [&](int i) { return mac[i]; };
    for (auto mode : {terra_crt::Off, terra_crt::LottesLite, terra_crt::Lottes})
        assert(terra_mac_crt::preference(mode, nullptr, nullptr, 4, driver).empty());
    for (auto mode : {terra_crt::Royale, terra_crt::Pvm}) {
        assert(terra_mac_crt::preference(mode, nullptr, nullptr, 4, driver) == "opengl,metal,gpu,software");
        assert(terra_mac_crt::preference(mode, "", "1", 4, driver) == "opengl,metal,gpu,software");
        assert(terra_mac_crt::preference(mode, "metal", nullptr, 4, driver).empty());
        assert(terra_mac_crt::preference(mode, "metal,software", "1", 4, driver).empty());
        assert(terra_mac_crt::preference(mode, nullptr, "0", 4, driver).empty());
        assert(terra_mac_crt::preference(mode, nullptr, nullptr, 1, driver).empty());
    }
}
