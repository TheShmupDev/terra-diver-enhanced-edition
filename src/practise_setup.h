#pragma once
#include "practise.h"
#include <sstream>
#include <string>

namespace practise {
// The launcher profile and the one-shot command line use the same complete setup.
inline std::string encode(const Options& o) {
    return std::to_string(o.stage) + " " + std::to_string(o.rank) + " " +
           std::to_string(o.power) + " " + std::to_string(o.bombs) + " " +
           std::to_string(o.lives) + (o.boss ? " boss " : " stage ") +
           (o.repeat ? "repeat " : "continue ") + std::to_string(o.ship);
}

inline bool decode(const std::string& text, Options& result) {
    std::istringstream input(text);
    Options o;
    std::string section, after, extra;
    if (!(input >> o.stage >> o.rank >> o.power >> o.bombs >> o.lives >> section >> after >> o.ship) ||
        input >> extra || !o.valid(max_bombs(true)) || !o.ship ||
        (section != "stage" && section != "boss") || (after != "repeat" && after != "continue"))
        return false;
    o.boss = section == "boss";
    o.repeat = after == "repeat";
    result = o;
    return true;
}
}
