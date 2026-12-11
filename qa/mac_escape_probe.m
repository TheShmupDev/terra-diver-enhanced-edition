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

static void key(unsigned short code, NSString* characters, NSEventType type, BOOL repeat) {
    [NSApp postEvent:[NSEvent keyEventWithType:type location:NSZeroPoint modifierFlags:0
        timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:native.windowNumber context:nil
        characters:characters charactersIgnoringModifiers:characters isARepeat:repeat keyCode:code] atStart:NO];
}

static void tap(unsigned short code, NSString* characters, BOOL repeat) {
    key(code, characters, NSEventTypeKeyDown, NO);
    if (repeat) key(code, characters, NSEventTypeKeyDown, YES);
    key(code, characters, NSEventTypeKeyUp, NO);
}

static int step, captured;
static Uint64 next;

static bool waiting_for_frame(void) {
    return step % 8 >= 1 && step % 8 <= 5 && step != captured;
}

// Verify the visible selection, including the cached CRT output, while paused.
static bool present(SDL_Renderer* renderer) {
    if (waiting_for_frame() && SDL_GetTicks() >= next) {
        SDL_Surface* frame = SDL_RenderReadPixels(renderer, NULL);
        if (!frame) abort();
        fprintf(stderr, "QA frame %d %08x\n", step, SDL_crc32(0, frame->pixels, frame->h * frame->pitch));
        SDL_DestroySurface(frame);
        captured = step;
    }
    return SDL_RenderPresent(renderer);
}

static bool poll(SDL_Event* event) {
    if (native && fields() >= 3610 && SDL_GetTicks() >= next && !waiting_for_frame() && step <= 16) {
        @autoreleasepool {
            if (native.visible || NSApp.active) abort();
            // First pass arrives before SDL knows about the key window.
            // Model delivery of the notification without changing real Mac focus.
            if (step == 8)
                [NSNotificationCenter.defaultCenter postNotificationName:NSWindowDidBecomeKeyNotification object:native];
            fprintf(stderr, "QA step %d focus=%d field=%llu\n", step, SDL_GetKeyboardFocus() == game,
                    (unsigned long long)fields());
            if (step == 16) {
                event->type = SDL_EVENT_QUIT;
                ++step;
                return true;
            }
            // Before pause, the menu fallback must leave gameplay arrows alone.
            if (step == 0) tap(kVK_UpArrow, @"\uF700", NO);
            switch (step % 8) {
            case 1: key(kVK_DownArrow, @"\uF701", NSEventTypeKeyDown, NO); break;
            case 2:
                key(kVK_DownArrow, @"\uF701", NSEventTypeKeyDown, YES);
                key(kVK_DownArrow, @"\uF701", NSEventTypeKeyUp, NO);
                break;
            case 3: case 4: tap(kVK_UpArrow, @"\uF700", NO); break;
            case 5: tap(kVK_Return, @"\r", YES); break; // Back on Resume.
            default: tap(kVK_Escape, @"\033", YES); break;
            }
            ++step;
            next = SDL_GetTicks() + 250;
        }
    }
    const bool got = SDL_PollEvent(event);
    if (got && event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat)
        fprintf(stderr, "QA key %s\n", SDL_GetScancodeName(event->key.scancode));
    return got;
}

__attribute__((used, section("__DATA,__interpose")))
static const struct { const void* replacement; const void* original; } hooks[] = {
    {create, SDL_CreateWindowAndRenderer}, {flags, SDL_GetWindowFlags}, {poll, SDL_PollEvent},
    {present, SDL_RenderPresent}
};
