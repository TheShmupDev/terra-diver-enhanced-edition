// Seven-pixel sprites keep the menu symbols crisp at the game's native scale.
namespace pause_icons {
using Sprite = char[50];

static const Sprite& sprite(MenuId id) {
    static constexpr Sprite play    = ".#....." ".##...." ".####.." ".#####." ".####.." ".##...." ".#.....";
    static constexpr Sprite target  = "...#..." ".#####." ".#...#." "##.#.##" ".#...#." ".#####." "...#...";
    static constexpr Sprite slot    = ".#####." "#.....#" ".#####." "......." "#.....#" ".#####." ".......";
    static constexpr Sprite load    = "...#..." "..###.." ".#.#.#." "...#..." "......." "#.....#" "#######";
    static constexpr Sprite save    = "######." "##..#.#" "##..###" "#.....#" "#.###.#" "#.#.#.#" "#######";
    static constexpr Sprite history = "...###." "..#...#" "#.#.#.#" ".##.###" "..#...#" "......#" "...###.";
    static constexpr Sprite pad     = "......." ".#####." "#.....#" "###..##" "#.#.#.#" "#.###.#" "##...##";
    static constexpr Sprite sliders = ".#....." "#######" ".#....." ".....#." "#######" ".....#." ".......";
    static constexpr Sprite screen  = "#######" "#.....#" "#.....#" "#.....#" "#######" "...#..." ".#####.";
    static constexpr Sprite folder  = "......." "###...." "#..####" "#######" "#.....#" "#.....#" "#######";
    static constexpr Sprite podium  = "...#..." "..###.." "......." "##.##.." "##.##.." "##.##.#" "##.##.#";
    static constexpr Sprite restart = "..###.." ".#...#." "#.....#" "#......" "###...#" ".#...#." "..###..";
    static constexpr Sprite exit    = "####..." "#..#..." "#...#.." "#..####" "#...#.." "#..#..." "####...";
    static constexpr Sprite flag    = ".#....." ".#####." ".#..###" ".#####." ".#....." ".#....." ".#.....";
    static constexpr Sprite ship    = "...#..." "..###.." "..###.." "#.###.#" "#######" "##.#.##" "#.....#";
    static constexpr Sprite arrow   = "......." "...#..." "....#.." "#######" "....#.." "...#..." ".......";
    static constexpr Sprite chart   = "......#" "......#" "....#.#" "....#.#" "..#.#.#" "..#.#.#" "#######";
    static constexpr Sprite bolt    = "...###." "..###.." ".###..." ".#####." "...##.." "..##..." ".#.....";
    static constexpr Sprite bomb    = "....#.#" ".....#." "..###.." ".#####." "##.####" ".#####." "..###..";
    static constexpr Sprite stop    = "#.....#" ".#...#." "..#.#.." "...#..." "..#.#.." ".#...#." "#.....#";
    static constexpr Sprite globe   = "..###.." ".#.#.#." "#..#..#" "#######" "#..#..#" ".#.#.#." "..###..";
    static constexpr Sprite note    = "..#####" "..#...#" "..#...#" "..#...#" ".##..##" "###.###" ".#...#.";
    static constexpr Sprite speaker = "....#.." "...##.#" ".####.#" ".####.#" ".####.#" "...##.#" "....#..";
    static constexpr Sprite filter  = "#######" "#.....#" "#######" "#.....#" "#######" "#.....#" "#######";
    static constexpr Sprite scale   = "###.###" "##...##" "#.#.#.#" "......." "#.#.#.#" "##...##" "###.###";
    static constexpr Sprite fast    = "#..#..." "##.##.." "######." "#######" "######." "##.##.." "#..#...";
    static constexpr Sprite star    = "...#..." "...#..." "#######" ".#####." "..###.." ".##.##." ".#...#.";
    switch (id) {
    case M_RESUME: case M_BEGIN_STAGE: return play;
    case M_LOCK_ON_POINTS:
    case M_ENEMY_BASE_POINTS: case M_ENEMY_AWARDED_POINTS: case M_PICKUP_POINTS: case M_BOSS_HEALTH: case M_ENEMY_HEALTH:
    case M_PRACTISE_SETUP: case M_SECTION: case M_RANK_LOCATION: case M_RANK_UNITS:
    case M_HITBOXES: case M_HITBOX_STYLE: return target;
    case M_SLOT: return slot;
    case M_LOAD_POINT: return load;
    case M_SAVE_POINT: return save;
    case M_LOAD_PREVIOUS: return history;
    case M_CONTROLS: return pad;
    case M_GAME_OPTIONS: return sliders;
    case M_VIDEO: case M_WINDOW_MODE: case M_WINDOW_SIZE: case M_WINDOW_SIZE_ROW: return screen;
    case M_SAVES: return folder;
    case M_SCORE_BOARD: return podium;
    case M_RESTART: case M_RETRY: case M_VSYNC: return restart;
    case M_QUIT: return exit;
    case M_STAGE: return flag;
    case M_SHIP: case M_LIVES: case M_OUBU: return ship;
    case M_AFTER_SECTION: return arrow;
    case M_START_RANK: case M_RANK: case M_HUD: case M_DIFFICULTY: case M_FPS_POSITION: return chart;
    case M_POWER: case M_REFLEX: case M_SATURN_BULLETS: return bolt;
    case M_BOMBS: case M_BOMB_STOCK: return bomb;
    case M_BONUS_STEP: case M_BONUS_CAP: case M_NEXT_EXTEND: return star;
    case M_CANCEL_WAIT: return stop;
    case M_LANGUAGE: return globe;
    case M_MENU_MUSIC: case M_SATURN_MUSIC: case M_MUSIC_VOLUME: return note;
    case M_SOUND: case M_SOUND_BUFFER: case M_MASTER_VOLUME: case M_EFFECTS_VOLUME: case M_MENU_VOLUME: return speaker;
    case M_CRT: return filter;
    case M_RENDERER: case M_PICTURE_SCALE: case M_OUTPUT_RESOLUTION: case M_OUTPUT_MODE_ROW: return scale;
    case M_SCORING_FIXES: return bomb;
    case M_FAST_SATURN_LOADING: case M_EARLY_SPRITES: case M_PREVIEW_SPRITES: return fast;
    }
    return sliders;
}

static void draw(MenuId id, float x, float y, float size, SDL_FColor color) {
    const auto& pixels = sprite(id);
    SDL_SetRenderDrawColorFloat(g_ren, color.r, color.g, color.b, color.a);
    for (int row = 0; row < 7; ++row) {
        for (int col = 0; col < 7;) {
            if (pixels[row * 7 + col] != '#') { ++col; continue; }
            const int start = col++;
            while (col < 7 && pixels[row * 7 + col] == '#') ++col;
            const float left = std::round(x + size * start / 7);
            const float top = std::round(y + size * row / 7);
            SDL_FRect run{left, top, std::round(x + size * col / 7) - left,
                          std::round(y + size * (row + 1) / 7) - top};
            SDL_RenderFillRect(g_ren, &run);
        }
    }
}
}
