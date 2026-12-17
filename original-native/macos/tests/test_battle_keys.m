/* SPDX-License-Identifier: GPL-2.0-or-later */
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include "../../battle-keys.h"
#include <assert.h>

static const int width = 1280, height = 720;
static BOOL ready = YES;
static int collections;
static void tl_pvz2_request_collect_sun(void) { ++collections; }

@interface InputProbe : NSObject
@property BOOL mouseHeld;
@property NSInteger shortcutKey;
@property NSPoint lastTouch;
@property NSPoint mouseLocationOutsideOfEventStream;
@property BOOL isKeyWindow;
@property int touches;
@end

@implementation InputProbe
- (InputProbe *)window { return self; }
- (NSPoint)gamePoint:(NSPoint)p { return p; }
- (void)sendTouch:(int)phase point:(NSPoint)p {
    if (self.touches == 0) assert(phase == 0);
    else assert(phase == 3 && NSEqualPoints(self.lastTouch, p));
    self.lastTouch = p;
    ++self.touches;
}
#include "../battle-input.inc"
@end

static NSEvent *key(unsigned short code, NSEventType type, BOOL repeat, NSEventModifierFlags flags) {
    return [NSEvent keyEventWithType:type location:NSZeroPoint modifierFlags:flags timestamp:0
                        windowNumber:0 context:nil characters:@"" charactersIgnoringModifiers:@""
                           isARepeat:repeat keyCode:code];
}

int main(void) {
    @autoreleasepool {
        InputProbe *probe = [InputProbe new];
        probe.isKeyWindow = YES;
        probe.mouseLocationOutsideOfEventStream = NSMakePoint(19, 31);
        const struct { unsigned short code; int x, y; } taps[] = {
            {kVK_ANSI_1,72,113}, {kVK_ANSI_2,72,184}, {kVK_ANSI_3,72,255}, {kVK_ANSI_4,72,326},
            {kVK_ANSI_Q,72,397}, {kVK_ANSI_W,72,468}, {kVK_ANSI_E,72,539}, {kVK_ANSI_R,72,610},
            {kVK_ANSI_F,220,680}, {kVK_ANSI_D,1202,681}, {kVK_ANSI_V,1164,41}, {kVK_Space,1236,40},
            {kVK_ANSI_Keypad1,72,113}, {kVK_ANSI_Keypad8,72,610}, {kVK_Return,19,31},
            {kVK_ANSI_KeypadEnter,19,31},
        };
        for (size_t i = 0; i < sizeof taps / sizeof taps[0]; i++) {
            unsigned short code = taps[i].code;
            probe.touches = 0;
            assert([probe shortcut:key(code, NSEventTypeKeyDown, NO, 0)]);
            [probe shortcut:key(code, NSEventTypeKeyDown, YES, 0)];
            assert(probe.touches == 1 && NSEqualPoints(probe.lastTouch, NSMakePoint(taps[i].x,taps[i].y)));
            [probe keyUp:key(code, NSEventTypeKeyUp, NO, 0)];
            assert(probe.touches == 2 && !probe.shortcutKey);
        }
        probe.touches = 0;
        assert([probe shortcut:key(kVK_ANSI_A, NSEventTypeKeyDown, NO, 0)]);
        assert([probe shortcut:key(kVK_ANSI_A, NSEventTypeKeyDown, YES, 0)]);
        [probe keyUp:key(kVK_ANSI_A, NSEventTypeKeyUp, NO, 0)];
        assert(collections == 1 && !probe.touches && !probe.shortcutKey);
        assert(![probe shortcut:key(kVK_ANSI_A, NSEventTypeKeyDown, NO, NSEventModifierFlagCommand)]);
        probe.mouseHeld = YES;
        assert(![probe shortcut:key(kVK_ANSI_A, NSEventTypeKeyDown, NO, 0)]);
        probe.mouseHeld = NO;
        assert(![probe shortcut:key(kVK_ANSI_Q, NSEventTypeKeyDown, NO, NSEventModifierFlagCommand)]);
        assert(![probe shortcut:key(kVK_ANSI_P, NSEventTypeKeyDown, NO, 0)]);
        probe.isKeyWindow = NO;
        assert(![probe shortcut:key(kVK_Space, NSEventTypeKeyDown, NO, 0)]);
        assert(![probe shortcut:key(kVK_ANSI_A, NSEventTypeKeyDown, NO, 0)]);
        assert(collections == 1 && !probe.touches);
        puts("Passed 16 taps, collect, repeat, modifier and focus checks.");
    }
    return 0;
}
