// The pause board uses the same filters, network state and replay selection as
// the score-screen viewer. Keep its input and painting on the same pixel grid.
constexpr SDL_FRect board_back{266,11,58,15}, replay_back{49,150,104,16}, replay_watch{163,150,140,16};
static SDL_FRect board_filter(int i) { return {28.f+150*(i%2),32.f+13*(i/2),146,12}; }
static SDL_FRect board_row(int i) { return {26,85.f+11*i,300,11}; }

static void draw_pause_board(const native_menu::Canvas& c) {
    using namespace native_menu;
    auto& board = current_board();
    request(board);
    const auto* pad = open_pad(controls::last_pad);
    const auto select = key(pad,SDL_GAMEPAD_BUTTON_SOUTH,"Enter");
    c.panel({20,6,312,212});
    c.text({28,9,232,19},fixes_help ? "SCORING" : "LEADERBOARD",Gold,Left,2);
    c.button(board_back,"Back");
    if (fixes_help) {
        c.fill(28,31,296,1,blue[5]);
        c.text({36,44,280,14},"ORIGINAL",Gold);
        c.lines({36,61,280,24},"Keeps the game's original bomb bonuses and stock limit.");
        c.text({36,93,280,14},"FIXED",Gold);
        c.lines({36,110,280,42},"Restores skipped bonuses. Each bonus stops at 32,000 points. You can carry more than seven bombs.");
        if (edition != 2) c.lines({36,156,280,24},"Some older Arcade runs used only part of these fixes.",Dim);
        c.text({36,192,280,14},pad ? "L3  Return to scores" : "F1  Return to scores",Gold);
        return;
    }
    const auto filter = [&](int i, const std::string& label, const std::string& shortcut) {
        const auto box = board_filter(i);
        if (i == filter_focus) c.focus(box);
        else c.fill(box,blue[3]);
        const float space = span(shortcut)+5;
        c.text({box.x+4,box.y,box.w-space-6,box.h},label,i == filter_focus ? Gold : Ice);
        c.text({box.x,box.y,box.w-3,box.h},shortcut,Gold,Right);
    };
    const std::string level = !difficulty ? "Any level" : edition ? "Level "+std::to_string(difficulty) :
        difficulty == 1 ? "Saturn 1" : difficulty == 9 ? "Arcade 8" :
        "Lv A"+std::to_string(difficulty-1)+" / S"+std::to_string(difficulty);
    filter(0,edition_labels[edition],pad ? "LB" : "F3");
    filter(1,ship_labels[ship],pad ? "RB" : "F4");
    filter(2,std::string("Slowdown ")+timing_labels[timing],filter_focus < 0 ? "<>" : "");
    filter(3,level,key(pad,SDL_GAMEPAD_BUTTON_NORTH,"F5"));
    filter(4,fixes_labels[fixes],key(pad,SDL_GAMEPAD_BUTTON_WEST,"F6"));
    filter(5,"Scoring help",pad ? "L3" : "F1");
    c.text({29,72,24,12},"NO.",Dim);
    c.text({56,72,140,12},"PILOT",Dim);
    c.text({197,72,24,12},"STG",Dim,Centre);
    c.text({222,72,100,12},"SCORE",Dim,Right);
    if (board.rows.empty()) {
        c.lines({36,125,280,36},board.offline && !board.verified ?
            (edition ? "Scores unavailable." : "Scores unavailable. Try Arcade or Saturn.") :
            board.verified ? "No scores for these filters." : "Loading scores...",Ice,Centre);
    }
    if (cursor >= board.rows.size()) cursor = board.rows.empty() ? 0 : board.rows.size()-1;
    for (size_t i=0; i<board.rows.size() && i<10; ++i) {
        const auto& row = board.rows[i];
        const auto box = board_row(int(i));
        const bool focused = filter_focus < 0 && cursor == i;
        if (focused) c.focus(box);
        c.text({29,box.y,26,11},row.place,Gold);
        c.text({56,box.y,140,11},row.pilot,focused ? Gold : Ice);
        c.text({197,box.y,24,11},row.stage ? std::to_string(row.stage) : "-",Dim,Centre);
        c.text({217,box.y,105,11},row.value,Ice,Right);
    }
    c.fill(28,195,296,1,blue[5]);
    if (replay_status) c.lines({28,196,296,20},replay_status,Gold);
    else {
        if (filter_focus < 0 && !board.rows.empty()) {
            const auto& row = board.rows[cursor];
            std::string details = std::string(setup::board_edition_name(row.edition))+"  "+
                (row.ship ? ship_labels[row.ship] : "?")+"  Lv "+(row.level ? std::to_string(row.level) : "?")+
                (row.slowdown ? "  Slow on" : "  Slow off");
            if (row.scoring_mask > 0 && row.scoring_mask < 7) details += "  Mixed";
            c.text({28,196,296,10},details,Dim);
        } else c.text({28,196,296,10},"Choose a filter",Dim);
        const std::string action = filter_focus >= 0 || board.rows.empty() ? " Change filter" :
            unavailable(board.rows[cursor]) ? " Details" : " Replay";
        c.text({28,206,296,10},select+action,Gold);
        if (board.offline) c.text({28,206,296,10},"Offline",Dim,Right);
    }
    if (!selected) return;
    c.fill(20,6,312,212,blue[1],190);
    c.panel({32,49,288,126});
    c.text({40,56,272,18},"VIEW REPLAY?",Gold,Centre,2);
    c.text({40,78,272,12},selected->pilot+"  "+selected->value,Ice,Centre);
    c.text({44,95,264,11},"This ends your run.",Ice,Centre);
    c.text({44,106,264,11},"Unsaved progress will be lost.",Ice,Centre);
    c.lines({44,121,264,24},replay_loading ? "Loading replay..." : !replay_error.empty() ? replay_error :
            "Replays don't post scores.",replay_error.empty() ? Dim : Gold,Centre);
    c.button(replay_back,"Back");
    if (!replay_request.valid()) c.button(replay_watch,select+" Watch",true);
}
