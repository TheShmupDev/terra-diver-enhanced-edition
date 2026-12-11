#include "../setup/launcher_layout.h"
#include <stdexcept>

int main() {
    using namespace setup::launcher_layout;
    auto require = [](bool ok) { if (!ok) throw std::runtime_error("launcher DPI layout"); };
    const auto desktop = fit(1.f, 1920, 1040);
    require(desktop.scale == 1 && desktop.width == 960 && desktop.height == 660);
    const auto downstairs = fit(3.f, 3840, 2040);
    require(downstairs.scale == 3 && downstairs.width == 2880 && downstairs.height == 1896);
    const auto standard_4k = fit(2.f, 3840, 2080);
    require(standard_4k.scale == 2 && standard_4k.width == 1920 && standard_4k.height == 1320);
    for (float dpi : {1.f, 1.5f, 2.f, 3.f}) {
        for (auto display : {Layout{dpi, 1920, 1040, 0, 0}, Layout{dpi, 1280, 680, 0, 0}}) {
            const auto current = fit(display.scale, display.width, display.height);
            require(current.scale > 0 && current.scale <= dpi);
            require(current.minimum_width <= current.width && current.minimum_height <= current.height);
            require(current.width < display.width && current.height < display.height);
            require(current.width / current.scale + .01f >= min_width && current.height / current.scale + .01f >= min_height);
        }
    }
}
