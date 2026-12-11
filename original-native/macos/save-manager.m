/* SPDX-License-Identifier: GPL-3.0-or-later */
#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import "save-manager.h"
#include "../save-profile.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static NSString *local(NSString *english, NSString *chinese)
{
    return [NSLocale.preferredLanguages.firstObject hasPrefix:@"zh"] ? chinese : english;
}

static NSError *save_error(NSString *message)
{
    return [NSError errorWithDomain:@"org.pvz2shuttle.originalnative.saves" code:1
                          userInfo:@{NSLocalizedDescriptionKey: message}];
}

static void notice(NSString *message, NSAlertStyle style)
{
    NSAlert *alert = [NSAlert new];
    alert.alertStyle = style;
    alert.messageText = local(@"SHUTTLE Save Management", @"SHUTTLE 存档管理");
    alert.informativeText = message;
    [alert runModal];
}

static NSData *read_save(NSURL *url, NSError **error)
{
    int fd = open(url.fileSystemRepresentation, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) {
        *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:errno userInfo:nil];
        return nil;
    }
    NSFileHandle *handle = [[NSFileHandle alloc] initWithFileDescriptor:fd closeOnDealloc:YES];
    struct stat info;
    if (fstat(fd, &info) == 0 && S_ISREG(info.st_mode) && info.st_size > 0 && info.st_size <= SHUTTLE_MAX_SAVE_SIZE) {
        NSData *bytes = [handle readDataUpToLength:(NSUInteger)info.st_size + 1 error:error];
        if (bytes.length == (NSUInteger)info.st_size) return bytes;
    }
    if (!*error) *error = save_error(local(@"The selected file could not be read as a save.", @"无法读取所选存档。"));
    return nil;
}

static BOOL restore(NSURL *directory, NSURL *active, NSError **error)
{
    NSOpenPanel *panel = NSOpenPanel.openPanel;
    panel.title = local(@"Restore an Android save", @"恢复安卓存档");
    panel.allowedContentTypes = @[[UTType typeWithFilenameExtension:@"dat"],
                                  [UTType typeWithFilenameExtension:@"bak"]];
    if ([panel runModal] != NSModalResponseOK) return NO;

    NSData *incoming = read_save(panel.URL, error);
    if (!incoming) return NO;
    if (!shuttle_player_save(incoming.bytes, incoming.length)) {
        *error = save_error(local(@"Choose a valid SHUTTLE Android player save or backup.",
                                  @"请选择有效的 SHUTTLE 安卓存档或备份。"));
        return NO;
    }

    if (![NSFileManager.defaultManager createDirectoryAtURL:directory withIntermediateDirectories:YES
                                                 attributes:nil error:error]) return NO;
    NSError *currentError = nil;
    NSData *current = read_save(active, &currentError);
    if (current) {
        NSAlert *confirm = [NSAlert new];
        confirm.messageText = local(@"Replace the current save?", @"替换当前存档？");
        confirm.informativeText = local(@"The current save will be kept as pp.before-import.dat.",
                                        @"当前存档将保留为 pp.before-import.dat。");
        [confirm addButtonWithTitle:local(@"Cancel", @"取消")];
        [confirm addButtonWithTitle:local(@"Restore and Play", @"恢复并启动游戏")];
        if ([confirm runModal] != NSAlertSecondButtonReturn) return NO;
        NSURL *previous = [directory URLByAppendingPathComponent:@"pp.before-import.dat"];
        NSURL *staged = [directory URLByAppendingPathComponent:
            [@"pp.restore-" stringByAppendingString:NSUUID.UUID.UUIDString]];
        if (![incoming writeToURL:staged options:NSDataWritingWithoutOverwriting error:error]) return NO;
        const char *temporary = staged.fileSystemRepresentation;
        const char *destination = active.fileSystemRepresentation;
        if (renamex_np(temporary, destination, RENAME_SWAP) != 0) {
            *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:errno userInfo:nil];
            unlink(temporary);
            return NO;
        }
        if (rename(temporary, previous.fileSystemRepresentation) == 0) return YES;
        int failure = errno;
        if (renamex_np(temporary, destination, RENAME_SWAP) == 0)
            unlink(temporary);
        else
            failure = errno;  /* The staged path retains the original save. */
        *error = [NSError errorWithDomain:NSPOSIXErrorDomain code:failure userInfo:nil];
        return NO;
    } else if (![currentError.domain isEqualToString:NSPOSIXErrorDomain] || currentError.code != ENOENT) {
        *error = currentError;
        return NO;
    }
    return [incoming writeToURL:active options:NSDataWritingAtomic error:error];
}

static void backup(NSURL *active, NSError **error)
{
    NSData *current = read_save(active, error);
    if (!current) {
        if ([(*error).domain isEqualToString:NSPOSIXErrorDomain] && (*error).code == ENOENT)
            *error = save_error(local(@"No game save was found.", @"未找到游戏存档。"));
        return;
    }
    NSSavePanel *panel = NSSavePanel.savePanel;
    panel.title = local(@"Back up the current save", @"备份当前存档");
    panel.allowedContentTypes = @[[UTType typeWithFilenameExtension:@"dat"]];
    panel.nameFieldStringValue = @"pp.dat";
    if ([panel runModal] == NSModalResponseOK &&
        [current writeToURL:panel.URL options:NSDataWritingAtomic error:error])
        notice(local(@"Save backed up.", @"存档备份完成。"), NSAlertStyleInformational);
}

void shuttle_manage_saves(NSURL *data)
{
    NSURL *directory = [data URLByAppendingPathComponent:
        @"sdcard/Android/data/com.ea.game.pvz2_shu/files/No_Backup" isDirectory:YES];
    NSURL *active = [directory URLByAppendingPathComponent:@"pp.dat"];
    for (;;) {
        NSAlert *alert = [NSAlert new];
        alert.messageText = local(@"SHUTTLE Save Management", @"SHUTTLE 存档管理");
        alert.informativeText = local(@"Back up your progress or restore an Android save or backup.",
                                      @"备份游戏进度，或恢复安卓存档或备份。");
        [alert addButtonWithTitle:local(@"Play", @"启动游戏")];
        [alert addButtonWithTitle:local(@"Restore Save", @"恢复存档")];
        [alert addButtonWithTitle:local(@"Back Up Save", @"备份存档")];
        NSModalResponse choice = [alert runModal];
        NSError *error = nil;
        if (choice == NSAlertSecondButtonReturn) {
            if (restore(directory, active, &error)) return;
        } else if (choice == NSAlertThirdButtonReturn) {
            backup(active, &error);
        } else {
            return;
        }
        if (error) notice(error.localizedDescription, NSAlertStyleWarning);
    }
}
