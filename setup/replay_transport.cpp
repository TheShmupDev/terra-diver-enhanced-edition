#include "replay_transport.h"
#include "system_curl.h"
#include <memory>

namespace setup {
HttpReply transfer_http(std::vector<std::string> options, size_t limit, unsigned timeout_seconds) {
    std::vector<std::string> arguments{system_curl(), "--disable", "--silent", "--proto", "=https",
        "--connect-timeout", "8", "--max-time", std::to_string(timeout_seconds), "--max-filesize", std::to_string(limit),
        "--write-out", "%{http_code}"};
    arguments.insert(arguments.end(), options.begin(), options.end());
    std::vector<const char*> argv;
    for (const auto& arg : arguments) argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> process(start_curl(argv.data(), true), SDL_DestroyProcess);
    if (!process) throw RetryTransfer("Cannot start curl. Install curl to use replay links.");
    int status = -1;
    size_t size = 0;
    std::unique_ptr<void, decltype(&SDL_free)> output(SDL_ReadProcess(process.get(), &size, &status), SDL_free);
    if (curl_exit_code(process.get(), status) || !output || size < 3 || size > limit + 3)
        throw RetryTransfer("Could not reach the replay server. Please try again.");
    std::string result(static_cast<const char*>(output.get()), size);
    auto http = result.substr(size - 3);
    result.resize(size - 3);
    return {std::move(http), std::move(result)};
}

std::string transfer(std::vector<std::string> options, size_t limit) {
    auto [http, result] = transfer_http(std::move(options), limit);
    if (http == "401") throw LinkRequired("A verified pilot on this device is needed to upload saved scores.");
    if (http == "429") throw RetryTransfer("Too many requests. Try again in a minute.");
    if (http == "408" || http[0] == '5') throw RetryTransfer("Replay service temporarily unavailable.");
    if (http == "404") throw std::runtime_error("This replay link could not be found.");
    if (http != "200") {
        if ((http == "400" || http == "409" || http == "422") && result.size() <= 200) throw std::runtime_error(result);
        throw std::runtime_error("Replay server returned HTTP " + http + ".");
    }
    return result;
}
}
