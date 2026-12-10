/* SPDX-License-Identifier: GPL-3.0-or-later */
#import <Foundation/Foundation.h>

/* Call while holding the instance lock, before starting the guest. */
void shuttle_manage_saves(NSURL *data);
