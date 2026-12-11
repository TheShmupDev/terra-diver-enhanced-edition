#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include <SDL3/SDL.h>

extern bool terra_pause_menu_open();

static SDL_Scancode menu_key(unsigned short code) {
    switch (code) {
    case kVK_Escape: return SDL_SCANCODE_ESCAPE;
    case kVK_UpArrow: return SDL_SCANCODE_UP;
    case kVK_DownArrow: return SDL_SCANCODE_DOWN;
    case kVK_LeftArrow: return SDL_SCANCODE_LEFT;
    case kVK_RightArrow: return SDL_SCANCODE_RIGHT;
    case kVK_PageUp: return SDL_SCANCODE_PAGEUP;
    case kVK_PageDown: return SDL_SCANCODE_PAGEDOWN;
    case kVK_Return: return SDL_SCANCODE_RETURN;
    case kVK_Space: return SDL_SCANCODE_SPACE;
    default: return SDL_SCANCODE_UNKNOWN;
    }
}

// Cocoa can deliver keys to the newly activated game before SDL has seen
// windowDidBecomeKey. SDL drops key-downs in that interval. Re-enter the
// normal event queue so bindings, menu navigation and capture still apply.
void terra_install_mac_escape(SDL_Window* window) {
    const auto props = SDL_GetWindowProperties(window);
    auto* game = (__bridge NSWindow*)SDL_GetPointerProperty(props, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
    if (!game) return;
    const auto windowID = SDL_GetWindowID(window);
    id monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent*(NSEvent* event) {
        if (SDL_GetKeyboardFocus()) return event;
        const auto code = menu_key(event.keyCode);
        if (code == SDL_SCANCODE_UNKNOWN || (code != SDL_SCANCODE_ESCAPE && !terra_pause_menu_open()))
            return event;
        if (event.isARepeat && code == SDL_SCANCODE_ESCAPE) return event;
        if (event.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption))
            return event;
        NSWindow* target = event.window ?: NSApp.keyWindow;
        if (target ? target != game : (!NSApp.active || !game.visible)) return event;

        // If activation left the app without a key window, let SDL receive
        // subsequent navigation normally. Never activate a background app.
        if (NSApp.active && !NSApp.keyWindow && game.visible) [game makeKeyWindow];

        SDL_Event key{};
        key.key.type = SDL_EVENT_KEY_DOWN;
        key.key.windowID = windowID;
        key.key.down = true;
        key.key.scancode = code;
        key.key.repeat = event.isARepeat;
        key.key.raw = event.keyCode;
        if (event.modifierFlags & NSEventModifierFlagShift) key.key.mod = SDL_KMOD_SHIFT;
        key.key.key = SDL_GetKeyFromScancode(code, key.key.mod, true);
        return SDL_PushEvent(&key) ? nil : event;
    }];
    if (monitor) {
        SDL_SetPointerPropertyWithCleanup(props, "terra.mac.escape", (__bridge void*)monitor,
            [](void*, void* value) { [NSEvent removeMonitor:(__bridge id)value]; }, nullptr);
    }
}
