/* SPDX-License-Identifier: GPL-2.0-or-later */
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CATransaction.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/statvfs.h>
#include <sys/sysctl.h>
#include <mach/mach.h>
#include <time.h>
#include <unistd.h>
#include "../consent-host.h"
#include "../shuttle-session.h"
#include "../battle-keys.h"
#include "crash-report.h"
#include "husk-tl-pvz2.h"
#include "husk-tl-xmem.h"
#if defined(__x86_64__)
#include "husk-tl-x64.h"
#endif
#import "app-icon.h"
#import "game-inputs.h"
#import "launcher.h"
#import "save-manager.h"
#import "diagnostics.h"

void tl_audio_install(void);
const char *shuttle_startup_error(void);
#if defined(__x86_64__)
int shuttle_guest_failed(void);
#endif
static NSString *diagnosticPath;
static struct timespec diagnosticStarted;
void tl_log_line(const char *format, ...);

static uint64_t diagnostic_now_ns(void)
{
    struct timespec now = {0};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000000ull + (uint64_t)now.tv_nsec;
}

void shuttle_diagnostic_event(const char *name, const char *status, const char *detail)
{
    uint64_t elapsed = diagnosticStarted.tv_sec || diagnosticStarted.tv_nsec
        ? (diagnostic_now_ns() - ((uint64_t)diagnosticStarted.tv_sec * 1000000000ull + diagnosticStarted.tv_nsec)) / 1000000ull
        : 0;
    if (detail && *detail)
        tl_log_line("stage=%s status=%s elapsed_ms=%llu detail=%s", name, status,
                    (unsigned long long)elapsed, detail);
    else
        tl_log_line("stage=%s status=%s elapsed_ms=%llu", name, status, (unsigned long long)elapsed);
}

uint64_t shuttle_diagnostic_stage_begin(const char *name)
{
    uint64_t started = diagnostic_now_ns();
    shuttle_diagnostic_event(name, "begin", NULL);
    return started;
}

void shuttle_diagnostic_stage_end(const char *name, uint64_t started, const char *status, const char *detail)
{
    uint64_t now = diagnostic_now_ns();
    uint64_t elapsed = diagnosticStarted.tv_sec || diagnosticStarted.tv_nsec
        ? (now - ((uint64_t)diagnosticStarted.tv_sec * 1000000000ull + diagnosticStarted.tv_nsec)) / 1000000ull
        : 0;
    uint64_t duration = now >= started ? (now - started) / 1000000ull : 0;
    if (detail && *detail)
        tl_log_line("stage=%s status=%s duration_ms=%llu elapsed_ms=%llu detail=%s", name, status,
                    (unsigned long long)duration, (unsigned long long)elapsed, detail);
    else
        tl_log_line("stage=%s status=%s duration_ms=%llu elapsed_ms=%llu", name, status,
                    (unsigned long long)duration, (unsigned long long)elapsed);
}

static void log_volume_space(const char *label, const char *path)
{
    struct statvfs info;
    if (statvfs(path, &info) != 0) {
        tl_log_line("environment=disk_%s status=unavailable error=%d", label, errno);
        return;
    }
    unsigned long long block = info.f_frsize ? info.f_frsize : info.f_bsize;
    tl_log_line("environment=disk_%s free_mib=%llu total_mib=%llu", label,
                (unsigned long long)((block * info.f_bavail) >> 20),
                (unsigned long long)((block * info.f_blocks) >> 20));
}

static void log_environment(void)
{
    vm_size_t page_size = 0;
    vm_statistics64_data_t vm = {0};
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    host_page_size(mach_host_self(), &page_size);
    kern_return_t vm_status = host_statistics64(mach_host_self(), HOST_VM_INFO64,
                                                 (host_info64_t)&vm, &count);
    struct rusage usage = {0};
    int usage_status = getrusage(RUSAGE_SELF, &usage);
    tl_log_line("environment=processors:%lu active_processors:%lu page_size:%u "
                "physical_memory_mib:%llu available_memory_mib:%llu vm_status:%d "
                "process_peak_rss_mib:%llu rss_status:%d",
                (unsigned long)NSProcessInfo.processInfo.processorCount,
                (unsigned long)NSProcessInfo.processInfo.activeProcessorCount, page_size,
                (unsigned long long)(NSProcessInfo.processInfo.physicalMemory >> 20),
                (unsigned long long)(vm_status == KERN_SUCCESS
                    ? ((vm.free_count + vm.inactive_count + vm.speculative_count) * page_size) >> 20 : 0),
                vm_status, (unsigned long long)(usage_status == 0 ? usage.ru_maxrss >> 20 : 0), usage_status);
    id<MTLDevice> gpu = MTLCreateSystemDefaultDevice();
    if (gpu) tl_log_line("environment=gpu:%s", gpu.name.UTF8String ?: "unknown");
    NSScreen *screen = NSScreen.mainScreen;
    if (screen) tl_log_line("environment=display_points:%gx%g backing_scale:%g",
                            NSWidth(screen.frame), NSHeight(screen.frame), screen.backingScaleFactor);
    log_volume_space("home", NSHomeDirectory().fileSystemRepresentation);
    log_volume_space("application_bundle", NSBundle.mainBundle.bundleURL.fileSystemRepresentation);
    log_volume_space("temporary", NSTemporaryDirectory().fileSystemRepresentation);
}

void shuttle_diagnostic_telemetry(void)
{
    struct rusage usage = {0};
    int usage_status = getrusage(RUSAGE_SELF, &usage);
    vm_size_t page_size = 0;
    vm_statistics64_data_t vm = {0};
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    host_page_size(mach_host_self(), &page_size);
    kern_return_t vm_status = host_statistics64(mach_host_self(), HOST_VM_INFO64,
                                                 (host_info64_t)&vm, &count);
    unsigned long long available = vm_status == KERN_SUCCESS
        ? (unsigned long long)((vm.free_count + vm.inactive_count + vm.speculative_count) * page_size >> 20) : 0;
    tl_log_line("telemetry=runtime elapsed_ms=%llu process_peak_rss_mib=%llu "
                "system_available_memory_mib=%llu vm_status=%d rss_status=%d",
                (unsigned long long)(diagnostic_now_ns() -
                    ((uint64_t)diagnosticStarted.tv_sec * 1000000000ull + diagnosticStarted.tv_nsec)) / 1000000ull,
                (unsigned long long)(usage_status == 0 ? usage.ru_maxrss >> 20 : 0), available,
                vm_status, usage_status);
}

static NSString *system_string(const char *name)
{
    size_t length = 0;
    if (sysctlbyname(name, NULL, &length, NULL, 0) != 0 || !length) return @"unknown";
    char *value = malloc(length);
    if (!value) return @"unknown";
    NSString *result = sysctlbyname(name, value, &length, NULL, 0) == 0
        ? [NSString stringWithUTF8String:value] : nil;
    free(value);
    return result ?: @"unknown";
}

static void start_diagnostics(void)
{
    clock_gettime(CLOCK_MONOTONIC, &diagnosticStarted);
    NSString *folder = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Logs/PvZ2SHUTTLE-OriginalNative"];
    NSFileManager *files = NSFileManager.defaultManager;
    NSError *error = nil;
    if (![files createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions:@0700} error:&error]) {
        NSLog(@"Cannot create SHUTTLE logs: %@", error);
        return;
    }
    NSString *path = [folder stringByAppendingPathComponent:@"shuttle-startup.log"];
    NSString *previous = [folder stringByAppendingPathComponent:@"shuttle-startup.previous.log"];
    if ([files fileExistsAtPath:path] && rename(path.fileSystemRepresentation, previous.fileSystemRepresentation) != 0) {
        NSLog(@"Cannot preserve SHUTTLE log: %s", strerror(errno));
        return;
    }
    int fd = open(path.fileSystemRepresentation, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) { NSLog(@"Cannot open SHUTTLE log: %s", strerror(errno)); return; }
    fflush(stdout);
    fflush(stderr);
    if (dup2(fd, STDERR_FILENO) < 0 || dup2(fd, STDOUT_FILENO) < 0) {
        close(fd);
        return;
    }
    close(fd);
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    diagnosticPath = path;
    shuttle_session_start(folder.fileSystemRepresentation);
    int crashHandlers = shuttle_crash_install();
#if defined(__x86_64__)
    const char *architecture = "x86_64";
#else
    const char *architecture = "arm64";
#endif
    NSDictionary *info = NSBundle.mainBundle.infoDictionary;
    const char *release = [info[@"ShuttleReleaseTag"] UTF8String] ?: "development";
    const char *shortVersion = [info[@"CFBundleShortVersionString"] UTF8String] ?: "unknown";
    const char *buildVersion = [info[@"CFBundleVersion"] UTF8String] ?: "unknown";
    const char *buildType = [info[@"ShuttlePublicBuild"] boolValue] ? "standard" : (strstr(shortVersion, "dev") ? "development" : "offline");
    NSString *osBuild = system_string("kern.osversion");
    NSString *model = system_string("hw.model");
    NSString *cpu = system_string("machdep.cpu.brand_string");
    fprintf(stderr, "SHUTTLE diagnostics-2 session started %s\n"
        "release=%s build_type=%s version=%s build=%s bundle=%s architecture=%s OS=%s OS_build=%s "
        "model=%s CPU=%s physical_memory=%llu MiB pid=%d crash_handlers=%d/4\n",
        NSDate.date.description.UTF8String, release, buildType, shortVersion, buildVersion,
        NSBundle.mainBundle.bundleIdentifier.UTF8String ?: "unknown", architecture,
        NSProcessInfo.processInfo.operatingSystemVersionString.UTF8String,
        osBuild.UTF8String, model.UTF8String, cpu.UTF8String,
        (unsigned long long)(NSProcessInfo.processInfo.physicalMemory >> 20), getpid(), crashHandlers);
    shuttle_diagnostic_event("01-launcher", "ok", "log_initialized=true");
    uint64_t environment = shuttle_diagnostic_stage_begin("02-environment");
    log_environment();
    shuttle_diagnostic_stage_end("02-environment", environment, "ok", NULL);
}

void tl_log_line(const char *format, ...)
{
    char line[1024];
    va_list args;
    va_start(args, format);
    int count = vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (count < 0) {
        fputs("LOG-001: diagnostic formatting failed\n", stderr);
        return;
    }
    if (!shuttle_diagnostic_line(line)) return;
    size_t length = (size_t)count < sizeof line ? (size_t)count : sizeof line - 1;
    while (length && (line[length-1] == '\r' || line[length-1] == '\n')) --length;
    if (!length) return;
    flockfile(stderr);
    if (fwrite(line, 1, length, stderr) != length || fputc('\n', stderr) == EOF || fflush(stderr)) {
        static const char fallback[] = "LOG-001: diagnostic output failed\n";
        (void)write(STDERR_FILENO, fallback, sizeof fallback - 1);
    }
    funlockfile(stderr);
}
static const int width = 1280, height = 720;
static BOOL ready;

#if defined(__x86_64__)
// Only the Metal backend can present directly to a CAMetalLayer. Create it on
// the AppKit thread after EGL chooses Metal, before ANGLE creates the surface.
void *shuttle_intel_metal_layer(void *native)
{
    CALayer *container = (__bridge CALayer *)native;
    __block CAMetalLayer *metal;
    void (^attach)(void) = ^{
        if ([container.sublayers.firstObject isKindOfClass:CAMetalLayer.class]) {
            metal = (CAMetalLayer *)container.sublayers.firstObject;
            return;
        }
        metal = [CAMetalLayer layer];
        metal.device = MTLCreateSystemDefaultDevice();
        metal.pixelFormat = MTLPixelFormatRGBA8Unorm;
        metal.framebufferOnly = YES;
        metal.frame = container.bounds;
        metal.drawableSize = CGSizeMake(width, height);
        [container addSublayer:metal];
    };
    if (NSThread.isMainThread) attach();
    else dispatch_sync(dispatch_get_main_queue(), attach);
    return (__bridge void *)metal;
}
#endif

static NSString *local(NSString *english, NSString *chinese)
{
    return [NSLocale.preferredLanguages.firstObject hasPrefix:@"zh"] ? chinese : english;
}

@interface ShuttleSurface : NSView
@property(strong) CALayer *presentationLayer;
@property BOOL mouseHeld;
@property NSInteger shortcutKey;
@property NSPoint lastTouch;
- (void)cancelInput;
- (void)updateDrawableSize;
@end
@implementation ShuttleSurface
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (void)updateDrawableSize
{
    CALayer *layer = self.presentationLayer;
    if (!layer) return;
    // The guest and touch coordinates stay at 1280x720. Scale the presented
    // layer, never the EGL back buffer, even when AppKit constrains the window.
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    layer.contentsScale = 1;
    layer.bounds = CGRectMake(0, 0, width, height);
    layer.position = CGPointMake(NSMidX(self.bounds), NSMidY(self.bounds));
    layer.affineTransform = CGAffineTransformMakeScale(NSWidth(self.bounds) / width, NSHeight(self.bounds) / height);
    if ([layer isKindOfClass:CAMetalLayer.class])
        ((CAMetalLayer *)layer).drawableSize = CGSizeMake(width, height);
    [CATransaction commit];
}
- (void)setFrameSize:(NSSize)size
{
    [super setFrameSize:size];
    [self updateDrawableSize];
}
- (void)viewDidChangeBackingProperties
{
    [super viewDidChangeBackingProperties];
    [self updateDrawableSize];
}
- (BOOL)resignFirstResponder
{
    [self cancelInput];
    return [super resignFirstResponder];
}
- (NSPoint)gamePoint:(NSPoint)windowPoint
{
    NSPoint point = [self convertPoint:windowPoint fromView:nil];
    return NSMakePoint(point.x * width / NSWidth(self.bounds), point.y * height / NSHeight(self.bounds));
}
- (void)sendTouch:(int)phase point:(NSPoint)point
{
    self.lastTouch = point;
    tl_pvz2_touch(phase, 0, point.x, point.y);
}
- (void)cancelInput
{
    if (!ready) return;
    if (self.mouseHeld || self.shortcutKey) [self sendTouch:4 point:self.lastTouch];
    self.mouseHeld = NO;
    self.shortcutKey = 0;
    if (tl_pvz2_keyboard_showing()) tl_pvz2_keyboard_dismissed();
}
- (void)mouseDown:(NSEvent *)event
{
    if (!ready || self.mouseHeld || self.shortcutKey || shuttle_consent_visible()) return;
    if (tl_pvz2_keyboard_showing()) tl_pvz2_keyboard_dismissed();
    self.mouseHeld = YES;
    [self sendTouch:0 point:[self gamePoint:event.locationInWindow]];
}
- (void)mouseDragged:(NSEvent *)event
{
    if (self.mouseHeld) [self sendTouch:1 point:[self gamePoint:event.locationInWindow]];
}
- (void)mouseUp:(NSEvent *)event
{
    if (!self.mouseHeld) return;
    self.mouseHeld = NO;
    [self sendTouch:3 point:[self gamePoint:event.locationInWindow]];
}
#include "battle-input.inc"
- (void)keyDown:(NSEvent *)event
{
    if (!ready || shuttle_consent_visible()) return;
    if (event.keyCode == kVK_Escape) {
        if (event.isARepeat) return;
        if (tl_pvz2_keyboard_showing()) tl_pvz2_keyboard_dismissed();
        else tl_pvz2_request_escape();
        return;
    }
    if (!tl_pvz2_keyboard_showing()) {
        [self shortcut:event];
        return;
    }
    if (event.keyCode == kVK_Delete) { tl_pvz2_text_action(3, ""); return; }
    if (event.keyCode == kVK_Return || event.keyCode == kVK_ANSI_KeypadEnter) {
        tl_pvz2_keyboard_dismissed();
        tl_pvz2_key(66, 1);
        tl_pvz2_key(66, 0);
        return;
    }
    NSString *entered = event.characters;
    if (entered.length && [entered characterAtIndex:0] >= 0x20 && [entered characterAtIndex:0] != 0x7f &&
        !(event.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)))
        tl_pvz2_text_action(0, entered.UTF8String);
}
@end

static void fail(NSString *message)
{
    NSAlert *alert = [NSAlert new];
    alert.messageText = @"PvZ 2 SHUTTLE";
    shuttle_session_end(1);
    fprintf(stderr, "SHUTTLE fatal: %s\n", message.UTF8String);
    alert.informativeText = diagnosticPath
        ? [message stringByAppendingFormat:@"\n\n%@\n%@",
            local(@"Diagnostic log:", @"诊断日志："), diagnosticPath] : message;
    [alert addButtonWithTitle:local(@"OK", @"确定")];
    if (diagnosticPath) [alert addButtonWithTitle:local(@"Show Log", @"显示日志")];
    if ([alert runModal] == NSAlertSecondButtonReturn && diagnosticPath)
        [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[[NSURL fileURLWithPath:diagnosticPath]]];
    [NSApp terminate:nil];
}

@interface ShuttleApplication : NSObject <NSApplicationDelegate, NSWindowDelegate>
@property(strong) NSWindow *window;
@property(strong) ShuttleSurface *surface;
@property BOOL launching;
@property BOOL importing;
@property BOOL restarting;
@property BOOL pendingQuit;
@property BOOL workerDone;
@property(strong) NSTextField *loading;
@property(strong) NSTimer *startupTimer;
@property(strong) NSTimer *telemetryTimer;
@property BOOL firstFrameLogged;
@end
@implementation ShuttleApplication
- (void)installMenu
{
    NSMenu *main = [NSMenu new];
    NSMenuItem *app = [NSMenuItem new];
    app.submenu = [NSMenu new];
    [main addItem:app];
    NSMenuItem *saves = [app.submenu addItemWithTitle:local(@"Save Management…", @"存档管理…")
                                              action:@selector(openSaveManager:) keyEquivalent:@""];
    saves.target = self;
    NSMenuItem *window = [[NSMenuItem alloc] initWithTitle:local(@"Window", @"窗口")
                                                   action:nil keyEquivalent:@""];
    window.submenu = [NSMenu new];
    NSMenuItem *fullScreen = [window.submenu addItemWithTitle:local(@"Enter Full Screen", @"进入全屏")
                                                       action:@selector(toggleFullScreen:)
                                                keyEquivalent:@"f"];
    fullScreen.keyEquivalentModifierMask = NSEventModifierFlagControl | NSEventModifierFlagCommand;
    [main addItem:window];
    [app.submenu addItem:[NSMenuItem separatorItem]];
    [app.submenu addItemWithTitle:local(@"Quit PvZ 2 SHUTTLE", @"退出 PvZ 2 SHUTTLE")
                          action:@selector(terminate:) keyEquivalent:@"q"];
    NSApp.mainMenu = main;
}
- (BOOL)validateMenuItem:(NSMenuItem *)item
{
    if (item.action != @selector(openSaveManager:)) return YES;
    return ready && !self.restarting && !shuttle_consent_visible() && !tl_pvz2_keyboard_showing();
}
- (void)openSaveManager:(id)sender
{
    NSAlert *alert = [NSAlert new];
    alert.messageText = local(@"Restart to manage saves?", @"重启以管理存档？");
    alert.informativeText = local(@"The game will close before you back up or restore a save.",
                                  @"游戏会先关闭，然后可以备份或恢复存档。");
    [alert addButtonWithTitle:local(@"Manage Saves", @"管理存档")];
    [alert addButtonWithTitle:local(@"Cancel", @"取消")];
    if ([alert runModal] != NSAlertFirstButtonReturn) return;
    self.restarting = YES;
    NSWorkspaceOpenConfiguration *config = NSWorkspaceOpenConfiguration.configuration;
    config.createsNewApplicationInstance = YES;
    config.arguments = @[@"--manage-saves"];
    [NSWorkspace.sharedWorkspace openApplicationAtURL:NSBundle.mainBundle.bundleURL configuration:config
        completionHandler:^(NSRunningApplication *app, NSError *error) {
            dispatch_async(dispatch_get_main_queue(), ^{
                self.restarting = NO;
                if (app) { [NSApp terminate:nil]; return; }
                NSAlert *issue = [NSAlert alertWithError:error];
                [issue runModal];
            });
        }];
}
- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    [self installMenu];
    NSFileManager *files = NSFileManager.defaultManager;
    NSURL *support = [files URLForDirectory:NSApplicationSupportDirectory inDomain:NSUserDomainMask
                          appropriateForURL:nil create:YES error:nil];
    NSURL *data = [support URLByAppendingPathComponent:@"PvZ2SHUTTLE-OriginalNative" isDirectory:YES];
    NSError *error = nil;
    if (!data || ![files createDirectoryAtURL:data withIntermediateDirectories:YES attributes:nil error:&error]) {
        fail(error.localizedDescription ?: @"Cannot open Application Support."); return;
    }
    BOOL managing = [NSProcessInfo.processInfo.arguments containsObject:@"--manage-saves"];
    [NSApp activateIgnoringOtherApps:YES];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        int lockFD = open([data URLByAppendingPathComponent:@"instance.lock"].fileSystemRepresentation,
                          O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        int result = -1;
        if (lockFD >= 0) {
            // In save management mode the previous game may be finishing its last save.
            for (int attempt = 0; attempt < (managing ? 100 : 1); ++attempt) {
                result = flock(lockFD, LOCK_EX | LOCK_NB);
                if (result == 0 || errno != EWOULDBLOCK) break;
                if (managing) usleep(100000);
            }
            if (result != 0) close(lockFD);
        }
        dispatch_async(dispatch_get_main_queue(), ^{
            if (result != 0) {
                fail(local(@"Cannot open the game data for exclusive use. Close the other game window and try again.",
                           @"无法独占使用游戏数据。请关闭另一个游戏窗口后重试。"));
                return;
            }
            // Initialize logging only after obtaining the lock: a second instance must not rotate an active log.
            start_diagnostics();
            log_volume_space("application_data", data.fileSystemRepresentation);
            // The OS will release the instance lock after this application exits.
            if (managing) shuttle_manage_saves(data);
            [self prepareGameInDirectory:data];
        });
    });
}
- (void)prepareGameInDirectory:(NSURL *)data
{
    NSURL *resources = NSBundle.mainBundle.resourceURL;
    uint64_t inputsStarted = shuttle_diagnostic_stage_begin("03-inputs");
    shuttle_game_inputs(resources, data, NO, ^(NSURL *apk, NSError *inputError) {
        if (inputError) {
            shuttle_diagnostic_stage_end("03-inputs", inputsStarted, "failed", "input validation or preparation error");
            fail(inputError.localizedDescription); return;
        }
        shuttle_diagnostic_stage_end("03-inputs", inputsStarted, apk ? "ready" : "missing", NULL);
        if (apk) shuttle_apply_app_icon(apk);
        self.window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 1160, 650)
            styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable |
                      NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];
        self.window.title = @"PvZ 2 SHUTTLE";
        self.window.delegate = self;
        self.window.minSize = NSMakeSize(620, 490);
        __weak ShuttleApplication *owner = self;
        __block NSURL *gameAPK = apk;
        NSView *launcher = shuttle_launcher_view(apk, data, ^(BOOL high, NSInteger fps) {
            setenv("SHUTTLE_HIGH_RESOLUTION", high ? "1" : "0", 1);
            setenv("SHUTTLE_FPS_LIMIT", fps == 30 ? "30" : fps == 60 ? "60" : "0", 1);
            [owner startGameWithAPK:gameAPK dataDirectory:data];
        }, ^{ shuttle_manage_saves(data); }, ^{
            ShuttleApplication *app = owner;
            if (!app || app.importing) return;
            app.importing = YES;
            NSView *page = app.window.contentView;
            shuttle_game_inputs(resources, data, YES, ^(NSURL *imported, NSError *error) {
                app.importing = NO;
                if (error) {
                    fprintf(stderr, "SHUTTLE input import failed: %s\n", error.localizedDescription.UTF8String);
                    [[NSAlert alertWithError:error] runModal];
                }
                if (imported) {
                    gameAPK = imported;
                    shuttle_apply_app_icon(imported);
                }
                shuttle_launcher_set_inputs(page, gameAPK);
            });
        });
        if (!launcher) { fail(@"The launcher interface is missing from the installed application."); return; }
        self.window.contentView = launcher;
        [self.window center];
        [self.window makeKeyAndOrderFront:nil];
    });
}
- (void)checkStartup
{
#if defined(__x86_64__)
    if (ready && shuttle_guest_failed()) {
        [self.startupTimer invalidate];
        ready = NO;
        shuttle_diagnostic_event("13-game-loop", "failed", "guest_fault_after_startup");
        fail(local(@"Game code stopped. Check the log and repair the installed components.",
                   @"游戏代码运行异常，请检查日志并修复运行组件。"));
        return;
    }
#endif
    if (!self.launching) return;
    const char *frame = shuttle_first_frame();
    if (frame && *frame) {
        shuttle_diagnostic_event("14-first-frame", "failed", frame);
        [self.startupTimer invalidate];
        self.launching = NO;
        if (self.pendingQuit) { [NSApp replyToApplicationShouldTerminate:YES]; return; }
        fail([NSString stringWithFormat:local(@"Could not display the first frame (%s).", @"无法显示游戏首帧（%s）。"), frame]);
        return;
    }
    if (frame && !*frame && !self.firstFrameLogged) {
        self.firstFrameLogged = YES;
        shuttle_diagnostic_event("11-graphics", "ready", "first_frame_presented=true");
        shuttle_diagnostic_event("14-first-frame", "ok", NULL);
    }
    if (self.workerDone && (frame || self.pendingQuit)) {
        if (frame)
            shuttle_diagnostic_event("15-window-ready", "ok",
                                     shuttle_consent_visible() ? "first_run_ui=visible" : "first_run_ui=not_visible");
#if !defined(__x86_64__)
        [self.startupTimer invalidate];
#endif
        self.launching = NO;
        if (self.pendingQuit) { [NSApp replyToApplicationShouldTerminate:YES]; return; }
        [self.loading removeFromSuperview];
        self.loading = nil;
        ready = YES;
        if (!NSApp.active) tl_pvz2_lifecycle_background();
        return;
    }
    NSString *status = local(@"Starting the game…", @"正在启动游戏…");
#if defined(__x86_64__)
    unsigned long long done, total;
    int running;
    tl_x64_progress(&done, &total, NULL, NULL, &running);
    if (getenv("SHUTTLE_AOT_DIR") || (getenv("TL_X64_CACHE_ONLY") && strcmp(getenv("TL_X64_CACHE_ONLY"), "0"))) {
        status = local(@"Verifying and loading precompiled game code…", @"正在校验并加载预编译游戏代码…");
    } else if (running && total && done >= total) {
        status = local(@"Linking and loading game code…", @"正在链接并加载游戏代码…");
    } else if (running) {
        NSString *percent = total ? [NSString stringWithFormat:@"  %u%%", (unsigned)(100.0 * done / total)] : @"";
        status = [NSString stringWithFormat:local(@"Preparing game code%@  ·  The first launch can take several minutes",
                                                  @"正在转换游戏代码%@  ·  首次启动可能需要几分钟"), percent];
    }
#endif
    self.loading.stringValue = status;
}
- (void)startGameWithAPK:(NSURL *)apk dataDirectory:(NSURL *)data
{
    shuttle_memory_profile(getenv("SHUTTLE_LOW_MEMORY") && !strcmp(getenv("SHUTTLE_LOW_MEMORY"), "1"));
    shuttle_diagnostic_event("05-game-launch", "begin", "surface=1280x720");
    self.window.minSize = NSMakeSize(0, 0);
    [self.window setContentSize:NSMakeSize(width, height)];
    self.window.title = @"PvZ 2 SHUTTLE 26.11.1";
    self.window.collectionBehavior |= NSWindowCollectionBehaviorFullScreenPrimary;
    self.window.delegate = self;
    ShuttleSurface *surface = [[ShuttleSurface alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
#if defined(__x86_64__)
    // CGL requires a plain parent. Metal gets a dedicated drawable inside it.
    CALayer *layer = [CALayer layer];
#else
    CAMetalLayer *layer = [CAMetalLayer layer];
    layer.device = MTLCreateSystemDefaultDevice();
    if (!layer.device) { fail(@"A Metal graphics device is required."); return; }
    layer.pixelFormat = MTLPixelFormatRGBA8Unorm;
    layer.framebufferOnly = YES;
#endif
    surface.wantsLayer = YES;
    surface.layer.backgroundColor = [NSColor colorWithSRGBRed:0.13 green:0.15 blue:0.20 alpha:1].CGColor;
    surface.presentationLayer = layer;
    [surface.layer addSublayer:layer];
    self.surface = surface;
    self.window.contentView = surface;
    [surface updateDrawableSize];
    self.loading = [NSTextField wrappingLabelWithString:@""];
    self.loading.alignment = NSTextAlignmentCenter;
    self.loading.textColor = NSColor.whiteColor;
    self.loading.font = [NSFont systemFontOfSize:18 weight:NSFontWeightMedium];
    self.loading.frame = NSMakeRect(12, NSMidY(surface.bounds) - 48, NSWidth(surface.bounds) - 24, 64);
    self.loading.autoresizingMask = NSViewWidthSizable | NSViewMinYMargin | NSViewMaxYMargin;
    [surface addSubview:self.loading];
    [self.window center];
    [self.window makeKeyAndOrderFront:nil];
    if (!self.telemetryTimer)
        self.telemetryTimer = [NSTimer scheduledTimerWithTimeInterval:30 repeats:YES block:^(NSTimer *timer) {
            (void)timer;
            shuttle_diagnostic_telemetry();
        }];
    [self.window makeFirstResponder:surface];
    [NSApp activateIgnoringOtherApps:YES];
    NSURL *frameworks = NSBundle.mainBundle.privateFrameworksURL;
    NSString *egl = [frameworks URLByAppendingPathComponent:@"libEGL.dylib"].path;
    NSString *gles = [frameworks URLByAppendingPathComponent:@"libGLESv2.dylib"].path;
    self.launching = YES;
    [self checkStartup];
    __weak ShuttleApplication *owner = self;
    self.startupTimer = [NSTimer scheduledTimerWithTimeInterval:0.25 repeats:YES block:^(NSTimer *timer) {
        [owner checkStartup];
    }];
#if defined(__x86_64__)
    // Match the Windows cold-start profile instead of LLVM's default -O2.
    setenv("TL_X64_OPT", "0", 0);
    setenv("TL_X64_JOBS", NSProcessInfo.processInfo.physicalMemory <= (8ULL << 30) ? "2" : "5", 0);
#endif
    fprintf(stderr, "SHUTTLE game session: display=%dx%d\n", width, height);
    shuttle_diagnostic_event("05-game-launch", "ok", "window_created=true");
#if defined(__x86_64__)
    NSURL *aotDirectory = [NSBundle.mainBundle.resourceURL URLByAppendingPathComponent:@"aot" isDirectory:YES];
    if ([NSBundle.mainBundle.infoDictionary[@"ShuttleAOT"] boolValue] ||
        [NSFileManager.defaultManager fileExistsAtPath:[aotDirectory.path stringByAppendingPathComponent:@"manifest.json"]]) {
        setenv("SHUTTLE_AOT_DIR", aotDirectory.fileSystemRepresentation, 1);
        setenv("SHUTTLE_AOT_STRICT", "1", 1);
        shuttle_diagnostic_event("06-aot", "present", "strict_cache_only=true");
    } else {
        unsetenv("SHUTTLE_AOT_DIR");
        unsetenv("SHUTTLE_AOT_STRICT");
        shuttle_diagnostic_event("06-aot", "absent", "development_translation_path");
    }
#endif
#if defined(__x86_64__)
    fprintf(stderr, "SHUTTLE translation settings: optimization=%s jobs=%s\n",
            getenv("TL_X64_OPT") ?: "default", getenv("TL_X64_JOBS") ?: "default");
#endif
    NSThread *worker = [[NSThread alloc] initWithBlock:^{
        @autoreleasepool {
            static tl_ga_config config;
            config = (tl_ga_config){.apk_path=strdup(apk.fileSystemRepresentation),
                .data_dir=strdup(data.fileSystemRepresentation), .package_name="com.ea.game.pvz2_shu",
                .width=width, .height=height, .metal_layer=(__bridge void *)layer,
                .angle_egl=strdup(egl.fileSystemRepresentation), .angle_gles=strdup(gles.fileSystemRepresentation)};
            char reason[768] = "";
            fprintf(stderr, "SHUTTLE opening runtime, high=%s fps=%s\n",
                    getenv("SHUTTLE_HIGH_RESOLUTION"), getenv("SHUTTLE_FPS_LIMIT"));
            uint64_t stage = shuttle_diagnostic_stage_begin("07-memory-runtime");
            bool ok = tl_xmem_open((size_t)1536 << 20, reason, sizeof reason);
            shuttle_diagnostic_stage_end("07-memory-runtime", stage, ok ? "ok" : "failed",
                                         ok ? "reserved_mib=1536" : "memory_runtime_initialization_failed");
#if defined(__x86_64__)
            stage = shuttle_diagnostic_stage_begin("08-translation-runtime");
            if (ok) ok = tl_x64_open(reason, sizeof reason);
            shuttle_diagnostic_stage_end("08-translation-runtime", stage, ok ? "ok" : "failed",
                                         ok ? "x86_64_runtime_ready" : "translation_runtime_initialization_failed");
#else
            shuttle_diagnostic_event("08-translation-runtime", "not-applicable", "native_arm64");
#endif
            if (ok) {
                stage = shuttle_diagnostic_stage_begin("12-audio");
                tl_audio_install();
                shuttle_diagnostic_stage_end("12-audio", stage, "ok", NULL);
                stage = shuttle_diagnostic_stage_begin("09-core-initialization");
                ok = tl_pvz2_start(&config);
                shuttle_diagnostic_stage_end("09-core-initialization", stage, ok ? "ok" : "failed",
                                             ok ? NULL : "core initialization returned failure");
                if (!ok) snprintf(reason, sizeof reason, "%s", shuttle_startup_error());
                if (ok && !tl_pvz2_run()) {
                    ok = false;
                    snprintf(reason, sizeof reason, "Game run: startup did not complete");
                }
            }
            NSString *failure = reason[0] ? [NSString stringWithUTF8String:reason] : nil;
            if (!failure) failure = local(@"Game startup failed.", @"游戏启动失败。");
            fprintf(stderr, "SHUTTLE startup worker: %s\n", ok ? "ready" : reason);
            dispatch_async(dispatch_get_main_queue(), ^{
                if (!self.launching) return;
                self.workerDone = YES;
                if (!ok) {
                    [self.startupTimer invalidate];
                    self.launching = NO;
                    if (self.pendingQuit) [NSApp replyToApplicationShouldTerminate:YES];
                    else fail(failure);
                } else {
                    [self checkStartup];
                }
            });
        }
    }];
    worker.stackSize = 8u << 20;
    worker.qualityOfService = NSQualityOfServiceUserInitiated;
    [worker start];
}
- (void)applicationDidBecomeActive:(NSNotification *)note { if (ready) tl_pvz2_lifecycle_foreground(); }
- (void)applicationWillResignActive:(NSNotification *)note
{
    [self.surface cancelInput];
    if (ready) tl_pvz2_lifecycle_background();
}
- (BOOL)windowShouldClose:(NSWindow *)window { return !self.importing; }
- (void)windowDidResignKey:(NSNotification *)note { [self.surface cancelInput]; }
- (void)applicationWillTerminate:(NSNotification *)note
{
    [self.telemetryTimer invalidate];
    shuttle_session_end(0);
    fprintf(stderr, "SHUTTLE session ending; ready=%d launching=%d\n", ready, self.launching);
    shuttle_diagnostic_event("20-session", "ended", self.firstFrameLogged ? "game_had_reached_first_frame=true" : "game_had_reached_first_frame=false");
}
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)app { return YES; }
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)app
{
    if (self.launching && !shuttle_consent_visible()) {
        self.pendingQuit = YES;
        return NSTerminateLater;
    }
    [self.surface cancelInput];
    if (ready) tl_pvz2_lifecycle_background();
    return NSTerminateNow;
}
@end

#ifdef SHUTTLE_AOT_PRODUCER
/* CI-only Intel compiler process. No NSApplication, UI loop or game launch. */
int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    @autoreleasepool {
        NSURL *fw = NSBundle.mainBundle.privateFrameworksURL;
        tl_ga_config config = {
            .apk_path = argv[1], .data_dir = argv[2], .package_name = "com.ea.game.pvz2_shu",
            .width = width, .height = height,
            .angle_egl = [fw URLByAppendingPathComponent:@"libEGL.dylib"].fileSystemRepresentation,
            .angle_gles = [fw URLByAppendingPathComponent:@"libGLESv2.dylib"].fileSystemRepresentation
        };
        char reason[768] = "";
        setenv("TL_X64_OPT", "0", 1);
        setenv("TL_X64_JOBS", "3", 1);
        setenv("TL_PVZ2_CDN", "offline", 1);
        if (!tl_xmem_open((size_t)1536 << 20, reason, sizeof reason) ||
            !tl_x64_open(reason, sizeof reason)) {
            fprintf(stderr, "Intel AOT runtime failed: %s\n", reason);
            return 1;
        }
        tl_audio_install();
        if (!tl_pvz2_start(&config)) {
            fprintf(stderr, "Intel AOT initialization failed: %s\n", shuttle_startup_error());
            return 1;
        }
        fprintf(stderr, "Intel AOT build-only initialization complete\n");
        fflush(NULL);
        return 0;
    }
}
#else
int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--watch-session")) return shuttle_watch(argv[2]);
    @autoreleasepool {
        NSApplication *app = NSApplication.sharedApplication;
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        ShuttleApplication *delegate = [ShuttleApplication new];
        app.delegate = delegate;
        [app run];
        (void)delegate.window;
    }
    return 0;
}
#endif
