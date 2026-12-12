/* SPDX-License-Identifier: GPL-2.0-or-later */
#import <Foundation/Foundation.h>

/* A nil URL with no error means the player cancelled setup. */
void shuttle_game_inputs(NSURL *resources, NSURL *data, BOOL allowPicker,
                         void (^completion)(NSURL *apk, NSError *error));
