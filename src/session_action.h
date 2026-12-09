#pragma once
#include <string>
#include <string_view>

namespace terra_session {
// The runtime flushes scores, states and recordings before returning this code
// to the process that launched the session.
enum class Action { Quit = 0, Restart = 80, SwitchEdition = 81, SwitchArcadeVariant = 82, WatchReplay = 83 };
inline Action action = Action::Quit;
inline int (*relaunch)(Action) = nullptr;
inline bool supervised_child = false;
inline bool can_restart() { return relaunch != nullptr || supervised_child; }
inline void (*finish_session)() = nullptr;
inline int exit_code() {
    if (action == Action::Quit && finish_session) finish_session();
    return action != Action::Quit && relaunch ? relaunch(action) : int(action);
}
// The host can submit one validated replay payload, never a command or arbitrary path.
inline std::string (*prepare_watch)(std::string_view, bool, int, bool, int) = nullptr;
inline bool other_installed = false, other_enhanced = false;
}
