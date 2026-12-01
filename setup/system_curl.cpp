#include "system_curl.h"
#ifdef _WIN32
#include <windows.h>
#endif

namespace setup {
SDL_Process *start_curl(const char *const *args, bool capture_output) {
#ifdef _WIN32
    // SDL's Windows backend sets CREATE_NO_WINDOW for background processes.
    const auto props = SDL_CreateProperties();
    if (!props) return nullptr;
    SDL_Process *process = nullptr;
    if (SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, const_cast<char **>(args)) &&
        SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true) &&
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER,
                              capture_output ? SDL_PROCESS_STDIO_APP : SDL_PROCESS_STDIO_NULL))
        process = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    return process;
#else
    return SDL_CreateProcess(args, capture_output);
#endif
}

int curl_exit_code(SDL_Process *process, int status) {
#ifdef _WIN32
    // SDL reports zero for background processes. Read curl's real exit code
    // while SDL still owns the process handle, including on mirror failures.
    const auto pid = SDL_GetNumberProperty(SDL_GetProcessProperties(process), SDL_PROP_PROCESS_PID_NUMBER, 0);
    HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (!handle) return -1;
    DWORD code;
    const bool ok = GetExitCodeProcess(handle, &code);
    CloseHandle(handle);
    return ok && code != STILL_ACTIVE ? static_cast<int>(code) : -1;
#else
    return status;
#endif
}
}
