#pragma once

namespace terra_session {
// The runtime flushes scores, states and recordings before returning this code
// to the process that launched the session.
enum class Action { Quit = 0, Restart = 80, SwitchEdition = 81, SwitchArcadeVariant = 82 };
inline Action action = Action::Quit;
inline int (*relaunch)(Action) = nullptr;
inline bool supervised_child = false;
inline bool can_restart() { return relaunch != nullptr || supervised_child; }
inline int exit_code() {
    return action != Action::Quit && relaunch ? relaunch(action) : int(action);
}
inline bool other_installed = false, other_enhanced = false;
}
