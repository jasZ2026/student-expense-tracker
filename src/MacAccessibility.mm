#import <AppKit/NSAccessibility.h>
#import <AppKit/NSWorkspace.h>

bool macOSPrefersReducedMotion() {
    return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
}
