// All rectangles are native pixels. The same rectangles drive mouse and touch.
std::string native_menu::key(const OpenPad* pad, SDL_GamepadButton b, const char* keyboard) {
    if (!pad) return keyboard;
    const std::string name = controls::face_name(pad,b);
    if (name == "Bottom face") return "A";
    if (name == "Right face") return "B";
    if (name == "Left face") return "X";
    if (name == "Top face") return "Y";
    if (name == "Triangle") return "Tri";
    return name;
}

static float menu_hint_height() {
    if (!settings_page && !practise_screen) return 10.f;
    return settings_page == M_SOUND ? 30.f : 20.f;
}

static MenuLayout native_layout(const std::vector<std::pair<MenuId,Control>>& items) {
    MenuLayout l{};
    const bool root = !settings_page && !practise_screen;
    const int count = int(items.size());
    const bool hud = settings_page == M_HUD;
    const int pitch = hud ? 10 : root || count >= 11 ? 12 : count >= 9 ? 14 : 16;
    const int visible = std::min(count, hud ? 14 : root ? 13 : 12);
    if (root) {
        pause_first_visible = std::clamp(pause_first_visible, 0, count-visible);
        const int focus = std::clamp(g_menu_at, 0, std::max(0,count-1));
        if (focus < pause_first_visible) pause_first_visible = focus;
        if (focus >= pause_first_visible + visible) pause_first_visible = focus - visible + 1;
        l.first = pause_first_visible;
    }
    l.end = l.first + visible;
    const float w = root ? 256 : 304;
    const float h = 28 + visible*pitch + menu_hint_height() + 16;
    const float x = (native_menu::width-w)/2, y = (native_menu::height-h)/2;
    l.panel = {x,y,w,h};
    if (!root) l.back_button = {x+w-56,y+6,48,14};
    if (show_restart_to_apply())
        l.restart_button = {x+w-(root ? 8 : 60)-104,y+6,104,14};
    l.offset = l.first;
    l.total = count;
    if (settings_page == M_WINDOW_SIZE) {
        l.offset = window_size_first;
        l.total = terra_window_size::max_multiplier+1;
    } else if (settings_page == M_OUTPUT_RESOLUTION) {
        l.offset = output_first;
        l.total = output_count();
    }
    if (visible < l.total) {
        l.page_button = {root ? x+94 : l.back_button.x-53,y+6,48,14};
        l.page_target = l.offset+visible < l.total ? std::min(l.offset+visible*2,l.total)-1 : 0;
    }
    for (int i=0; i<count; ++i) {
        const auto [id,control] = items[i];
        SDL_FRect r{};
        if (i>=l.first && i<l.end) r = {x+7,y+27+(i-l.first)*pitch,w-14,float(pitch-1)};
        l.rows.push_back({id,control,r});
    }
    return l;
}

static SDL_FRect control_area(const MenuLayout&, const MenuRow& row) {
    const float w = row.control == Control::Number ? (large_range(row.id) ? 140 : 84) :
                    row.control == Control::Switch ? 48 : row.id == M_DIFFICULTY ? 64 :
                    row.id == M_AFTER_SECTION && !practise_screen ? 108 : 140;
    return {row.r.x+row.r.w-w-3,row.r.y,w,row.r.h};
}
