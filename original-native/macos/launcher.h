/* SPDX-License-Identifier: GPL-2.0-or-later */
#import <AppKit/AppKit.h>

NSView *shuttle_launcher_view(NSURL *apk, NSURL *data, void (^play)(BOOL high, NSInteger fps),
                              void (^saves)(void), void (^selectInputs)(void));
void shuttle_launcher_set_inputs(NSView *view, NSURL *apk);
