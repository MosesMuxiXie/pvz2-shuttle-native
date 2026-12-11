/* SPDX-License-Identifier: GPL-2.0-or-later */
#import "app-icon.m"

static void make_apk(NSURL *directory, NSURL *apk, NSData *icon)
{
    NSString *entry = @"res/mipmap-xxxhdpi/pvz2_icon.webp";
    NSURL *file = [directory URLByAppendingPathComponent:entry];
    NSCAssert([NSFileManager.defaultManager createDirectoryAtURL:file.URLByDeletingLastPathComponent
                                    withIntermediateDirectories:YES attributes:nil error:NULL],
              @"Could not create ZIP fixture directory");
    NSCAssert([icon writeToURL:file atomically:YES], @"Could not write synthetic icon");
    NSTask *zip = [NSTask new];
    zip.executableURL = [NSURL fileURLWithPath:@"/usr/bin/zip"];
    zip.currentDirectoryURL = directory;
    zip.arguments = @[@"-q", apk.path, entry];
    NSCAssert([zip launchAndReturnError:NULL], @"Could not run zip");
    [zip waitUntilExit];
    NSCAssert(zip.terminationStatus == 0, @"Could not create APK fixture");
}

int main(void)
{
    @autoreleasepool {
        NSFileManager *files = NSFileManager.defaultManager;
        NSURL *temp = [files.temporaryDirectory URLByAppendingPathComponent:NSUUID.UUID.UUIDString
                                                              isDirectory:YES];
        NSURL *game = [temp URLByAppendingPathComponent:@"Game.app" isDirectory:YES];
        NSCAssert([files createDirectoryAtURL:game withIntermediateDirectories:YES attributes:nil error:NULL],
                  @"Could not create test bundle");
        @try {
            // A solid-color 192 by 192 WebP generated for this test.
            NSData *pixels = [[NSData alloc] initWithBase64EncodedString:
                @"UklGRiYAAABXRUJQVlA4TBkAAAAvv8AvEAdQvHb1pr4BIUHC//cmI/qf9r8/AA==" options:0];
            NSURL *apk = [temp URLByAppendingPathComponent:@"test.apk"];
            NSCAssert(!apk_icon_data(apk), @"Missing APK unexpectedly returned an icon");
            make_apk(temp, apk, pixels);
            NSData *decoded = apk_icon_data(apk);
            NSCAssert([decoded isEqualToData:pixels], @"Wrong icon member or bytes");
            NSImage *image = [[NSImage alloc] initWithData:decoded];
            NSCAssert(image.valid, @"AppKit could not decode the WebP");

            NSURL *alias = [temp URLByAppendingPathComponent:@"Launcher.alias"];
            NSCAssert(create_icon_alias(game, alias, image), @"Could not create the custom Finder alias");
            NSURL *resolved = [NSURL URLByResolvingAliasFileAtURL:alias
                options:NSURLBookmarkResolutionWithoutUI | NSURLBookmarkResolutionWithoutMounting error:NULL];
            NSCAssert([resolved.URLByResolvingSymlinksInPath.path isEqual:game.URLByResolvingSymlinksInPath.path],
                      @"Finder alias should resolve to the original bundle");
            id customIcon = nil;
            NSCAssert([alias getResourceValue:&customIcon forKey:NSURLCustomIconKey error:NULL] && customIcon,
                      @"Finder alias did not retain a custom icon");
            id bundleIcon = nil;
            [game getResourceValue:&bundleIcon forKey:NSURLCustomIconKey error:NULL];
            NSCAssert(!bundleIcon && [files contentsOfDirectoryAtPath:game.path error:NULL].count == 0,
                      @"Applying the Finder icon modified the app bundle");
            NSCAssert(!create_icon_alias(game, alias, image), @"An existing launcher should be preserved");
        } @finally {
            [files removeItemAtURL:temp error:NULL];
        }
        puts("APK icon extraction and custom Finder alias passed.");
    }
    return 0;
}
