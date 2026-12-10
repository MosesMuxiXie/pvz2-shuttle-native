/* SPDX-License-Identifier: GPL-2.0-or-later */
#import <AppKit/AppKit.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <fcntl.h>
#include <sys/file.h>
#include "husk-tl-pvz2.h"
#include "husk-tl-xmem.h"

void tl_audio_install(void);
void tl_log_line(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    flockfile(stderr);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    funlockfile(stderr);
    va_end(args);
}
static const int width = 1280, height = 720;
static BOOL ready;

@interface ShuttleSurface : NSView
@end
@implementation ShuttleSurface
- (BOOL)isFlipped { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (void)touch:(int)phase event:(NSEvent *)event
{
    NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    if (ready) tl_pvz2_touch(phase, 1, point.x * width / NSWidth(self.bounds),
                             point.y * height / NSHeight(self.bounds));
}
- (void)mouseDown:(NSEvent *)event { [self touch:0 event:event]; }
- (void)mouseDragged:(NSEvent *)event { [self touch:1 event:event]; }
- (void)mouseUp:(NSEvent *)event { [self touch:3 event:event]; }
- (void)keyDown:(NSEvent *)event
{
    if (!ready) return;
    if (event.keyCode == 53) { tl_pvz2_key(4, 1); return; }
    if (!tl_pvz2_keyboard_showing()) return;
    if (event.keyCode == 51) { tl_pvz2_text_action(3, ""); return; }
    if (event.keyCode == 36) { tl_pvz2_key(66, 1); tl_pvz2_key(66, 0); return; }
    if (event.characters.length) tl_pvz2_text_action(0, event.characters.UTF8String);
}
- (void)keyUp:(NSEvent *)event { if (ready && event.keyCode == 53) tl_pvz2_key(4, 0); }
@end

static void fail(NSString *message)
{
    NSAlert *alert = [NSAlert new];
    alert.messageText = @"PvZ 2 SHUTTLE";
    alert.informativeText = message;
    [alert runModal];
    [NSApp terminate:nil];
}

@interface ShuttleApplication : NSObject <NSApplicationDelegate>
@property(strong) NSWindow *window;
@end
@implementation ShuttleApplication
- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    NSFileManager *files = NSFileManager.defaultManager;
    NSURL *support = [files URLForDirectory:NSApplicationSupportDirectory inDomain:NSUserDomainMask
                          appropriateForURL:nil create:YES error:nil];
    NSURL *data = [support URLByAppendingPathComponent:@"PvZ2SHUTTLE-OriginalNative" isDirectory:YES];
    NSURL *obbDir = [data URLByAppendingPathComponent:@"sdcard/Android/obb/com.ea.game.pvz2_shu" isDirectory:YES];
    NSError *error = nil;
    if (!data || ![files createDirectoryAtURL:obbDir withIntermediateDirectories:YES attributes:nil error:&error]) {
        fail(error.localizedDescription ?: @"Cannot open Application Support."); return;
    }
    static int lockFD;
    lockFD = open([data URLByAppendingPathComponent:@"instance.lock"].fileSystemRepresentation, O_RDWR | O_CREAT, 0600);
    if (lockFD < 0 || flock(lockFD, LOCK_EX | LOCK_NB)) {
        fail(@"Cannot open the game data for exclusive use."); return;
    }
    NSURL *resources = NSBundle.mainBundle.resourceURL;
    NSString *name = @"main.460.com.ea.game.pvz2_shu.obb";
    NSURL *bundleObb = [resources URLByAppendingPathComponent:name];
    NSURL *installedObb = [obbDir URLByAppendingPathComponent:name];
    // A relative-to-bundle link must be refreshed when the player moves the app.
    NSString *old = [files destinationOfSymbolicLinkAtPath:installedObb.path error:nil];
    if (old && ![old isEqual:bundleObb.path] && ![files removeItemAtURL:installedObb error:&error]) {
        fail(error.localizedDescription); return;
    }
    if (![files fileExistsAtPath:installedObb.path] &&
        ![files createSymbolicLinkAtURL:installedObb withDestinationURL:bundleObb error:&error]) {
        fail(error.localizedDescription); return;
    }
    self.window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, width, height)
        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable |
                  NSWindowStyleMaskResizable backing:NSBackingStoreBuffered defer:NO];
    self.window.title = @"PvZ 2 SHUTTLE 26.10.1";
    self.window.contentAspectRatio = NSMakeSize(width, height);
    ShuttleSurface *surface = [[ShuttleSurface alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
    CAMetalLayer *layer = [CAMetalLayer layer];
    layer.device = MTLCreateSystemDefaultDevice();
    if (!layer.device) { fail(@"A Metal graphics device is required."); return; }
    layer.pixelFormat = MTLPixelFormatRGBA8Unorm;
    layer.framebufferOnly = YES;
    surface.wantsLayer = YES;
    surface.layer = layer;
    layer.drawableSize = CGSizeMake(width, height);
    self.window.contentView = surface;
    [self.window center];
    [self.window makeKeyAndOrderFront:nil];
    [self.window makeFirstResponder:surface];
    [NSApp activateIgnoringOtherApps:YES];
    NSURL *frameworks = NSBundle.mainBundle.privateFrameworksURL;
    NSString *apk = [resources URLByAppendingPathComponent:@"shuttle.apk"].path;
    NSString *egl = [frameworks URLByAppendingPathComponent:@"libEGL.dylib"].path;
    NSString *gles = [frameworks URLByAppendingPathComponent:@"libGLESv2.dylib"].path;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        @autoreleasepool {
            static tl_ga_config config;
            config = (tl_ga_config){.apk_path=strdup(apk.fileSystemRepresentation),
                .data_dir=strdup(data.fileSystemRepresentation), .package_name="com.ea.game.pvz2_shu",
                .width=width, .height=height, .metal_layer=(__bridge void *)layer,
                .angle_egl=strdup(egl.fileSystemRepresentation), .angle_gles=strdup(gles.fileSystemRepresentation)};
            char reason[320] = "";
            bool ok = tl_xmem_open((size_t)1536 << 20, reason, sizeof reason);
            if (ok) { tl_audio_install(); ok = tl_pvz2_start(&config) && tl_pvz2_run(); }
            NSString *failure = reason[0] ? @(reason) : @"The SHUTTLE game runtime could not start.";
            dispatch_async(dispatch_get_main_queue(), ^{
                if (!ok) { fail(failure); return; }
                ready = YES;
                if (!NSApp.active) tl_pvz2_lifecycle_background();
            });
        }
    });
}
- (void)applicationDidBecomeActive:(NSNotification *)note { if (ready) tl_pvz2_lifecycle_foreground(); }
- (void)applicationWillResignActive:(NSNotification *)note { if (ready) tl_pvz2_lifecycle_background(); }
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)app { return YES; }
- (void)applicationWillTerminate:(NSNotification *)note { if (ready && NSApp.active) tl_pvz2_lifecycle_background(); }
@end

int main(void)
{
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
