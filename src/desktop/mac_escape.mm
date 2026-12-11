#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include <SDL3/SDL.h>

// Cocoa can deliver keys to the newly activated game before SDL has seen
// windowDidBecomeKey. SDL drops key-downs in that interval. Re-enter the
// normal event queue so bindings, menu navigation and capture still apply.
void terra_install_mac_escape(SDL_Window* window) {
    const auto props = SDL_GetWindowProperties(window);
    auto* game = (__bridge NSWindow*)SDL_GetPointerProperty(props, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
    if (!game) return;
    const auto windowID = SDL_GetWindowID(window);
    id monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent*(NSEvent* event) {
        if (event.keyCode != kVK_Escape || event.isARepeat || SDL_GetKeyboardFocus()) return event;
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
        key.key.scancode = SDL_SCANCODE_ESCAPE;
        key.key.key = SDLK_ESCAPE;
        if (event.modifierFlags & NSEventModifierFlagShift) key.key.mod = SDL_KMOD_SHIFT;
        return SDL_PushEvent(&key) ? nil : event;
    }];
    if (monitor) {
        SDL_SetPointerPropertyWithCleanup(props, "terra.mac.escape", (__bridge void*)monitor,
            [](void*, void* value) { [NSEvent removeMonitor:(__bridge id)value]; }, nullptr);
    }
}
