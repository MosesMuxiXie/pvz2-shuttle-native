/* SPDX-License-Identifier: GPL-2.0-or-later */
#import <AppKit/AppKit.h>
#import <CommonCrypto/CommonDigest.h>
#import "game-inputs.h"
#include <errno.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static NSString *const obbDirectory = @"sdcard/Android/obb/com.ea.game.pvz2_shu";
static NSString *const inputErrorDomain = @"org.pvz2shuttle.originalnative.inputs";
static const NSInteger inputSelectionError = 2;

static NSError *input_error(NSString *message)
{
    return [NSError errorWithDomain:inputErrorDomain code:1
                          userInfo:@{NSLocalizedDescriptionKey: message}];
}

static NSError *selection_error(NSString *message, NSDictionary *spec)
{
    return [NSError errorWithDomain:inputErrorDomain code:inputSelectionError userInfo:@{
        NSLocalizedDescriptionKey: message,
        NSLocalizedRecoverySuggestionErrorKey: [NSString stringWithFormat:
            @"Choose the complete %@ from your Android installation. Extract any download archive first.",
            spec[@"Description"]]
    }];
}

static NSString *file_name(NSDictionary *spec)
{
    return spec[@"Name"];
}

static BOOL validate_selection(NSURL *file, NSDictionary *spec, NSError **error)
{
    struct stat info;
    if (file.isFileURL && stat(file.fileSystemRepresentation, &info) == 0 && S_ISREG(info.st_mode)) {
        if (info.st_size == [spec[@"Size"] longLongValue]) return YES;
        if (error) {
            NSNumberFormatter *format = [NSNumberFormatter new];
            format.numberStyle = NSNumberFormatterDecimalStyle;
            *error = selection_error([NSString stringWithFormat:
                @"%@ is %@ bytes. The %@ must be %@ bytes.", file.lastPathComponent,
                [format stringFromNumber:@(info.st_size)], spec[@"Description"],
                [format stringFromNumber:spec[@"Size"]]], spec);
        }
    } else if (error) {
        *error = selection_error([NSString stringWithFormat:@"Cannot read %@ as a file.",
            file.lastPathComponent ?: @"the selection"], spec);
    }
    return NO;
}

static BOOL verify_input(NSURL *file, NSDictionary *spec, NSError **error)
{
    if (!validate_selection(file, spec, error)) return NO;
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
    [handle closeAndReturnError:NULL];
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256_Final(digest, &hash);
    NSMutableString *hex = [NSMutableString stringWithCapacity:2 * sizeof digest];
    for (size_t i = 0; i < sizeof digest; ++i) [hex appendFormat:@"%02x", digest[i]];
    if (ok && size == [spec[@"Size"] unsignedLongLongValue] && [hex isEqual:spec[@"SHA256"]]) return YES;
    if (!*error) {
        *error = selection_error([NSString stringWithFormat:
            @"%@ does not match the expected SHA-256 for %@.",
            file.lastPathComponent, spec[@"Description"]], spec);
    }
    return NO;
}

static NSURL *game_files(NSURL *directory, NSArray<NSDictionary *> *specs)
{
    for (NSDictionary *spec in specs) {
        if (!validate_selection([directory URLByAppendingPathComponent:file_name(spec)], spec, NULL)) return nil;
    }
    return [directory URLByAppendingPathComponent:file_name(specs[0])];
}

static BOOL link_obb(NSURL *source, NSURL *data, NSDictionary *spec, NSError **error)
{
    NSFileManager *files = NSFileManager.defaultManager;
    NSURL *directory = [data URLByAppendingPathComponent:obbDirectory isDirectory:YES];
    if (![files createDirectoryAtURL:directory withIntermediateDirectories:YES attributes:nil error:error]) return NO;
    NSURL *target = [directory URLByAppendingPathComponent:source.lastPathComponent];
    NSString *old = [files destinationOfSymbolicLinkAtPath:target.path error:NULL];
    if ([old isEqual:source.path]) return YES;
    // Keep an OBB that is already in use as a regular file if its bytes match.
    if (!old && [files fileExistsAtPath:target.path]) return verify_input(target, spec, error);
    NSURL *temporary = [directory URLByAppendingPathComponent:[@"obb-link-" stringByAppendingString:NSUUID.UUID.UUIDString]];
    if (![files createSymbolicLinkAtURL:temporary withDestinationURL:source error:error]) return NO;
    if (rename(temporary.fileSystemRepresentation, target.fileSystemRepresentation) == 0) return YES;
    *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:errno userInfo:nil];
    [files removeItemAtURL:temporary error:NULL];
    return NO;
}

static BOOL stage_inputs(NSArray<NSURL *> *selected, NSArray<NSDictionary *> *specs, NSURL *managed,
                         NSUInteger *reselect, NSError **error)
{
    NSFileManager *files = NSFileManager.defaultManager;
    // The caller holds the application data lock. Reclaim an interrupted import before retrying.
    NSURL *staging = [managed.URLByDeletingLastPathComponent URLByAppendingPathComponent:
        @".game-inputs-staging" isDirectory:YES];
    struct stat existing;
    if (lstat(staging.fileSystemRepresentation, &existing) == 0 &&
        ![files removeItemAtURL:staging error:error]) return NO;
    if (![files createDirectoryAtURL:staging withIntermediateDirectories:NO attributes:nil error:error]) return NO;

    BOOL ok = YES;
    for (NSUInteger i = 0; i < specs.count; ++i) {
        NSDictionary *spec = specs[i];
        NSURL *source = selected[i];
        NSURL *destination = [staging URLByAppendingPathComponent:file_name(spec)];
        if (!validate_selection(source, spec, error)
            || ![files copyItemAtURL:source toURL:destination error:error]
            || !verify_input(destination, spec, error)) {
            if ([(*error).domain isEqual:inputErrorDomain] && (*error).code == inputSelectionError) {
                *reselect = i;
            }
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
    [files removeItemAtURL:staging error:NULL];
    return ok;
}

@interface ShuttleInputPickerDelegate : NSObject <NSOpenSavePanelDelegate>
@property (nonatomic, copy) NSDictionary *spec;
@end

@implementation ShuttleInputPickerDelegate
- (BOOL)panel:(id)sender validateURL:(NSURL *)url error:(NSError **)error
{
    return validate_selection(url.URLByResolvingSymlinksInPath, self.spec, error);
}
@end

static NSURL *select_input(NSDictionary *spec, NSURL *directory)
{
    __attribute__((objc_precise_lifetime)) ShuttleInputPickerDelegate *delegate = [ShuttleInputPickerDelegate new];
    delegate.spec = spec;
    NSOpenPanel *panel = NSOpenPanel.openPanel;
    panel.delegate = delegate;
    panel.title = [@"Select " stringByAppendingString:spec[@"Description"]];
    panel.prompt = @"Select";
    panel.directoryURL = directory;
    panel.canChooseFiles = YES;
    panel.canChooseDirectories = NO;
    panel.allowsMultipleSelection = NO;
    NSModalResponse response = [panel runModal];
    panel.delegate = nil;
    return response == NSModalResponseOK ? panel.URL.URLByResolvingSymlinksInPath : nil;
}

static void import_inputs(NSMutableArray<NSURL *> *selected, NSArray<NSDictionary *> *specs,
                          NSURL *managed, NSURL *data, void (^completion)(NSURL *, NSError *))
{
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
            NSUInteger reselect = NSNotFound;
            BOOL ok = stage_inputs(selected, specs, managed, &reselect, &error)
                && link_obb(obb, data, specs[1], &error);
            dispatch_async(dispatch_get_main_queue(), ^{
                [progress orderOut:nil];
                if (ok) {
                    completion([managed URLByAppendingPathComponent:file_name(specs[0])], nil);
                    return;
                }
                if (reselect == NSNotFound) {
                    completion(nil, error ?: input_error(@"The original game files could not be installed."));
                    return;
                }

                NSAlert *retry = [NSAlert new];
                retry.alertStyle = NSAlertStyleWarning;
                retry.messageText = error.localizedDescription;
                retry.informativeText = error.localizedRecoverySuggestion;
                [retry addButtonWithTitle:@"Choose Another File"];
                [retry addButtonWithTitle:@"Cancel"];
                NSURL *replacement = [retry runModal] == NSAlertFirstButtonReturn
                    ? select_input(specs[reselect], selected[reselect].URLByDeletingLastPathComponent) : nil;
                if (!replacement) {
                    completion(nil, nil);
                    return;
                }
                selected[reselect] = replacement;
                import_inputs(selected, specs, managed, data, completion);
            });
        }
    });
}

static NSURL *managed_directory(NSURL *data)
{
    // Keep inputs imported by desktop versions since r3.
    return [data URLByAppendingPathComponent:@"game-inputs-26.10.1" isDirectory:YES];
}

BOOL shuttle_preserve_bundled_inputs(NSURL *resources, NSURL *data)
{
    NSArray<NSDictionary *> *specs = [NSArray arrayWithContentsOfURL:
        [resources URLByAppendingPathComponent:@"GameInputs.plist"]];
    if (specs.count != 2) return NO;
    NSURL *managed = managed_directory(data);
    // The update replaces the bundle. Size alone cannot establish that the
    // copy left behind is usable. Hash it here on the download worker.
    NSError *error = nil;
    if (verify_input([managed URLByAppendingPathComponent:file_name(specs[0])], specs[0], &error) &&
        verify_input([managed URLByAppendingPathComponent:file_name(specs[1])], specs[1], &error)) return YES;
    NSMutableArray<NSURL *> *selected = [NSMutableArray arrayWithCapacity:specs.count];
    for (NSDictionary *spec in specs) {
        [selected addObject:[resources URLByAppendingPathComponent:file_name(spec)]];
    }
    error = nil;
    NSUInteger reselect = NSNotFound;
    return stage_inputs(selected, specs, managed, &reselect, &error);
}

void shuttle_game_inputs(NSURL *resources, NSURL *data, BOOL allowPicker,
                         void (^completion)(NSURL *apk, NSError *error))
{
    NSURL *manifest = [resources URLByAppendingPathComponent:@"GameInputs.plist"];
    NSArray<NSDictionary *> *specs = [NSArray arrayWithContentsOfURL:manifest];
    if (specs.count != 2) {
        completion(nil, input_error(@"The application has no game file manifest."));
        return;
    }

    NSURL *managed = managed_directory(data);
    NSURL *directory = [NSBundle.mainBundle.infoDictionary[@"ShuttlePublicBuild"] boolValue] ? managed : resources;
    NSURL *apk = game_files(directory, specs);
    if (apk) {
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
            NSError *error = nil;
            NSURL *obb = [directory URLByAppendingPathComponent:file_name(specs[1])];
            BOOL linked = link_obb(obb, data, specs[1], &error);
            dispatch_async(dispatch_get_main_queue(), ^{
                if (linked) completion(apk, nil);
                else completion(nil, error ?: input_error(@"The original OBB folder could not be prepared."));
            });
        });
        return;
    }
    if (![directory isEqual:managed]) {
        completion(nil, input_error(@"This development application is missing its bundled game files."));
        return;
    }

    if (!allowPicker) { completion(nil, nil); return; }

    NSAlert *instructions = [NSAlert new];
    instructions.messageText = @"Set up PvZ 2 SHUTTLE";
    instructions.informativeText = @"Select the original 26.11.1 Android APK and the 460.9 OBB. "
        "Several OBB versions use the same main.460 filename. Choose the extracted files. "
        "Application Support needs about 2.2 GB of free space for the verified copies.";
    [instructions addButtonWithTitle:@"Select Game Files"];
    [instructions addButtonWithTitle:@"Cancel"];
    if ([instructions runModal] != NSAlertFirstButtonReturn) {
        completion(nil, nil);
        return;
    }

    NSMutableArray<NSURL *> *selected = [NSMutableArray arrayWithCapacity:specs.count];
    for (NSDictionary *spec in specs) {
        NSURL *file = select_input(spec, selected.lastObject.URLByDeletingLastPathComponent);
        if (!file) {
            completion(nil, nil);
            return;
        }
        [selected addObject:file];
    }
    import_inputs(selected, specs, managed, data, completion);
}
