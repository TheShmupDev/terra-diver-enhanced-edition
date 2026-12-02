// In-game editor for the SDL input maps used by read_pads().
#include "control_assignment.h"

static void menu_close();

namespace controls {
struct Action {
    const char* key;
    const char* label;
    uint16_t bit;
};
static constexpr Action actions[] = {{"a", "Fire / lock-on", B_A},
                                     {"b", "Bomb", B_B},
                                     {"c", "Switch web", B_C},
#ifdef TERRA_STV
                                     {"z", "Autofire (hold)", B_Z},
#else
                                     {"l", "Autofire (L)", B_L},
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
                                     {"r", "Autofire (R)", B_R}};
#endif
#ifdef TERRA_STV
static constexpr bool arcade_layout = true;
#else
static constexpr bool arcade_layout = false;
#endif
static constexpr int guest_count = int(std::size(actions));
static constexpr int count = guest_count + terra_shortcuts::Count;
static bool keyboard_only(int i) {
#ifdef TERRA_STV
    return i < guest_count && (actions[i].bit == B_L || actions[i].bit == B_R);
#else
    return false;
#endif
}
static const char* action_key(int i, bool pad) {
#ifdef TERRA_STV
    if (pad && i < guest_count && actions[i].bit == B_X) return "arcade_coin";
#endif
    return i < guest_count ? actions[i].key : terra_shortcuts::definitions[i - guest_count].key;
}
static const char* action_label(int i) {
    return i < guest_count ? actions[i].label : terra_shortcuts::definitions[i - guest_count].label;
}
enum class Mode { Browse, Listen, Swap, Reset };
static Mode mode;
static terra_controls::QuickSetup quick;
static bool active, controller, confirm_change, trigger_ready[2];
static int proposed_input, conflict_row;
static constexpr int quick_row = -2;
static int selected_row;
static constexpr int back_row = count + 1;
static SDL_JoystickID last_pad, device;
static std::string notice;
static int stick_direction[kHostSlots][2];

static const OpenPad* selected() {
    if (auto* pad = open_pad(device)) return pad;
    return g_pads.empty() ? nullptr : &g_pads.front();
}

// A deliberate tilt is one menu step. Small movements near the threshold
// cannot repeatedly change a setting while the player is holding the stick.
static bool stick_step(const SDL_GamepadAxisEvent& event, int& dx, int& dy) {
    if (event.axis != SDL_GAMEPAD_AXIS_LEFTX && event.axis != SDL_GAMEPAD_AXIS_LEFTY) return false;
    const int slot = g_slots.slot_of(event.which);
    if (slot < 0) return false;
    if (active) {
        const auto* pad = selected();
        if (!pad || pad->id != event.which) return false;
        device = pad->id;
    }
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

static void open() {
    active = true;
    mode = Mode::Browse;
    quick.cancel();
    device = last_pad;
    controller = last_pad && open_pad(last_pad);
    if (const auto* p = selected()) {
        device = p->id;
        for (int i = 0; i < 2; ++i)
            trigger_ready[i] = SDL_GetGamepadAxis(p->pad, i ? SDL_GAMEPAD_AXIS_RIGHT_TRIGGER : SDL_GAMEPAD_AXIS_LEFT_TRIGGER) < 8000;
    } else {
        trigger_ready[0] = trigger_ready[1] = true;
    }
    selected_row = quick_row;
    notice.clear();
}

#include "controls_bindings.inc"
#include "controls_navigation.inc"
#include "controls_view.inc"
} // namespace controls
