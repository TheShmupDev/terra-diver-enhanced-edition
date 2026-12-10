// Host-only window controls. This does not change emulated or fullscreen resolution.
#include "window_size_sdl.h"
#include <limits>

namespace terra_window_size {
static Choice preference;
static Size observed, pending_manual;
static Uint64 settle_until, save_at;
static bool suppress_maximized;

static Size actual_size() {
    Size size;
    if (g_win) SDL_GetWindowSize(g_win, &size.w, &size.h);
    return size;
}

static bool windowed() {
    return g_win && !(SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN);
}

static bool native_window_can_resize() {
#if defined(__ANDROID__) || defined(__IOS__)
    return false;
#else
    return windowed() && bool(SDL_GetWindowFlags(g_win) & SDL_WINDOW_RESIZABLE);
#endif
}

static void suppress_programmatic_size() {
    settle_until = SDL_GetTicks() + 350;
    save_at = 0;
    pending_manual = {};
}

static bool place_window(Size requested, WorkArea work) {
    if (!native_window_can_resize() || !fits(requested, work.client())) return false;
    suppress_programmatic_size();
    if (SDL_GetWindowFlags(g_win) & SDL_WINDOW_MAXIMIZED) {
        if (!SDL_RestoreWindow(g_win) || !SDL_SyncWindow(g_win)) return false;
        suppress_maximized = false;
    }
    if (!SDL_SetWindowSize(g_win, requested.w, requested.h) || !SDL_SyncWindow(g_win)) return false;
    observed = actual_size();
    if (observed != requested) return false;

    // Keep the existing position unless needed to keep the frame within work bounds.
    int x, y;
    if (SDL_GetWindowPosition(g_win, &x, &y)) {
        const int left = work.bounds.x + work.left;
        const int top = work.bounds.y + work.top;
        const int right = std::max(left, work.bounds.x + work.bounds.w - work.right - requested.w);
        const int bottom = std::max(top, work.bounds.y + work.bounds.h - work.bottom - requested.h);
        const int safe_x = std::clamp(x, left, right), safe_y = std::clamp(y, top, bottom);
        if ((x != safe_x || y != safe_y) &&
            (!SDL_SetWindowPosition(g_win, safe_x, safe_y) || !SDL_SyncWindow(g_win))) return false;
    }
    return true;
}

static Size initial_window_size(int scale, bool explicit_scale, bool fullscreen) {
    if (explicit_scale && scale <= std::numeric_limits<int>::max() / base_client.w) {
        const Size override_size{base_client.w * scale, base_client.h * scale};
        // The shipped selector is 1x–10x; existing explicit CLI drives remain usable
        // for diagnostic/nonstandard windows rather than silently falling back to 3x.
        preference = scale <= max_multiplier ? Choice{scale,{}} : Choice{0,override_size};
        return override_size;
    }
    preference = parse(g_settings.get("display", key), scale);
    auto requested = client_for(preference);
    if (fullscreen) return valid(requested) ? requested : base_client;
    const auto work = usable_client(nullptr);
    if (!valid(requested)) requested = client_for({scale,{}});
    return fits(requested, work) ? requested : safe_fallback(work, scale);
}

static void window_now_windowed(bool honor_preference) {
    suppress_programmatic_size();
    observed = actual_size();
    suppress_maximized = (SDL_GetWindowFlags(g_win) & SDL_WINDOW_MAXIMIZED) != 0;
    if (!native_window_can_resize() || !honor_preference || suppress_maximized) return;
    const auto work = work_area(g_win);
    if (!valid(work.client())) return;
    const auto desired = client_for(preference);
    if (fits(desired, work.client()) && desired != observed) place_window(desired, work);
    else if (!fits(observed, work.client())) place_window(safe_fallback(work.client()), work);
}

static bool save(Choice chosen) {
    const auto old = g_settings.get("display", key);
    g_settings.set("display", key, encode(chosen));
    if (!host_settings_save()) {
        g_settings.set("display", key, old);
        host_notify("Window size could not be saved", "Check write access to the active settings file.");
        return false;
    }
    preference = chosen;
    return true;
}

static bool choose(int entry) {
    if (!native_window_can_resize()) return false;
    const Size old_size = actual_size();
    if (!entry) {
        // Custom leaves the actual window unchanged and ready for native drag-resizing.
        return save({0, old_size});
    }
    const Choice chosen{entry,{}};
    const auto requested = client_for(chosen);
    const auto work = work_area(g_win);
    if (!fits(requested, work.client())) {
        host_notify("Window size does not fit", "Use a smaller preset or resize the window with Custom.");
        return false;
    }
    int old_x = 0, old_y = 0;
    const bool have_position = SDL_GetWindowPosition(g_win, &old_x, &old_y);
    const bool was_maximized = SDL_GetWindowFlags(g_win) & SDL_WINDOW_MAXIMIZED;
    const auto restore = [&] {
        suppress_programmatic_size();
        if (valid(old_size) && actual_size() != old_size) SDL_SetWindowSize(g_win, old_size.w, old_size.h);
        if (have_position) SDL_SetWindowPosition(g_win, old_x, old_y);
        if (was_maximized) SDL_MaximizeWindow(g_win);
        SDL_SyncWindow(g_win);
        observed = actual_size();
    };
    if (!place_window(requested, work)) {
        restore();
        host_notify("Window size unavailable", "This display or window manager declined the requested dimensions.");
        return false;
    }
    if (!save(chosen)) {
        restore();
        return false;
    }
    return true;
}

static void note_resize() {
    const auto now = SDL_GetTicks();
    if (!native_window_can_resize() || suppress_maximized ||
        (SDL_GetWindowFlags(g_win) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))) return;
    const auto size = actual_size();
    if (size == observed || !valid(size)) return;
    observed = size;
    if (now < settle_until) return;
    pending_manual = size;
    save_at = now + 250;
}

static void tick_resize(bool closing = false) {
    if (!(save_at && (closing || SDL_GetTicks() >= save_at))) return;
    save_at = 0;
    if (!native_window_can_resize() || suppress_maximized ||
        (SDL_GetWindowFlags(g_win) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))) return;
    if (actual_size() == pending_manual && preference != Choice{0, pending_manual}) save({0, pending_manual});
}

static void note_display() {
    // Moving between monitors can change window coordinates or DPI. That is not
    // the same as the player dragging the resize handle or selecting a preset.
    suppress_programmatic_size();
    observed = actual_size();
}
}
