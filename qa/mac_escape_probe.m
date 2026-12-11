// Send AppKit events only to this process. The Cocoa game window stays hidden.
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include <SDL3/SDL.h>
#include <stdio.h>

extern Uint64 fields(void) __asm("__Z11sat_vblanksv");
static NSWindow* native;
static SDL_Window* game;

static bool create(const char* title, int w, int h, SDL_WindowFlags flags, SDL_Window** window, SDL_Renderer** renderer) {
    if (!SDL_CreateWindowAndRenderer(title, 800, 600, SDL_WINDOW_HIDDEN, window, renderer)) return false;
    game = *window;
    native = (__bridge NSWindow*)SDL_GetPointerProperty(SDL_GetWindowProperties(game), SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
    if (!native || native.visible || NSApp.active) abort();
    return true;
}

// Keep the normal renderer running without ordering the window onto the desktop.
static SDL_WindowFlags flags(SDL_Window* window) {
    return SDL_GetWindowFlags(window) & ~(SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED);
}

static void escape(NSEventType type, BOOL repeat) {
    [NSApp postEvent:[NSEvent keyEventWithType:type location:NSZeroPoint modifierFlags:0
        timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:native.windowNumber context:nil
        characters:@"\033" charactersIgnoringModifiers:@"\033" isARepeat:repeat keyCode:kVK_Escape] atStart:NO];
}

static bool poll(SDL_Event* event) {
    static int step;
    static Uint64 next;
    if (native && fields() >= 3610 && SDL_GetTicks() >= next && step < 5) {
        @autoreleasepool {
            if (native.visible || NSApp.active) abort();
            // First two presses arrive before SDL knows about the key window.
            // Model delivery of the notification without changing real Mac focus.
            if (step == 2)
                [NSNotificationCenter.defaultCenter postNotificationName:NSWindowDidBecomeKeyNotification object:native];
            fprintf(stderr, "QA step %d focus=%d field=%llu\n", step, SDL_GetKeyboardFocus() == game,
                    (unsigned long long)fields());
            if (step == 4) {
                event->type = SDL_EVENT_QUIT;
                ++step;
                return true;
            }
            escape(NSEventTypeKeyDown, NO);
            escape(NSEventTypeKeyDown, YES);
            escape(NSEventTypeKeyUp, NO);
            ++step;
            next = SDL_GetTicks() + 350;
        }
    }
    const bool got = SDL_PollEvent(event);
    if (got && event->type == SDL_EVENT_KEY_DOWN && event->key.scancode == SDL_SCANCODE_ESCAPE && !event->key.repeat)
        fprintf(stderr, "QA Escape\n");
    return got;
}

__attribute__((used, section("__DATA,__interpose")))
static const struct { const void* replacement; const void* original; } hooks[] = {
    {create, SDL_CreateWindowAndRenderer}, {flags, SDL_GetWindowFlags}, {poll, SDL_PollEvent}
};
