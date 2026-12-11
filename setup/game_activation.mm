#import <AppKit/AppKit.h>
#include <SDL3/SDL.h>

namespace setup {
void yield_to_game(SDL_Process* game) {
    if (@available(macOS 14.0, *)) {
        if (!NSApp.isActive) return;
        const auto pid = SDL_GetNumberProperty(SDL_GetProcessProperties(game), SDL_PROP_PROCESS_PID_NUMBER, 0);
        if (pid <= 0) return;
        @autoreleasepool {
            auto* child = [NSRunningApplication runningApplicationWithProcessIdentifier:static_cast<pid_t>(pid)];
            if (child) {
                [NSApp yieldActivationToApplication:child];
            } else if (NSString* bundle = NSBundle.mainBundle.bundleIdentifier) {
                // Both engines live in the launcher's bundle. The new process
                // can still be starting up when the launcher hides its window.
                [NSApp yieldActivationToApplicationWithBundleIdentifier:bundle];
            }
        }
    }
}
}
