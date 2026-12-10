/* SPDX-License-Identifier: GPL-2.0-or-later */
#import <AppKit/AppKit.h>
#import <CommonCrypto/CommonDigest.h>
#import "game-inputs.h"
#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static NSString *const obbDirectory = @"sdcard/Android/obb/com.ea.game.pvz2_shu";

static NSError *input_error(NSString *message)
{
    return [NSError errorWithDomain:@"org.pvz2shuttle.originalnative.inputs" code:1
                          userInfo:@{NSLocalizedDescriptionKey: message}];
}

static NSString *file_name(NSDictionary *spec)
{
    return spec[@"Name"];
}

static BOOL has_size(NSURL *file, NSDictionary *spec)
{
    struct stat info;
    return stat(file.fileSystemRepresentation, &info) == 0 && S_ISREG(info.st_mode)
        && info.st_size == [spec[@"Size"] longLongValue];
}

static BOOL verify_input(NSURL *file, NSDictionary *spec, NSError **error)
{
    if (!has_size(file, spec)) {
        *error = input_error([NSString stringWithFormat:
            @"%@ needs to be the original %@ (%@ bytes).",
            file.lastPathComponent, spec[@"Description"], spec[@"Size"]]);
        return NO;
    }
    NSFileHandle *handle = [NSFileHandle fileHandleForReadingFromURL:file error:error];
    if (!handle) return NO;
    CC_SHA256_CTX hash;
    CC_SHA256_Init(&hash);
    unsigned long long size = 0;
    BOOL ok = YES;
    for (;;) {
        @autoreleasepool {
            NSData *chunk = [handle readDataUpToLength:1024 * 1024 error:error];
            if (!chunk) {
                ok = *error == nil;
                break;
            }
            if (chunk.length == 0) break;
            size += chunk.length;
            if (size > [spec[@"Size"] unsignedLongLongValue]) {
                ok = NO;
                break;
            }
            CC_SHA256_Update(&hash, chunk.bytes, (CC_LONG)chunk.length);
        }
    }
    [handle closeAndReturnError:nil];
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256_Final(digest, &hash);
    NSMutableString *hex = [NSMutableString stringWithCapacity:2 * sizeof digest];
    for (size_t i = 0; i < sizeof digest; ++i) [hex appendFormat:@"%02x", digest[i]];
    if (ok && size == [spec[@"Size"] unsignedLongLongValue] && [hex isEqual:spec[@"SHA256"]]) return YES;
    if (!*error) {
        *error = input_error([NSString stringWithFormat:
            @"%@ does not match the SHA-256 for the original %@.",
            file.lastPathComponent, spec[@"Description"]]);
    }
    return NO;
}

static NSURL *game_files(NSURL *directory, NSArray<NSDictionary *> *specs)
{
    for (NSDictionary *spec in specs) {
        if (!has_size([directory URLByAppendingPathComponent:file_name(spec)], spec)) return nil;
    }
    return [directory URLByAppendingPathComponent:file_name(specs[0])];
}

static BOOL link_obb(NSURL *source, NSURL *data, NSDictionary *spec, NSError **error)
{
    NSFileManager *files = NSFileManager.defaultManager;
    NSURL *directory = [data URLByAppendingPathComponent:obbDirectory isDirectory:YES];
    if (![files createDirectoryAtURL:directory withIntermediateDirectories:YES attributes:nil error:error]) return NO;
    NSURL *target = [directory URLByAppendingPathComponent:source.lastPathComponent];
    NSString *old = [files destinationOfSymbolicLinkAtPath:target.path error:nil];
    if ([old isEqual:source.path]) return YES;
    // Keep an OBB that is already in use as a regular file if its bytes match.
    if (!old && [files fileExistsAtPath:target.path]) return verify_input(target, spec, error);
    NSURL *temporary = [directory URLByAppendingPathComponent:[@"obb-link-" stringByAppendingString:NSUUID.UUID.UUIDString]];
    if (![files createSymbolicLinkAtURL:temporary withDestinationURL:source error:error]) return NO;
    if (rename(temporary.fileSystemRepresentation, target.fileSystemRepresentation) == 0) return YES;
    *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:errno userInfo:nil];
    [files removeItemAtURL:temporary error:nil];
    return NO;
}

static BOOL stage_inputs(NSArray<NSURL *> *selected, NSArray<NSDictionary *> *specs, NSURL *managed,
                         NSError **error)
{
    NSFileManager *files = NSFileManager.defaultManager;
    NSURL *staging = [managed.URLByDeletingLastPathComponent URLByAppendingPathComponent:
        [@"game-inputs-" stringByAppendingString:NSUUID.UUID.UUIDString] isDirectory:YES];
    if (![files createDirectoryAtURL:staging withIntermediateDirectories:NO attributes:nil error:error]) return NO;

    BOOL ok = YES;
    for (NSUInteger i = 0; i < specs.count; ++i) {
        NSDictionary *spec = specs[i];
        NSURL *source = selected[i];
        NSURL *destination = [staging URLByAppendingPathComponent:file_name(spec)];
        if (!source.isFileURL || !has_size(source, spec)) {
            *error = input_error([NSString stringWithFormat:
                @"Select the original %@ (%@ bytes).", spec[@"Description"], spec[@"Size"]]);
            ok = NO;
            break;
        }
        if (![files copyItemAtURL:source toURL:destination error:error]
            || !verify_input(destination, spec, error)) {
            ok = NO;
            break;
        }
    }
    if (ok) {
        // Publish the verified set together. Staging and live paths are on the same volume.
        int status;
        if ([files fileExistsAtPath:managed.path])
            status = renamex_np(staging.fileSystemRepresentation, managed.fileSystemRepresentation, RENAME_SWAP);
        else
            status = rename(staging.fileSystemRepresentation, managed.fileSystemRepresentation);
        if (status != 0) {
            *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:errno userInfo:nil];
            ok = NO;
        }
    }
    [files removeItemAtURL:staging error:nil];
    return ok;
}

void shuttle_game_inputs(NSURL *resources, NSURL *data,
                         void (^completion)(NSURL *apk, NSError *error))
{
    NSURL *manifest = [resources URLByAppendingPathComponent:@"GameInputs.plist"];
    NSArray<NSDictionary *> *specs = [NSArray arrayWithContentsOfURL:manifest];
    if (specs.count != 3) {
        completion(nil, input_error(@"The application has no game file manifest."));
        return;
    }

    NSURL *managed = [data URLByAppendingPathComponent:@"game-inputs-26.10.1" isDirectory:YES];
    NSURL *directory = [NSBundle.mainBundle.infoDictionary[@"ShuttlePublicBuild"] boolValue] ? managed : resources;
    NSURL *apk = game_files(directory, specs);
    if (apk) {
        NSError *error = nil;
        NSURL *obb = [directory URLByAppendingPathComponent:file_name(specs[1])];
        if (link_obb(obb, data, specs[1], &error)) completion(apk, nil);
        else completion(nil, error ?: input_error(@"The original OBB folder could not be prepared."));
        return;
    }
    if (![directory isEqual:managed]) {
        completion(nil, input_error(@"This development application is missing its bundled game files."));
        return;
    }

    NSAlert *instructions = [NSAlert new];
    instructions.messageText = @"Set up PvZ 2 SHUTTLE";
    instructions.informativeText = @"Select the original 26.10.1 Android APK, the main.460 OBB "
        "and the 460.11 game core. Verified copies will be stored in Application Support.";
    [instructions addButtonWithTitle:@"Select Game Files"];
    [instructions addButtonWithTitle:@"Cancel"];
    if ([instructions runModal] != NSAlertFirstButtonReturn) {
        completion(nil, nil);
        return;
    }

    NSMutableArray<NSURL *> *selected = [NSMutableArray arrayWithCapacity:specs.count];
    for (NSDictionary *spec in specs) {
        NSOpenPanel *panel = NSOpenPanel.openPanel;
        panel.title = [@"Select " stringByAppendingString:spec[@"Description"]];
        panel.prompt = @"Select";
        panel.directoryURL = selected.lastObject.URLByDeletingLastPathComponent;
        if ([panel runModal] != NSModalResponseOK) {
            completion(nil, nil);
            return;
        }
        [selected addObject:panel.URL.URLByResolvingSymlinksInPath];
    }

    NSWindow *progress = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 400, 108)
        styleMask:NSWindowStyleMaskTitled backing:NSBackingStoreBuffered defer:NO];
    progress.title = @"PvZ 2 SHUTTLE";
    NSTextField *label = [NSTextField labelWithString:@"Copying and verifying the original game files…"];
    label.frame = NSMakeRect(24, 60, 352, 20);
    [progress.contentView addSubview:label];
    NSProgressIndicator *indicator = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(24, 28, 352, 16)];
    indicator.indeterminate = YES;
    [progress.contentView addSubview:indicator];
    [indicator startAnimation:nil];
    [progress center];
    [progress makeKeyAndOrderFront:nil];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            NSError *error = nil;
            NSURL *obb = [managed URLByAppendingPathComponent:file_name(specs[1])];
            BOOL ok = stage_inputs(selected, specs, managed, &error) && link_obb(obb, data, specs[1], &error);
            dispatch_async(dispatch_get_main_queue(), ^{
                [progress orderOut:nil];
                if (ok) completion([managed URLByAppendingPathComponent:file_name(specs[0])], nil);
                else completion(nil, error ?: input_error(@"The original game files could not be installed."));
            });
        }
    });
}
