// Render status cards on the presentation copy of the current game frame.
// Only blocking progress and the pause menu dim the playfield.
namespace native_menu {
static void progress(const Canvas& c, std::string_view label, float fraction, bool boss) {
    c.dim(boss ? 255 : 128);
    const int done = int(std::clamp(fraction,0.f,1.f)*100);
    c.panel({32,145,288,51});
    if (label == "Loading replay") label = "LOADING REPLAY";
    if (span(label) <= 224) c.text({41,150,224,20},label,Gold,Left,2);
    else c.lines({41,150,224,20},label,Gold);
    c.text({265,150,46,20},std::to_string(done)+"%",Ice,Right);
    c.fill(41,175,270,11,blue[3]);
    const int segments = int(std::clamp(fraction,0.f,1.f)*30);
    for (int i=0; i<30; ++i)
        c.fill(42+9*i,176,8,9,i<segments ? fire[2] : blue[5]);
}

static void draw_status(terra_native_overlay::Raster& raster, int w, int h) {
    const auto canvas = [&] { return Canvas(raster,w,h); };
    if (g_menu_open) {
        const auto c = canvas();
        c.dim();
        draw_menu(c);
    } else if (g_quitting) {
        return;
    } else if (practise::phase == practise::Phase::SeekingBoss) {
        progress(canvas(),"BOSS SETUP",practise::boss_progress(),true);
        return;
    } else if (practise::setting_up()) {
        const auto& o = practise::options;
        const auto c = canvas();
        c.dim(255);
        c.panel({40,92,272,40});
        c.text({44,96,264,18},"LOADING STAGE " + std::to_string(o.stage) + (o.boss ? " BOSS" : ""),Gold,Centre,2);
        c.text({44,116,264,12},o.repeat ? "Practise  /  Repeat" : "Practise  /  Continue",Ice,Centre);
        return;
    } else if (sat_resuming()) {
        static const auto from = sat_vblanks();
        const float done = g_cfg.resume > from ? float(sat_vblanks()-from)/float(g_cfg.resume-from) : 1.f;
        progress(canvas(),g_cfg.resume_label.empty() ? "RESUMING" : g_cfg.resume_label,done,false);
        return;
    }
    const auto now = Clock::now();
    if (!g_notices.empty() && g_notice_until != Clock::time_point{} && now >= g_notice_until) {
        g_notices.pop_front();
        g_notice_until = {};
    }
    if (g_menu_open || g_notices.empty() || !hud_text::original_font()) return;
    const auto& notice = g_notices.front();
    terra_scores::draw_score(raster,w,h,notice.icon,notice.text);
    if (g_notice_until == Clock::time_point{})
        g_notice_until = now + std::chrono::seconds(score_notice::display_seconds(notice.icon));
}
} // namespace native_menu
