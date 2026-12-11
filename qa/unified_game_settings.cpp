#include "audio_buffer.h"
#include "desktop/input_delay.h"
#include "desktop/rank_location.h"
#include "gameplay_speed.h"
#include "oubu_setting.h"
#include "scoring_fixes.h"
#include "settings.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <string>

using terra_rank::Display;

static void check(const std::string& profile, Display display, terra_rank::Location location, bool lag, bool no_slowdown, bool oubu = false) {
    Settings settings;
    std::vector<std::string> problems;
    settings.read(profile, problems);
    assert(problems.empty());
    assert(terra_rank::display_from_setting(settings.get("display", "rank_hud")) == display);
    assert(terra_rank::from_setting(settings.get("display", "rank_hud_location")) == location);
    assert(terra_input_delay::from_settings(settings.get("display", terra_input_delay::key),
                                           settings.get("display", "early_sprites"),
                                           settings.get("display", "arcade_early_sprites")) == lag);
    assert(terra_speed_setting::from_settings(settings.get("game", terra_speed_setting::key),
                                             settings.get("game", "no_slowdown"),
                                             settings.get("game", "enhanced_no_slowdown")) == no_slowdown);
    assert(terra_oubu::from_settings(settings.get("game", terra_oubu::key), settings.get("game", "saturn_oubu"),
                                    settings.get("game", "arcade_oubu"), settings.get("game", "enhanced_oubu")) == oubu);
}

int main(int argc, char** argv) {
    // Optional cross-component check: use the actual profile produced by
    // terra_check_launcher_ui, not a second copy of its preferences writer.
    if (argc == 2) {
        Settings launched;
        std::vector<std::string> warnings;
        bool found = false;
        launched.read(settings_load(argv[1], found), warnings);
        assert(found);
        assert(launched.flag("display", "hitboxes") && launched.flag("display", "next_extend"));
        assert(launched.get("display", "hitboxes_style") == "filled");
        assert(launched.get("display", "rank_units") == "absolute");
        assert(launched.get("display", "crt_filter") == "royale");
        assert(launched.flag("game", "scoring_fixes"));
        assert(launched.get("game", "arcade_difficulty") == "7");
        assert(launched.get("game", "saturn_difficulty") == "5");
    }

    {
        using namespace terra_audio;
        static_assert(std::size(buffers) == 2 && buffer_index("low") == buffer_index("normal"));
        static_assert(buffers[buffer_index("normal")].frames() == 2205);
        static_assert(buffers[buffer_index("high")].frames() == 4410);
        static_assert(buffer_index("") == 0 && buffer_index("invalid") == 0);
        for (const auto& preset : buffers) {
            Settings settings;
            std::vector<std::string> warnings;
            assert(settings.get("audio", buffer_key) == "normal");
            settings.read(std::string("[audio]\nbuffering = ") + preset.value + "\n", warnings);
            assert(warnings.empty() && settings.get("audio", buffer_key) == preset.value);
            assert(preset.refill_below_ms < preset.refill_to_ms && preset.refill_to_ms < preset.startup_ms);
        }
        Settings invalid;
        std::vector<std::string> warnings;
        invalid.read("[audio]\nbuffering = huge\n", warnings);
        assert(warnings.size() == 1 && invalid.get("audio", buffer_key) == "normal");
    }
    using terra_input_delay::combined_on;
    static_assert(combined_on(true, true));
    static_assert(!combined_on(false, true));
    static_assert(!combined_on(true, false));
    static_assert(!combined_on(false, false));
    static_assert(std::string_view(terra_oubu::heading).find("\xC5\x8C") != std::string_view::npos);
    static_assert(std::string_view(terra_oubu::launcher_label).find("\xC5\x8C") != std::string_view::npos);
    check("", Display::Both, terra_rank::BottomLeft, true, true);
    check("[game]\nno_slowdown = false\n", Display::Both, terra_rank::BottomLeft, true, false);
    check("[display]\nrank_hud = off\nrank_hud_location = top-center\nearly_sprites = false\n"
          "[game]\nenhanced_no_slowdown = true\n",
          Display::Off, terra_rank::TopCenter, false, true);
    check("[display]\nrank_hud = number\nrank_hud_location = bottom-right\narcade_early_sprites = false\n"
          "[game]\nno_slowdown = true\nenhanced_no_slowdown = false\n",
          Display::Number, terra_rank::BottomRight, false, false);
    check("[display]\nrank_hud = graph\nearly_sprites = false\nreduce_input_delay = true\n"
          "[game]\nno_slowdown = false\nprevent_arcade_slowdown = true\n",
          Display::Graph, terra_rank::BottomLeft, true, true);
    check("[display]\nreduce_input_delay = false\n[game]\nenhanced_no_slowdown = true\nprevent_arcade_slowdown = false\n",
          Display::Both, terra_rank::BottomLeft, false, false);

    check("[game]\nenhanced_oubu = true\n", Display::Both, terra_rank::BottomLeft, true, true, true);
    check("[game]\nenhanced_oubu = true\narcade_oubu = false\n", Display::Both, terra_rank::BottomLeft, true, true);
    check("[game]\nenable_oubu = true\nsaturn_oubu = false\n", Display::Both, terra_rank::BottomLeft, true, true, true);

    static_assert(!terra_scoring::from_settings("", "", "", "").fixed);
    static_assert(!terra_scoring::from_settings("auto", "true", "true", "true").fixed);
    static_assert(!terra_scoring::from_settings("auto", "false", "true", "true").fixed);
    static_assert(terra_scoring::from_settings("", "false", "", "").legacy_partial);
    static_assert(!terra_scoring::from_settings("", "false", "false", "false").legacy_partial);
    static_assert(terra_scoring::from_settings("true", "false", "false", "false").fixed);
    static_assert(!terra_scoring::from_settings("false", "true", "true", "true").fixed);
    {
        Settings untouched;
        std::vector<std::string> warnings;
        const std::string auto_profile = "[game]\nscoring_fixes = auto\nenhanced_bonus_step = true\n"
                                         "enhanced_bonus_cap = true\nenhanced_bomb_stock = true\n";
        untouched.read(auto_profile, warnings);
        assert(warnings.empty() && !terra_scoring::configured(untouched).fixed);
        untouched.set("display", "rank_units", "percentage");
        const auto save = untouched.write_over(auto_profile);
        assert(save.find(auto_profile) != std::string::npos);
        assert(save.find("scoring_fixes = false") == std::string::npos);
    }
    {
        Settings old_scoring;
        std::vector<std::string> warnings;
        const std::string source = "[game]\nenhanced_bonus_step = false\nenhanced_bonus_cap = true\n";
        old_scoring.read(source, warnings);
        assert(warnings.empty() && terra_scoring::configured(old_scoring).legacy_partial);
        old_scoring.set("display", "rank_units", "absolute");
        const auto unrelated = old_scoring.write_over(source);
        assert(unrelated.find("scoring_fixes") == std::string::npos);
        assert(unrelated.find("enhanced_bonus_step = false") != std::string::npos);
        old_scoring.set("game", terra_scoring::key, "true");
        auto chosen = old_scoring.write_over(source);
        assert(chosen.find("scoring_fixes = true") != std::string::npos);
        Settings readback;
        readback.read(chosen, warnings);
        assert(warnings.empty() && terra_scoring::configured(readback).fixed &&
               !terra_scoring::configured(readback).legacy_partial);
    }

    // Saving only the shared choices must be recognised by a clean parser.
    const std::string old = "[display]\nrank_hud = off\nrank_hud_location = bottom-right\nearly_sprites = false\n"
                            "[game]\nno_slowdown = false\n";
    Settings settings;
    std::vector<std::string> problems;
    settings.read(old, problems);
    settings.set("display", terra_input_delay::key, "true");
    settings.set("game", terra_speed_setting::key, "true");
    settings.set("game", terra_oubu::key, "true");
    check(settings.write_over(old), Display::Off, terra_rank::BottomRight, true, true, true);
    Settings points;
    std::vector<std::string> point_problems;
    assert(!points.flag("display","show_enemy_base_points") && !points.flag("display","show_enemy_awarded_points") && !points.flag("display","show_pickup_points"));
    points.read("[display]\nshow_enemy_awarded_points = true\n", point_problems);
    assert(point_problems.empty() && !points.flag("display","show_enemy_base_points") && points.flag("display","show_enemy_awarded_points"));
    points.read("[display]\nshow_enemy_base_points = true\nshow_enemy_awarded_points = false\n", point_problems);
    assert(point_problems.empty() && points.flag("display","show_enemy_base_points") && !points.flag("display","show_enemy_awarded_points"));
    points.read("[display]\nshow_pickup_points = true\n", point_problems);
    assert(point_problems.empty() && points.flag("display","show_enemy_base_points") &&
           !points.flag("display","show_enemy_awarded_points") && points.flag("display","show_pickup_points"));
    assert(!points.flag("display","show_boss_health"));
    assert(!points.flag("display","show_enemy_health"));
    points.set("display", "show_enemy_health", "true");
    assert(!points.flag("display","show_boss_health"));
    points.set("display", "show_boss_health", "true");
    Settings restored;
    restored.read(points.write_over(""), point_problems);
    assert(point_problems.empty() && restored.flag("display","show_boss_health"));
    assert(restored.flag("display","show_enemy_health"));
    using terra_rank::Units;
    assert(settings.get("display", terra_rank::units_key) == "absolute");
    static_assert(terra_rank::units_from_setting("") == Units::Absolute);
    static_assert(terra_rank::units_from_setting("obsolete") == Units::Absolute);
    static_assert(terra_rank::units_from_setting("absolute") == Units::Absolute);
    static_assert(terra_rank::units_from_setting("percentage") == Units::Percentage);
    static_assert(terra_rank::displayed_rank(0, Units::Percentage) == 0);
    static_assert(terra_rank::displayed_rank(127, Units::Percentage) == 50);
    static_assert(terra_rank::displayed_rank(128, Units::Percentage) == 50);
    static_assert(terra_rank::displayed_rank(255, Units::Percentage) == 100);
    static_assert(terra_rank::displayed_rank(255, Units::Absolute) == 255);
    for (unsigned raw = 0; raw <= 255; ++raw) {
        assert(terra_rank::displayed_rank(raw, Units::Absolute) == raw);
        const unsigned scaled = terra_rank::displayed_rank(raw, Units::Percentage);
        const int difference = int(raw * 100) - int(scaled * 255);
        assert(difference < 128 && difference > -128);
    }
    settings.set("display", terra_rank::units_key, "absolute");
    const auto updated = settings.write_over(old);
    Settings reopened;
    problems.clear();
    reopened.read(updated, problems);
    assert(problems.empty());
    assert(terra_rank::units_from_setting(reopened.get("display", terra_rank::units_key)) == Units::Absolute);
    assert(reopened.get("display", "rank_hud") == "off");
    reopened.read("[display]\nrank_units = percentage\n", problems);
    assert(terra_rank::units_from_setting(reopened.get("display", terra_rank::units_key)) == Units::Percentage);
    assert(reopened.get("display", "rank_hud_location") == "bottom-right");
    assert(reopened.get("game", terra_speed_setting::key) == "true");
}
