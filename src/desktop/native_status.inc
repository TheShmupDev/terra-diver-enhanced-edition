// Render status cards on the presentation copy of the current game frame.
// Only blocking progress and the pause menu dim the playfield.
namespace native_menu {
static void status(const Canvas& c, std::string_view title, std::string_view detail = {}) {
    const auto wrap = [](std::string_view value) {
        return score_notice::wrap_lines(ascii(value), 208, [](std::string_view ch) {
            return float(score_notice::advance(ch.front()));
        });
    };
    const auto headline = wrap(title);
    const auto body = wrap(detail);
    int w = 96;
    for (const auto* lines : {&headline,&body})
        for (const auto& line : *lines) w = std::max(w,span(line)+16);
    const int h = std::min(184,10+int(headline.size())*11+int(body.size())*10+(body.empty() ? 0 : 3));
    // Anchor to the active edge even in 320-dot modes. Leave the credit line clear.
    const float x = float(width-8-w+std::min(0,c.grid.ox/c.grid.sx)), y = float(height-20-h);
    c.panel({x,y,float(w),float(h)});
    float top = y+5;
    for (const auto& line : headline) {
        if (top+11 > y+h) return;
        c.text({x+8,top,float(w-16),11},line,Gold);
        top += 11;
    }
    top += 3;
    for (const auto& line : body) {
        if (top+10 > y+h) break;
        c.text({x+8,top,float(w-16),10},line);
        top += 10;
    }
}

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
        status(canvas(),"SAVING GAME...");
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
    } else if (Clock::now() < show_slot_until) {
        status(canvas(),"SAVE SLOT "+std::to_string(current_slot()),slot_filled ? slot_hint(slot_description) : "Empty");
        return;
    }
    const auto now = Clock::now();
    if (!g_notices.empty() && g_notice_until != Clock::time_point{} && now >= g_notice_until) {
        g_notices.pop_front();
        g_notice_until = {};
    }
    if (g_notices.empty()) {
        if (!g_menu_open) {
            const auto card = online_card();
            if (!card.text.empty()) status(canvas(),"ONLINE",card.text);
        }
        return;
    }
    auto& n = g_notices.front();
    // Keep gameplay messages clear of the pause controls. A failed menu
    // action still needs to explain itself before the player resumes.
    if (g_menu_open && !n.in_menu) return;
    if (!g_menu_open) n.in_menu = false;
    if (n.score_icon) {
        if (!hud_text::original_font()) return;
        terra_scores::draw_score(raster,w,h,*n.score_icon,n.text);
    } else status(canvas(),n.title,n.text);
    if (g_notice_until == Clock::time_point{}) {
        const int seconds = n.score_icon ? score_notice::display_seconds(*n.score_icon) : 4;
        g_notice_until = now + std::chrono::seconds(seconds);
    }
}
} // namespace native_menu
