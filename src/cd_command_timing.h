#pragma once

namespace terra_cd {
// Set while the master executes a cycle-timed CD library call. An untimed
// caller receives its reply synchronously.
inline bool timed_access = false;
} // namespace terra_cd
