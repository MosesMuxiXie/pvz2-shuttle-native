/* SPDX-License-Identifier: GPL-2.0-or-later */
#import <AppKit/AppKit.h>
#import "app-icon.h"
#include "husk-tl-internal.h"
#include <stdio.h>
#include <stdlib.h>

static NSData *apk_icon_data(NSURL *apk)
{
    tl_zip zip;
    if (!tl_zip_open(&zip, apk.fileSystemRepresentation, NULL, 0)) return nil;
    // The launcher activity uses the application icon from the 26.11.1 manifest.
    const tl_zip_entry *entry = tl_zip_find(&zip, "res/mipmap-xxxhdpi/pvz2_icon.webp");
    const uint8_t *bytes;
    size_t length;
    bool owned;
    NSData *image = nil;
    if (entry && tl_zip_data(&zip, entry, 1024 * 1024, &bytes, &length, &owned, NULL, 0)) {
        image = [NSData dataWithBytes:bytes length:length];
        if (owned) free((void *)bytes);
    }
    tl_zip_close(&zip);
    return image;
}

static BOOL create_icon_alias(NSURL *application, NSURL *launcher, NSImage *image)
{
    NSFileManager *files = NSFileManager.defaultManager;
    if ([files fileExistsAtPath:launcher.path]) return NO;
    NSData *bookmark = [application bookmarkDataWithOptions:NSURLBookmarkCreationSuitableForBookmarkFile
                              includingResourceValuesForKeys:nil relativeToURL:nil error:NULL];
    if (!bookmark) return NO;

    NSString *temporaryName = [NSString stringWithFormat:@".%@.alias", NSUUID.UUID.UUIDString];
    NSURL *temporary = [launcher.URLByDeletingLastPathComponent URLByAppendingPathComponent:temporaryName];
    BOOL created = [NSURL writeBookmarkData:bookmark toURL:temporary options:0 error:NULL]
        && [NSWorkspace.sharedWorkspace setIcon:image forFile:temporary.path options:0]
        && renamex_np(temporary.fileSystemRepresentation, launcher.fileSystemRepresentation, RENAME_EXCL) == 0;
    [files removeItemAtURL:temporary error:NULL];
    return created;
}

void shuttle_apply_app_icon(NSURL *apk)
{
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        NSData *bytes = apk_icon_data(apk);
        if (!bytes) return;
        dispatch_async(dispatch_get_main_queue(), ^{
            NSImage *image = [[NSImage alloc] initWithData:bytes];
            if (!image.valid) return;
            NSApp.applicationIconImage = image;

            NSURL *application = NSBundle.mainBundle.bundleURL;
            if (![application.pathExtension isEqual:@"app"]) return;
            // A Finder alias can keep a custom icon outside the signed app.
            NSURL *applications = [NSFileManager.defaultManager URLForDirectory:NSApplicationDirectory
                inDomain:NSUserDomainMask appropriateForURL:nil create:YES error:NULL];
            if (applications) {
                NSURL *launcher = [applications URLByAppendingPathComponent:@"PvZ 2 SHUTTLE Launcher.alias"];
                create_icon_alias(application, launcher, image);
            }
        });
    });
}
