/* SPDX-License-Identifier: GPL-2.0-or-later */
- (BOOL)shortcut:(NSEvent *)event
{
    if (self.mouseHeld || self.shortcutKey || !self.window.isKeyWindow ||
        (event.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl |
                                NSEventModifierFlagOption | NSEventModifierFlagShift))) return NO;
    // ANSI_A has key code zero, also the sentinel for no held tap.
    if (event.keyCode == kVK_ANSI_A) {
        if (!event.isARepeat) tl_pvz2_request_collect_sun();
        return YES;
    }
    NSPoint point = NSZeroPoint;
    if (event.keyCode == kVK_Return || event.keyCode == kVK_ANSI_KeypadEnter) {
        point = [self gamePoint:self.window.mouseLocationOutsideOfEventStream];
        if (!NSPointInRect(point, NSMakeRect(0, 0, width, height))) return NO;
    } else {
        BattlePoint tap;
        if (!battle_tap(event.keyCode, &tap)) return NO;
        point = NSMakePoint(tap.x, tap.y);
    }
    if (!event.isARepeat) {
        self.shortcutKey = event.keyCode;
        [self sendTouch:0 point:point];
    }
    return YES;
}
- (void)keyUp:(NSEvent *)event
{
    if (!ready || !self.shortcutKey || event.keyCode != self.shortcutKey) return;
    self.shortcutKey = 0;
    [self sendTouch:3 point:self.lastTouch];
}
