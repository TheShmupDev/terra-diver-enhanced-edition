#include "../src/desktop/output_resolution.h"
#include <cstdlib>

static void check(bool ok) { if (!ok) std::abort(); }

int main() {
    using namespace terra_output;
    using namespace terra_picture;
    check(parse("") == Resolution::Native && parse("native") == Resolution::Native &&
          parse("1080P") == Resolution::Native && parse("720p") == Resolution::Native &&
          parse("1080p") == Resolution::Cap1080p);
    constexpr int outputs[][2] = {{3840,2160}, {2560,1440}, {3440,1440}, {1366,768}, {1920,1080},
                                 {1920,1200}, {3840,1080}, {2160,3840}, {1280,1024}};
    constexpr int sources[][2] = {{352,224}, {320,240}, {640,448}, {352,480}};
    for (const auto& out : outputs) {
        const auto [vw, vh] = canvas(out[0], out[1], Resolution::Cap1080p);
        check(vw <= 1920 && vh <= 1080 && vw <= out[0] && vh <= out[1]);
        for (const auto& src : sources) {
            for (int mode = 0; mode < mode_count; ++mode) for (const bool pal : {false, true}) {
                const auto picture_mode = Mode(mode);
                const auto n = picture(out[0], out[1], src[0], src[1], pal, picture_mode, Resolution::Native);
                const auto c = picture(out[0], out[1], src[0], src[1], pal, picture_mode, Resolution::Cap1080p);
                const auto [w, h] = size(out[0], out[1], src[0], src[1], pal, picture_mode);
                const auto [cw, ch] = size(vw, vh, src[0], src[1], pal, picture_mode);
                check(n.work_width == out[0] && n.work_height == out[1]);
                check(n.work == Rect{(out[0] - w) / 2, (out[1] - h) / 2, w, h} && n.display == n.work);
                check(c.work_width == vw && c.work_height == vh);
                check(c.work == Rect{(vw - cw) / 2, (vh - ch) / 2, cw, ch});
                check(c.display.x >= 0 && c.display.y >= 0 &&
                    c.display.x + c.display.w <= out[0] && c.display.y + c.display.h <= out[1]);
                if (out[0] <= 1920 && out[1] <= 1080) check(n.display == c.display && n.work == c.work);
                if (out[0] == 3840 && out[1] == 2160)
                    check(c.display == Rect{2*c.work.x, 2*c.work.y, 2*c.work.w, 2*c.work.h});
            }
        }
    }
    const auto fit = picture(3840, 2160, 352, 224, false, Fit, Resolution::Cap1080p);
    check(fit.work == Rect{240, 0, 1440, 1080} && fit.display == Rect{480, 0, 2880, 2160});
    const auto integer = picture(3840, 2160, 352, 224, false, Integer4x3, Resolution::Cap1080p);
    check(integer.work.h == 896 && integer.display.h == 1792);
    const auto crt240 = picture(3840, 2160, 352, 224, false, Fit, ModeSize{320, 240});
    check(crt240.work_width == 320 && crt240.work_height == 240);
    check(crt240.work == Rect{0, 0, 320, 240} && crt240.display == Rect{480, 0, 2880, 2160});
    const auto crt480 = picture(3840, 2160, 320, 240, false, Fit, ModeSize{640, 480});
    check(crt480.work == Rect{0, 0, 640, 480} && crt480.display == crt240.display);
    check(canvas(800, 600, ModeSize{1920, 1080}) == std::pair<int,int>{800, 450});
    check(parse_mode("1080p") == full_hd && parse_mode("320x240") == ModeSize{320,240});
    for (auto bad : {"", "native", "720p", "0x240", "-320x240", "320x", "320x240x1", "999999999999x240"})
        check(parse_mode(bad) == native_mode);
    check(distinct_modes({{640,480},{0,240},{320,240},{3840,2160},{640,480}}) ==
          std::vector<ModeSize>{{3840,2160},{640,480},{320,240}});
}
