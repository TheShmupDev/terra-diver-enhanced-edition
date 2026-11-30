// In-game editor for the SDL input maps used by read_pads().
namespace controls {
struct Action {
    const char* key;
    const char* label;
    uint16_t bit;
};
static constexpr Action actions[] = {{"a", "A   Fire / lock-on", B_A},
                                     {"b", "B   Bomb", B_B},
                                     {"c", "C   Switch web", B_C},
#ifdef TERRA_STV
                                     {"z", "Autofire (hold)", B_Z},
#else
                                     {"l", "L   Autofire (hold)", B_L},
#endif
                                     {"start", "Start", B_START},
                                     {"up", "Move up", B_UP},
                                     {"down", "Move down", B_DOWN},
                                     {"left", "Move left", B_LEFT},
                                     {"right", "Move right", B_RIGHT},
#ifdef TERRA_STV
                                     {"x", "Insert coin", B_X},
#else
                                     {"x", "Saturn X", B_X},
#endif
                                     {"y", "Saturn Y", B_Y},
#ifdef TERRA_STV
                                     {"l", "Cabinet Test (P1)", B_L},
                                     {"r", "Cabinet Service (P1)", B_R}};
#else
                                     {"z", "Saturn Z", B_Z},
                                     {"r", "R   Autofire (hold)", B_R}};
#endif
static constexpr int count = int(std::size(actions));
enum class Mode { Browse, Listen, Swap, Reset };
static Mode mode;
static bool active, controller, confirm_change, trigger_ready[2];
static int selected_row, conflicting_action, proposed_binding;
static SDL_JoystickID last_pad, device;
static std::string notice;
static int stick_direction[kHostSlots][2];

// A deliberate tilt is one menu step. Small movements near the threshold
// cannot repeatedly change a setting while the player is holding the stick.
static bool stick_step(const SDL_GamepadAxisEvent& event, int& dx, int& dy) {
    if (event.axis != SDL_GAMEPAD_AXIS_LEFTX && event.axis != SDL_GAMEPAD_AXIS_LEFTY) return false;
    const int slot = g_slots.slot_of(event.which);
    if (slot < 0 || (active && mode == Mode::Listen)) return false;
    int& held = stick_direction[slot][event.axis == SDL_GAMEPAD_AXIS_LEFTY];
    if (std::abs(int(event.value)) < 8000) held = 0;
    const int direction = (event.value > 20000) - (event.value < -20000);
    if (!direction || held == direction) return false;
    held = direction;
    dx = event.axis == SDL_GAMEPAD_AXIS_LEFTX ? direction : 0;
    dy = event.axis == SDL_GAMEPAD_AXIS_LEFTY ? direction : 0;
    last_pad = event.which;
    return true;
}

static const OpenPad* selected() {
    if (auto* pad = open_pad(device)) return pad;
    return g_pads.empty() ? nullptr : &g_pads.front();
}

static void open() {
    active = true;
    mode = Mode::Browse;
    device = last_pad;
    controller = last_pad && open_pad(last_pad);
    if (auto* p = selected()) device = p->id;
    selected_row = 0;
    notice.clear();
}

#include "controls_bindings.inc"
#include "controls_navigation.inc"
#include "controls_view.inc"
} // namespace controls
