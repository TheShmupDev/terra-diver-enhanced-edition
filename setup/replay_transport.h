#pragma once
#include <stdexcept>
#include <string>
#include <vector>

namespace setup {
inline constexpr char replay_server[] = "https://shmupdev.com";
struct RetryTransfer : std::runtime_error { using std::runtime_error::runtime_error; };
struct LinkRequired : RetryTransfer { using RetryTransfer::RetryTransfer; };
struct HttpReply { std::string code, body; };
HttpReply transfer_http(std::vector<std::string> options, size_t limit, unsigned timeout_seconds = 90);
std::string transfer(std::vector<std::string> options, size_t limit);
}
