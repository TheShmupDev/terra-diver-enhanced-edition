static std::string short_binding(int value, bool pad) {
    if (!pad) return name_of(value,false,true);
    switch (value) {
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "LB/L1";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "RB/R1";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "L3";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "R3";
    case SDL_GAMEPAD_BUTTON_COUNT: return "LT/L2";
    case SDL_GAMEPAD_BUTTON_COUNT+1: return "RT/R2";
    case SDL_GAMEPAD_BUTTON_START: return "Start";
    default: return name_of(value,true,true);
    }
}

static const char* compact_action(int i) {
    if (i >= guest_count) {
        constexpr const char* labels[] = {"Save state","Load state","Previous slot","Next slot","Practise","Retry section"};
        static_assert(std::size(labels) == terra_shortcuts::Count);
        return labels[i-guest_count];
    }
    if (arcade_layout && actions[i].bit == B_Z) return "Hold autofire";
    if (keyboard_only(i)) return actions[i].bit == B_L ? "P1 Test" : "P1 Service";
    return action_label(i);
}

static void draw(const native_menu::Canvas& c) {
    using namespace native_menu;
    const Layout l;
    c.panel(l.panel);
    const auto* pad = selected();
    const bool capture = quick.active() || mode == Mode::Listen;
    const auto* input = open_pad(last_pad);
    const auto ok = key(input,SDL_GAMEPAD_BUTTON_SOUTH,"Enter");
    const auto back_key = key(input,SDL_GAMEPAD_BUTTON_EAST,"Esc");
    c.button(l.back_button(),capture ? "Cancel" : "Back",selected_row == back_row);
    if (quick.active()) {
        c.text({38,51,210,20},"QUICK SETUP",Gold,Left,2);
        c.fill(38,74,276,1,blue[5]);
        c.text({38,79,276,12},"Step "+std::to_string(quick.step+1)+" of "+std::to_string(quick.count),Dim,Centre);
        c.text({38,95,276,20},quick.steps[quick.step].name,Gold,Centre,2);
        c.text({38,118,276,12},!quick.step ? "Press a key or a pad button" :
            quick.gamepad ? "Use the same controller" : "Press a key",Ice,Centre);
        c.lines({38,134,276,20},notice,Gold,Centre);
        c.text({38,157,276,12},input ? "Back / Select cancels" : "Esc cancels",Dim,Centre);
        return;
    }
    c.text({28,9,134,20},"CONTROLS",Gold,Left,2);
    c.button(l.quick_button(),"Quick setup",selected_row == quick_row);
    c.text({30,31,108,14},"Action",Dim);
    c.text({144,31,88,14},"Keyboard",Dim,Centre);
    const auto device_name = pad ? "Pad "+std::to_string(g_slots.slot_of(pad->id)+1) : "No pad";
    if (g_pads.size()>1) c.button(l.device_button(),"< "+device_name+" >",selected_row == -1);
    else c.text(l.device_button(),device_name,Dim,Centre);
    std::string hint = notice;
    if (hint.empty() && selected_row == -1 && pad) {
        const auto* name = SDL_GetGamepadName(pad->pad);
        hint = name ? name : device_name;
    }
    for (int i=l.page*l.per_page; i<std::min(count,(l.page+1)*l.per_page); ++i) {
        c.text(l.row(i,30,111),compact_action(i),i==selected_row ? Gold : Ice);
        for (bool gamepad : {false,true}) {
            const auto box = l.cell(i,gamepad);
            if (gamepad && (!pad || keyboard_only(i))) {
                c.text(box,keyboard_only(i) ? "Keys only" : "-",Dim,Centre);
                continue;
            }
            const bool focused = selected_row==i && controller==gamepad;
            const auto list = bindings(i,gamepad);
            std::string value;
            for (int code : list) {
                if (!value.empty()) value += "/";
                value += short_binding(code,gamepad);
            }
            if (value.empty()) value = "-";
            if (focused && mode == Mode::Listen) {
                value = gamepad ? "Press pad" : "Press key";
                if (hint.empty()) hint = std::string("Assign ")+action_label(i)+(gamepad ? ". Back cancels." : ". Esc cancels.");
            } else if (focused && hint.empty() && span(value)>box.w) hint = binding_list(list,gamepad,true);
            c.button(box,value,focused);
        }
    }
    c.button(l.page_button(false),"<");
    c.button(l.page_button(true),">");
    c.text({56,171,52,14},std::to_string(l.page+1)+"/"+std::to_string(l.pages),Ice,Centre);
    c.button(l.reset(false),"Reset keys",selected_row==count && !controller);
    if (pad) c.button(l.reset(true),"Reset pad",selected_row==count && controller);
    if (hint.empty()) hint = ok+" Select   "+(input ? "LB/RB" : "PgUp/Dn")+" Page   "+back_key+" Back";
    c.lines({28,191,296,21},hint,Dim);
    if (mode != Mode::Reset) return;
    c.fill(20,6,312,212,blue[1],184);
    c.panel({52,69,248,86});
    c.text({60,78,232,16},controller ? "Reset this pad?" : "Reset keyboard?",Gold,Centre);
    c.text({60,100,232,14},"Restore original bindings?",Ice,Centre);
    c.button(l.confirm(false),"Cancel",!confirm_change);
    c.button(l.confirm(true),"Reset",confirm_change);
}
