#pragma once
#include <stdexcept>
#include <string>
#include <vector>

namespace setup {
inline constexpr char replay_server[] = "https://shmupdev.com";
struct RetryTransfer : std::runtime_error { using std::runtime_error::runtime_error; };
struct LinkRequired : RetryTransfer { using RetryTransfer::RetryTransfer; };
std::string transfer(std::vector<std::string> options, size_t limit);
}
