/* SPDX-License-Identifier: GPL-2.0-or-later */
// Exercise the real picker delegate and staging transaction without opening UI.
#import "game-inputs.m"
#include <assert.h>

static NSURL *fixture(NSURL *directory, NSString *name, NSString *contents)
{
    NSURL *url = [directory URLByAppendingPathComponent:name];
    assert([contents writeToURL:url atomically:YES encoding:NSUTF8StringEncoding error:NULL]);
    return url;
}

int main(void)
{
    @autoreleasepool {
        NSFileManager *files = NSFileManager.defaultManager;
        NSURL *root = [files.temporaryDirectory URLByAppendingPathComponent:NSUUID.UUID.UUIDString isDirectory:YES];
        assert([files createDirectoryAtURL:root withIntermediateDirectories:NO attributes:nil error:NULL]);
        NSURL *managed = [root URLByAppendingPathComponent:@"managed" isDirectory:YES];
        NSURL *staging = [root URLByAppendingPathComponent:@".game-inputs-staging" isDirectory:YES];
        NSArray *specs = @[
            @{@"Description": @"SHUTTLE 26.11.1 APK", @"Name": @"shuttle.apk", @"Size": @3,
              @"SHA256": @"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"},
            @{@"Description": @"SHUTTLE 460.9 expansion file (OBB)", @"Name": @"main.460.test.obb", @"Size": @5,
              @"SHA256": @"2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824"},
        ];
        NSURL *apk = fixture(root, @"download.apk", @"abc");
        NSURL *truncated = fixture(root, @"truncated.obb", @"no");
        NSURL *wrong = fixture(root, @"wrong.obb", @"wrong");
        NSURL *correct = fixture(root, @"renamed.obb", @"hello");
        ShuttleInputPickerDelegate *picker = [ShuttleInputPickerDelegate new];
        picker.spec = specs[1];
        NSError *error = nil;
        // Picking an OBB must not reject older releases before reading the contents.
        assert([picker panel:picker validateURL:truncated error:&error] && !error);
        assert(![picker panel:picker validateURL:root error:&error]);
        error = nil;
        assert([picker panel:picker validateURL:correct error:&error] && !error);

        // A same-size OBB must still pass SHA-256. Leave live data untouched on failure.
        assert([files createDirectoryAtURL:managed withIntermediateDirectories:NO attributes:nil error:NULL]);
        NSURL *sentinel = fixture(managed, @"old-content", @"keep");
        assert([files createDirectoryAtURL:staging withIntermediateDirectories:NO attributes:nil error:NULL]);
        fixture(staging, @"incomplete-copy", @"interrupted import");
        NSUInteger reselect = NSNotFound;
        assert(!stage_inputs(@[apk, truncated], specs, managed, &reselect, &error));
        assert(reselect == 1 && [error.localizedDescription containsString:@"SHA-256"]);
        assert([files fileExistsAtPath:sentinel.path]);
        error = nil;
        assert(!stage_inputs(@[apk, wrong], specs, managed, &reselect, &error));
        assert(reselect == 1 && [error.localizedDescription containsString:@"SHA-256"]);
        assert([files fileExistsAtPath:sentinel.path]);
        assert(![files fileExistsAtPath:staging.path]);

        error = nil;
        reselect = NSNotFound;
        assert(stage_inputs(@[apk, correct], specs, managed, &reselect, &error));
        assert(reselect == NSNotFound && !error);
        assert(![files fileExistsAtPath:sentinel.path]);
        assert(game_files(managed, specs));
        NSURL *obb = [managed URLByAppendingPathComponent:file_name(specs[1])];
        assert(link_obb(obb, root, specs[1], &error));
        NSURL *runtime = [[root URLByAppendingPathComponent:obbDirectory] URLByAppendingPathComponent:obb.lastPathComponent];
        assert([[[NSString alloc] initWithContentsOfURL:runtime encoding:NSUTF8StringEncoding error:NULL] isEqual:@"hello"]);
        // The bundled edition can keep both assets before a host-only update replaces it.
        NSURL *bundle = [root URLByAppendingPathComponent:@"bundle" isDirectory:YES];
        assert([files createDirectoryAtURL:bundle withIntermediateDirectories:NO attributes:nil error:NULL]);
        assert([specs writeToURL:[bundle URLByAppendingPathComponent:@"GameInputs.plist"] error:NULL]);
        fixture(bundle, file_name(specs[0]), @"abc");
        fixture(bundle, file_name(specs[1]), @"wrong");
        assert(!shuttle_preserve_bundled_inputs(bundle, root));
        assert(!game_files(managed_directory(root), specs));
        fixture(bundle, file_name(specs[1]), @"hello");
        assert(shuttle_preserve_bundled_inputs(bundle, root));
        assert(game_files(managed_directory(root), specs));
        NSURL *cached = managed_directory(root);
        NSURL *cachedOBB = fixture(cached, file_name(specs[1]), @"wrong");
        assert(shuttle_preserve_bundled_inputs(bundle, root));
        assert(verify_input(cachedOBB, specs[1], &error));
        NSURL *cachedAPK = fixture(cached, file_name(specs[0]), @"bad");
        fixture(bundle, file_name(specs[0]), @"xyz");
        assert(!shuttle_preserve_bundled_inputs(bundle, root));
        assert([[[NSString alloc] initWithContentsOfURL:cachedAPK encoding:NSUTF8StringEncoding error:NULL] isEqual:@"bad"]);
        assert(verify_input(cachedOBB, specs[1], &error));
        assert([files removeItemAtURL:bundle error:NULL]);
        assert([files removeItemAtURL:root error:NULL]);
        puts("Mac game input picker and atomic staging tests passed");
    }
    return 0;
}
