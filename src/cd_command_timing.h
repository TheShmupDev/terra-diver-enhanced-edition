#pragma once

namespace terra_cd {
// Set while the master executes a cycle-timed CD library call. An untimed
// caller receives its reply synchronously.
inline bool timed_access = false;
inline unsigned copy_remainder = 0;

// A caller can request drive timing before entering the resident GFS library.
class TimedRequest {
    bool previous = timed_access;

  public:
    explicit TimedRequest(bool enabled) { timed_access |= enabled; }
    ~TimedRequest() { timed_access = previous; }
};
} // namespace terra_cd
