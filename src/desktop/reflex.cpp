#include "reflex.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <windows.h>
#include <d3d11_4.h>

// The SDK uses legacy MSVC source annotations across nested header guards.
#ifdef __MINGW32__
#define __success(x)
#define __in
#define __out
#define __inout
#define __inout_ecount_part_opt(n,m)
#define __out_ecount_opt(n)
#define __out_ecount_full_opt(n)
#define __in_opt
#define __out_opt
#endif
#include <nvapi.h>

namespace reflex {
namespace {
HMODULE library;
IUnknown* device;
bool initialized, supported, frame_open, sampled, submitting;
Mode active = Off;
NvU64 frame_id, completed;
using Query = void* (__cdecl *)(unsigned int);
decltype(&NvAPI_Unload) unload;
decltype(&NvAPI_D3D_GetSleepStatus) status;
decltype(&NvAPI_D3D_SetSleepMode) configure;
decltype(&NvAPI_D3D_Sleep) driver_wait;
decltype(&NvAPI_D3D_SetLatencyMarker) marker;
decltype(&NvAPI_D3D_GetLatency) timings;

void close_device() {
    if (initialized) unload();
    if (library) FreeLibrary(library);
    library = nullptr;
    device = nullptr;
    initialized = supported = frame_open = false;
    active = Off;
}

void mark(NV_LATENCY_MARKER_TYPE type) {
    if (!frame_open) return;
    NV_LATENCY_MARKER_PARAMS p{};
    p.version = NV_LATENCY_MARKER_PARAMS_VER;
    p.frameID = frame_id;
    p.markerType = type;
    const auto result = marker(device, &p);
    if (result != NVAPI_OK) {
        std::fprintf(stderr, "NVIDIA Reflex marker failed (%d). Using game pacing.\n", int(result));
        set_mode(Off);
        close_device();
    }
}
}

bool open(SDL_Renderer* renderer) {
    const auto props = SDL_GetRendererProperties(renderer);
    device = static_cast<IUnknown*>(SDL_GetPointerProperty(props, SDL_PROP_RENDERER_D3D11_DEVICE_POINTER, nullptr));
    if (!device) device = static_cast<IUnknown*>(SDL_GetPointerProperty(props, SDL_PROP_RENDERER_D3D12_DEVICE_POINTER, nullptr));
    if (!device) return false;
    // The optional driver is loaded from Windows' system directory. The
    // interface identifiers are from the pinned SDK's nvapi_interface.h.
    library = LoadLibraryExW(L"nvapi64.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto query = library ? reinterpret_cast<Query>(GetProcAddress(library, "nvapi_QueryInterface")) : nullptr;
    if (!query) { close_device(); return false; }
    auto init = reinterpret_cast<decltype(&NvAPI_Initialize)>(query(0x0150e828));
    unload = reinterpret_cast<decltype(unload)>(query(0xd22bdd7e));
    status = reinterpret_cast<decltype(status)>(query(0xaef96ca1));
    configure = reinterpret_cast<decltype(configure)>(query(0xac1ca9e0));
    driver_wait = reinterpret_cast<decltype(driver_wait)>(query(0x852cd1d2));
    marker = reinterpret_cast<decltype(marker)>(query(0xd9984c05));
    timings = reinterpret_cast<decltype(timings)>(query(0x1a587f9c));
    if (!init || !unload || !status || !configure || !driver_wait || !marker || init() != NVAPI_OK) {
        close_device();
        return false;
    }
    initialized = true;
    NV_GET_SLEEP_STATUS_PARAMS s{};
    s.version = NV_GET_SLEEP_STATUS_PARAMS_VER;
    supported = status(device, &s) == NVAPI_OK;
    if (!supported) close_device();
    return supported;
}

bool available() { return supported; }
Mode mode() { return active; }

bool set_mode(Mode requested) {
    if (!supported) return false;
    NV_SET_SLEEP_MODE_PARAMS p{};
    p.version = NV_SET_SLEEP_MODE_PARAMS_VER;
    p.bLowLatencyMode = requested != Off;
    p.bLowLatencyBoost = requested == Boost;
    p.bUseMarkersToOptimize = requested != Off;
    const auto result = configure(device, &p);
    if (result == NVAPI_OK) active = requested;
    std::fprintf(stderr, "NVIDIA Reflex request %s, driver result %d\n",
                 requested == Boost ? "On + Boost" : requested == On ? "On" : "Off", int(result));
    return result == NVAPI_OK;
}

void discard() { frame_open = false; }

void wait() {
    discard();
    if (supported && driver_wait(device) != NVAPI_OK) {
        std::fputs("NVIDIA Reflex sleep unavailable. Using game pacing.\n", stderr);
        set_mode(Off);
        close_device();
    }
}

void begin() {
    if (!supported) return;
    ++frame_id;
    frame_open = true;
    sampled = submitting = false;
    mark(SIMULATION_START);
}

void input() {
    if (!frame_open || sampled) return;
    mark(INPUT_SAMPLE);
    sampled = true;
}

void submit() {
    if (!frame_open) return;
    mark(SIMULATION_END);
    mark(RENDERSUBMIT_START);
    submitting = true;
}

void before_present(SDL_Renderer* renderer) {
    if (!frame_open || !submitting) return;
    SDL_FlushRenderer(renderer);
    mark(RENDERSUBMIT_END);
    mark(PRESENT_START);
}

void after_present() {
    if (!frame_open || !submitting) return;
    mark(PRESENT_END);
    frame_open = false;
    ++completed;
}

void close() {
    if (!supported) return;
    NV_GET_SLEEP_STATUS_PARAMS s{};
    s.version = NV_GET_SLEEP_STATUS_PARAMS_VER;
    if (status(device, &s) == NVAPI_OK)
        std::fprintf(stderr, "NVIDIA Reflex driver status: low latency %d, game sleep %d, marked presents %llu\n",
                     int(s.bLowLatencyMode), int(s.bUseGameSleep), static_cast<unsigned long long>(completed));
    // The driver's report ends at GPU completion. Scanout and the panel come later.
    static NV_LATENCY_RESULT_PARAMS history{};
    history.version = NV_LATENCY_RESULT_PARAMS_VER;
    if (timings && timings(device, &history) == NVAPI_OK) {
        std::array<NvU64, 64> elapsed{};
        size_t n = 0;
        for (const auto& f : history.frameReport)
            if (f.inputSampleTime && f.gpuRenderEndTime >= f.inputSampleTime)
                elapsed[n++] = f.gpuRenderEndTime - f.inputSampleTime;
        if (n) {
            std::sort(elapsed.begin(), elapsed.begin() + n);
            std::fprintf(stderr, "NVIDIA Reflex input sample to GPU completion: median %.2f ms, %zu frames\n",
                         (elapsed[(n-1)/2] + elapsed[n/2]) / 2000.0, n);
        }
    }
    NV_SET_SLEEP_MODE_PARAMS p{};
    p.version = NV_SET_SLEEP_MODE_PARAMS_VER;
    configure(device, &p);
    close_device();
}
}
