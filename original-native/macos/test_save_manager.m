/* SPDX-License-Identifier: GPL-3.0-or-later */
#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

/* Supply the selection and confirmation without opening windows. */
@interface TestOpenPanel : NSObject
@property(copy) NSString *title;
@property(copy) NSArray<UTType *> *allowedContentTypes;
@property(strong) NSURL *URL;
+ (instancetype)openPanel;
- (NSModalResponse)runModal;
@end

static TestOpenPanel *testPanel;

@implementation TestOpenPanel
+ (instancetype)openPanel { return testPanel; }
- (NSModalResponse)runModal { return NSModalResponseOK; }
@end

@interface TestAlert : NSObject
@property NSAlertStyle alertStyle;
@property(copy) NSString *messageText;
@property(copy) NSString *informativeText;
- (void)addButtonWithTitle:(NSString *)title;
- (NSModalResponse)runModal;
@end

@implementation TestAlert
- (void)addButtonWithTitle:(NSString *)title { (void)title; }
- (NSModalResponse)runModal { return NSAlertSecondButtonReturn; }
@end

#define NSOpenPanel TestOpenPanel
#define NSAlert TestAlert
#import "save-manager.m"
#undef NSAlert
#undef NSOpenPanel

static NSData *profile(char name)
{
    unsigned char bytes[] = "RTON\1\0\0\0"
        "\x81\x07" "objects\x86\xfd\x01\x85"
        "\x81\x08" "objclass\x81\x0a" "PlayerInfo"
        "\x81\x07" "objdata\x85\x81\x04" "name\x81\x01" "X"
        "\xff\xff\xfe\xff" "DONE";
    bytes[sizeof bytes - 10] = name;
    return [NSData dataWithBytes:bytes length:sizeof bytes - 1];
}

static void expect_save(NSURL *path, NSData *expected)
{
    NSCAssert([[NSData dataWithContentsOfURL:path] isEqualToData:expected],
              @"Unexpected save contents at %@", path.path);
}

static void expect_failed_restore(NSURL *directory, NSURL *active, NSURL *previous,
                                  NSData *current, NSData *older)
{
    NSError *error = nil;
    NSCAssert(!restore(directory, active, &error) && error, @"Restore should have failed");
    expect_save(active, current);
    expect_save(previous, older);
    NSArray *entries = [NSFileManager.defaultManager contentsOfDirectoryAtPath:directory.path error:NULL];
    NSCAssert(entries.count == 2, @"Unexpected files left in the save directory: %@", entries);
}

int main(void)
{
    @autoreleasepool {
        NSFileManager *files = NSFileManager.defaultManager;
        NSURL *temp = [NSURL fileURLWithPath:NSTemporaryDirectory() isDirectory:YES];
        NSURL *root = [temp URLByAppendingPathComponent:NSUUID.UUID.UUIDString isDirectory:YES];
        NSURL *directory = [root URLByAppendingPathComponent:@"saves" isDirectory:YES];
        NSURL *active = [directory URLByAppendingPathComponent:@"pp.dat"];
        NSURL *previous = [directory URLByAppendingPathComponent:@"pp.before-import.dat"];
        NSURL *source = [root URLByAppendingPathComponent:@"android.bak"];
        NSData *incoming = profile('I');
        NSData *current = profile('C');
        NSData *older = profile('O');
        NSData *invalid = [@"Invalid backup" dataUsingEncoding:NSUTF8StringEncoding];
        testPanel = [TestOpenPanel new];
        testPanel.URL = source;

        @try {
            NSCAssert([files createDirectoryAtURL:directory withIntermediateDirectories:YES
                                       attributes:nil error:NULL], @"Could not create test directory");
            NSCAssert([current writeToURL:active atomically:NO], @"Could not create current fixture");
            NSCAssert([older writeToURL:previous atomically:NO], @"Could not create previous fixture");
            NSCAssert([invalid writeToURL:source atomically:NO], @"Could not create invalid fixture");
            expect_failed_restore(directory, active, previous, current, older);

            NSCAssert([incoming writeToURL:source atomically:NO], @"Could not create backup fixture");
            NSCAssert(shuttle_player_save(incoming.bytes, incoming.length), @"Backup fixture must be valid RTON");
            for (NSURL *locked in @[active, previous]) {
                NSCAssert(chflags(locked.fileSystemRepresentation, UF_IMMUTABLE) == 0,
                          @"Could not lock test file %@", locked.path);
                expect_failed_restore(directory, active, previous, current, older);
                NSCAssert(chflags(locked.fileSystemRepresentation, 0) == 0,
                          @"Could not unlock test file %@", locked.path);
            }

            NSError *error = nil;
            NSCAssert(restore(directory, active, &error), @"Valid .bak restore failed: %@", error);
            NSCAssert([testPanel.allowedContentTypes containsObject:[UTType typeWithFilenameExtension:@"bak"]],
                      @"The restore panel must allow .bak files");
            expect_save(active, incoming);
            expect_save(previous, current);
        } @finally {
            chflags(active.fileSystemRepresentation, 0);
            chflags(previous.fileSystemRepresentation, 0);
            [files removeItemAtURL:root error:NULL];
        }
        puts("macOS save import tests passed");
    }
}
