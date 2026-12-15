/* SPDX-License-Identifier: GPL-2.0-or-later */
#import "launcher.h"
#import "game-inputs.h"
#import <CommonCrypto/CommonDigest.h>
#import <WebKit/WebKit.h>
#include "husk-tl-internal.h"
#include <stdlib.h>

static NSString *const newsURL = @"https://down.pvz2shuttle.cn/manifest.json";
static NSString *const releaseManifestURL = @"https://down.pvz2shuttle.cn/desktop-release-manifest.json";
static NSString *const releaseURL = @"https://api.github.com/repos/MosesMuxiXie/pvz2-shuttle-native/releases/latest";
static NSString *const assetRoot = @"https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/";
#if defined(__x86_64__)
static NSString *const platform = @"macOS-x86_64";
#else
static NSString *const platform = @"macOS-arm64";
#endif

static BOOL matches(NSString *value, NSString *pattern)
{
    return [value isKindOfClass:NSString.class] &&
        [value rangeOfString:pattern options:NSRegularExpressionSearch].location != NSNotFound;
}

static BOOL valid_asset(NSDictionary *asset)
{
    NSString *address = asset[@"url"];
    NSString *pattern = [NSString stringWithFormat:
        @"\\A%@original-native-([0-9]{1,3}\\.[0-9]{1,3}\\.[0-9]{1,3})(?:-r[0-9]{1,5})?/PvZ2SHUTTLE-OriginalNative-Setup-\\1-%@\\.pkg\\z",
        [NSRegularExpression escapedPatternForString:assetRoot], platform];
    NSNumber *size = asset[@"size"];
    return matches(address, pattern) && matches(asset[@"digest"], @"\\Asha256:[0-9a-f]{64}\\z") &&
        [size isKindOfClass:NSNumber.class] && size.longLongValue > 0 && size.longLongValue < (1LL << 31);
}

static NSData *bounded_data(NSURL *file, NSInteger limit)
{
    NSNumber *size = nil;
    if (!file || ![file getResourceValue:&size forKey:NSURLFileSizeKey error:NULL] ||
        size.longLongValue <= 0 || size.longLongValue > limit) return nil;
    return [NSData dataWithContentsOfURL:file];
}

static NSDictionary *dictionary_from_data(NSData *data)
{
    if (!data) return nil;
    id value = [NSJSONSerialization JSONObjectWithData:data options:0 error:NULL];
    return [value isKindOfClass:NSDictionary.class] ? value : nil;
}

static NSString *background_image(NSURL *apk)
{
    tl_zip zip;
    if (!tl_zip_open(&zip, apk.fileSystemRepresentation, NULL, 0)) return nil;
    const tl_zip_entry *entry = tl_zip_find(&zip, "res/drawable-xxhdpi-v4/bg_home.jpg");
    const uint8_t *bytes;
    size_t length;
    bool owned;
    NSString *result = nil;
    if (entry && tl_zip_data(&zip, entry, 1024 * 1024, &bytes, &length, &owned, NULL, 0)) {
        NSString *encoded = [[NSData dataWithBytes:bytes length:length] base64EncodedStringWithOptions:0];
        result = [@"data:image/jpeg;base64," stringByAppendingString:encoded];
        if (owned) free((void *)bytes);
    }
    tl_zip_close(&zip);
    return result;
}

static BOOL verify_download(NSURL *file, NSNumber *size, NSString *expected)
{
    NSNumber *actual = nil;
    if (![file getResourceValue:&actual forKey:NSURLFileSizeKey error:NULL] || ![size isEqualToNumber:actual]) return NO;
    NSFileHandle *handle = [NSFileHandle fileHandleForReadingFromURL:file error:NULL];
    if (!handle) return NO;
    CC_SHA256_CTX hash;
    CC_SHA256_Init(&hash);
    long long total = 0;
    for (;;) {
        @autoreleasepool {
            NSData *block = [handle readDataUpToLength:1024 * 1024 error:NULL];
            if (!block.length) break;
            total += block.length;
            if (total > size.longLongValue) break;
            CC_SHA256_Update(&hash, block.bytes, (CC_LONG)block.length);
        }
    }
    [handle closeAndReturnError:NULL];
    if (total != size.longLongValue) return NO;
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256_Final(digest, &hash);
    NSMutableString *hex = [NSMutableString stringWithString:@"sha256:"];
    for (NSUInteger i = 0; i < sizeof digest; i++) [hex appendFormat:@"%02x", digest[i]];
    return [hex isEqual:expected];
}

@interface ShuttleLauncher : NSView <WKScriptMessageHandler, WKNavigationDelegate, NSURLSessionDownloadDelegate>
@property (strong) WKWebView *web;
@property (strong) NSURLSession *session;
@property (strong) NSURLSession *metadataSession;
@property (strong) NSURLSessionDownloadTask *downloadTask;
@property (strong) NSURL *downloadResumeURL;
@property (strong) NSURL *cache;
@property (strong) NSURL *apk;
@property (copy) void (^play)(BOOL, NSInteger);
@property (copy) void (^saves)(void);
@property (copy) void (^selectInputs)(void);
@property (strong) NSDictionary *latestRelease;
@property (strong) NSDictionary *latestManifest;
@property NSUInteger pendingChecks;
@property BOOL ready;
@property BOOL downloading;
@property BOOL latestManifestVerified;
@property BOOL closing;
@end

// WebKit retains its message handler. Keep that reference weak so closing the window releases the view.
@interface ShuttleLauncherMessages : NSObject <WKScriptMessageHandler>
@property (weak) ShuttleLauncher *launcher;
@end
@implementation ShuttleLauncherMessages
- (void)userContentController:(WKUserContentController *)controller didReceiveScriptMessage:(WKScriptMessage *)message
{
    [self.launcher userContentController:controller didReceiveScriptMessage:message];
}
@end

@implementation ShuttleLauncher
- (void)dealloc
{
    [_session invalidateAndCancel];
    [_metadataSession invalidateAndCancel];
}

- (void)URLSession:(NSURLSession *)session downloadTask:(NSURLSessionDownloadTask *)downloadTask
      didWriteData:(int64_t)bytesWritten totalBytesWritten:(int64_t)totalBytesWritten
totalBytesExpectedToWrite:(int64_t)totalBytesExpectedToWrite
{
    (void)session;
    (void)bytesWritten;
    if (downloadTask != self.downloadTask || totalBytesExpectedToWrite <= 0) return;
    dispatch_async(dispatch_get_main_queue(), ^{
        if (downloadTask != self.downloadTask || self.closing) return;
        [self send:@"progress" data:@{@"received":@(totalBytesWritten), @"total":@(totalBytesExpectedToWrite)} cached:NO];
    });
}

- (void)send:(NSString *)kind data:(id)data cached:(BOOL)cached
{
    if (self.closing) return;
    NSDictionary *payload = @{@"kind":kind, @"data":data ?: NSNull.null, @"cached":@(cached)};
    NSData *json = [NSJSONSerialization dataWithJSONObject:payload options:0 error:NULL];
    NSString *message = json ? [[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding] : nil;
    if (!message) return;
    [self.web callAsyncJavaScript:@"window.shuttleReceive(JSON.parse(message))" arguments:@{@"message":message}
                           inFrame:nil inContentWorld:WKContentWorld.pageWorld completionHandler:nil];
}

- (void)fetch:(NSString *)address completion:(void (^)(NSDictionary *, NSData *))completion
{
    NSURL *url = [NSURL URLWithString:address];
    NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:url];
    [request setValue:@"PvZ2SHUTTLE-Desktop" forHTTPHeaderField:@"User-Agent"];
    [[self.metadataSession downloadTaskWithRequest:request completionHandler:^(NSURL *file, NSURLResponse *response, NSError *error) {
        NSHTTPURLResponse *http = (NSHTTPURLResponse *)response;
        NSData *bytes = !error && http.statusCode == 200 && [http.URL isEqual:url] ? bounded_data(file, 512 * 1024) : nil;
        NSDictionary *value = dictionary_from_data(bytes);
        dispatch_async(dispatch_get_main_queue(), ^{ completion(value, bytes); });
    }] resume];
}

- (void)refresh
{
    if (self.pendingChecks || self.downloading) return;
    self.pendingChecks = 2;
    self.latestRelease = nil;
    self.latestManifest = nil;
    self.latestManifestVerified = NO;
    NSDictionary *previous = dictionary_from_data(bounded_data(self.cache, 512 * 1024));
    if (previous) [self send:@"news" data:previous cached:YES];
    __weak ShuttleLauncher *owner = self;
    [self fetch:newsURL completion:^(NSDictionary *news, NSData *bytes) {
        ShuttleLauncher *launcher = owner;
        if (!launcher || launcher.closing) return;
        launcher.pendingChecks--;
        BOOL cached = ![news[@"live_notices"] isKindOfClass:NSArray.class];
        if (cached) news = previous;
        else [bytes writeToURL:launcher.cache options:NSDataWritingAtomic error:NULL];
        [launcher send:@"news" data:news cached:cached];
        if (!launcher.pendingChecks) [launcher send:@"checked" data:nil cached:NO];
    }];
    [self fetch:releaseManifestURL completion:^(NSDictionary *manifest, NSData *bytes) {
        (void)bytes;
        ShuttleLauncher *launcher = owner;
        if (!launcher || launcher.closing) return;
        if (manifest) {
            launcher.latestManifest = manifest;
            [launcher send:@"manifest" data:manifest cached:NO];
            launcher.pendingChecks--;
            if (!launcher.pendingChecks) [launcher send:@"checked" data:nil cached:NO];
            return;
        }
        [launcher fetch:releaseURL completion:^(NSDictionary *release, NSData *fallbackBytes) {
            (void)fallbackBytes;
            if (!launcher || launcher.closing) return;
            launcher.pendingChecks--;
            launcher.latestRelease = release;
            [launcher send:@"release" data:release cached:NO];
            if (!launcher.pendingChecks) [launcher send:@"checked" data:nil cached:NO];
        }];
    }];
}

- (void)finishDownload:(NSURL *)temporary response:(NSURLResponse *)response error:(NSError *)error
                 owner:(ShuttleLauncher *)owner asset:(NSDictionary *)asset data:(NSURL *)data
       bundledResources:(NSURL *)bundledResources
{
    NSHTTPURLResponse *http = (NSHTTPURLResponse *)response;
    NSURL *package = nil;
    BOOL preserveFailed = NO;
    BOOL trustedOrigin = [http.URL.scheme isEqual:@"https"] &&
        ([http.URL.host isEqual:@"release-assets.githubusercontent.com"] ||
         [http.URL.host isEqual:@"down.pvz2shuttle.cn"] || [http.URL isEqual:[NSURL URLWithString:asset[@"url"]]]);
    if (!error && (http.statusCode == 200 || http.statusCode == 206) && trustedOrigin && verify_download(temporary, asset[@"size"], asset[@"digest"])) {
        preserveFailed = bundledResources && !shuttle_preserve_bundled_inputs(bundledResources, data);
        NSURL *folder = [data URLByAppendingPathComponent:@"updates" isDirectory:YES];
        NSFileManager *files = NSFileManager.defaultManager;
        if (!preserveFailed && [files createDirectoryAtURL:folder withIntermediateDirectories:YES attributes:nil error:NULL]) {
            NSURL *target = [folder URLByAppendingPathComponent:[NSUUID.UUID.UUIDString stringByAppendingPathExtension:@"pkg"]];
            if ([files moveItemAtURL:temporary toURL:target error:NULL]) package = target;
        }
    }
    if (self.downloadResumeURL && package) [NSFileManager.defaultManager removeItemAtURL:self.downloadResumeURL error:NULL];
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!owner) return;
        BOOL cancelled = error.code == NSURLErrorCancelled;
        owner.downloadTask = nil;
        owner.downloading = NO;
        BOOL opened = package && !owner.closing && [NSWorkspace.sharedWorkspace openURL:package];
        if (package && !opened) [NSFileManager.defaultManager removeItemAtURL:package error:NULL];
        id result = cancelled ? @"cancelled" : preserveFailed ? @"preserve-failed" : @(opened);
        [owner send:@"download" data:result cached:NO];
    });
}

- (void)download:(NSDictionary *)asset
{
    BOOL listed = NO;
    if (self.latestManifestVerified) {
        for (NSDictionary *release in self.latestManifest[@"releases"]) {
            if (![release isKindOfClass:NSDictionary.class] || ![release[@"artifacts"] isKindOfClass:NSArray.class]) continue;
            for (NSDictionary *item in release[@"artifacts"]) {
                if ([item isKindOfClass:NSDictionary.class] && [item[@"platform"] isEqual:platform] &&
                    [item[@"url"] isEqual:asset[@"url"]] && [item[@"sha256"] isEqual:asset[@"digest"]] &&
                    [item[@"size"] isEqual:asset[@"size"]]) listed = YES;
            }
        }
    }
    if (!listed && valid_asset(asset) && [self.latestRelease[@"draft"] isEqual:@NO] &&
        [self.latestRelease[@"prerelease"] isEqual:@NO] && [self.latestRelease[@"assets"] isKindOfClass:NSArray.class]) {
        for (id item in self.latestRelease[@"assets"]) {
            if ([item isKindOfClass:NSDictionary.class] && [item[@"state"] isEqual:@"uploaded"] &&
                [item[@"browser_download_url"] isEqual:asset[@"url"]] &&
                [item[@"digest"] isEqual:asset[@"digest"]] && [item[@"size"] isEqual:asset[@"size"]]) {
                listed = YES;
                break;
            }
        }
    }
    if (self.downloading) return;
    if (!listed) { [self send:@"download" data:@NO cached:NO]; return; }
    self.downloading = YES;
    NSURL *url = [NSURL URLWithString:asset[@"url"]];
    NSURL *data = self.cache.URLByDeletingLastPathComponent;
    NSURL *updates = [data URLByAppendingPathComponent:@"updates" isDirectory:YES];
    [[NSFileManager defaultManager] createDirectoryAtURL:updates withIntermediateDirectories:YES attributes:nil error:NULL];
    self.downloadResumeURL = [updates URLByAppendingPathComponent:
        [NSString stringWithFormat:@"%@.resume", asset[@"digest"]]];
    NSURL *bundledResources = [NSBundle.mainBundle.infoDictionary[@"ShuttlePublicBuild"] boolValue]
        ? nil : NSBundle.mainBundle.resourceURL;
    __weak ShuttleLauncher *owner = self;
    NSData *resumeData = [NSData dataWithContentsOfURL:self.downloadResumeURL];
    NSURLSessionDownloadTask *task = resumeData
        ? [self.session downloadTaskWithResumeData:resumeData completionHandler:^(NSURL *temporary, NSURLResponse *response, NSError *error) {
            [self finishDownload:temporary response:response error:error owner:owner asset:asset data:data bundledResources:bundledResources];
        }]
        : [self.session downloadTaskWithURL:url completionHandler:^(NSURL *temporary, NSURLResponse *response, NSError *error) {
        [self finishDownload:temporary response:response error:error owner:owner asset:asset data:data bundledResources:bundledResources];
    }];
    self.downloadTask = task;
    [self.downloadTask resume];
}

- (void)startWithHighResolution:(BOOL)high fps:(NSInteger)fps
{
    if (self.closing || !self.apk || (fps != 0 && fps != 30 && fps != 60)) return;
    self.closing = YES;
    [self.session invalidateAndCancel];
    [self.metadataSession invalidateAndCancel];
    self.play(high, fps);
}

- (void)userContentController:(WKUserContentController *)controller didReceiveScriptMessage:(WKScriptMessage *)message
{
    if (self.closing || !message.frameInfo.mainFrame || ![message.body isKindOfClass:NSDictionary.class]) return;
    NSDictionary *data = message.body;
    NSString *action = data[@"action"];
    if ([action isEqual:@"ready"] && !self.ready) {
        self.ready = YES;
        NSString *tag = NSBundle.mainBundle.infoDictionary[@"ShuttleReleaseTag"];
        [self send:@"config" data:@{@"tag":tag ?: @"original-native-26.11.1-r10", @"platform":platform} cached:NO];
        shuttle_launcher_set_inputs(self, self.apk);
    } else if ([action isEqual:@"inputs"] && !self.apk) {
        self.selectInputs();
    } else if ([action isEqual:@"refresh"]) {
        [self refresh];
    } else if ([action isEqual:@"saves"]) {
        self.saves();
    } else if ([action isEqual:@"show-log"]) {
        NSURL *log = [NSURL fileURLWithPath:[NSHomeDirectory() stringByAppendingPathComponent:@"Library/Logs/PvZ2SHUTTLE-OriginalNative/shuttle-startup.log"]];
        [NSWorkspace.sharedWorkspace openURL:log];
    } else if ([action isEqual:@"manifest-verified"]) {
        self.latestManifestVerified = YES;
    } else if ([action isEqual:@"fallback-release"]) {
        [self fetch:releaseURL completion:^(NSDictionary *release, NSData *bytes) {
            (void)bytes;
            if (!self || self.closing) return;
            self.latestRelease = release;
            [self send:@"release" data:release cached:NO];
        }];
    } else if ([action isEqual:@"cancel-download"] && self.downloading) {
        [self.downloadTask cancelByProducingResumeData:^(NSData *resumeData) {
            if (resumeData) [resumeData writeToURL:self.downloadResumeURL options:NSDataWritingAtomic error:NULL];
        }];
    } else if ([action isEqual:@"play"] && self.apk && [data[@"fps"] isKindOfClass:NSNumber.class] &&
               [data[@"high"] isKindOfClass:NSNumber.class]) {
        [self startWithHighResolution:[data[@"high"] boolValue] fps:[data[@"fps"] integerValue]];
    } else if ([action isEqual:@"download"]) {
        [self download:data];
    }
}

- (void)webView:(WKWebView *)view decidePolicyForNavigationAction:(WKNavigationAction *)action
    decisionHandler:(void (^)(WKNavigationActionPolicy))decision
{
    decision([action.request.URL.absoluteString isEqual:@"about:blank"] && action.targetFrame.mainFrame
        ? WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
}
@end

NSView *shuttle_launcher_view(NSURL *apk, NSURL *data, void (^play)(BOOL, NSInteger), void (^saves)(void), void (^selectInputs)(void))
{
    NSURL *url = [NSBundle.mainBundle URLForResource:@"Launcher" withExtension:@"html"];
    NSString *page = url ? [NSString stringWithContentsOfURL:url encoding:NSUTF8StringEncoding error:NULL] : nil;
    if (!page) return nil;
    ShuttleLauncher *launcher = [ShuttleLauncher new];
    launcher.apk = apk;
    launcher.cache = [data URLByAppendingPathComponent:@"official-notices.json"];
    launcher.play = play;
    launcher.saves = saves;
    launcher.selectInputs = selectInputs;
    NSURLSessionConfiguration *network = NSURLSessionConfiguration.ephemeralSessionConfiguration;
    network.timeoutIntervalForRequest = 15;
    network.timeoutIntervalForResource = 30 * 60;
    launcher.session = [NSURLSession sessionWithConfiguration:network delegate:launcher delegateQueue:nil];
    network.timeoutIntervalForResource = 20;
    launcher.metadataSession = [NSURLSession sessionWithConfiguration:network];
    WKWebViewConfiguration *config = [WKWebViewConfiguration new];
    config.websiteDataStore = WKWebsiteDataStore.nonPersistentDataStore;
    ShuttleLauncherMessages *bridge = [ShuttleLauncherMessages new];
    bridge.launcher = launcher;
    [config.userContentController addScriptMessageHandler:bridge name:@"launcher"];
    launcher.web = [[WKWebView alloc] initWithFrame:launcher.bounds configuration:config];
    launcher.web.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    launcher.web.navigationDelegate = launcher;
    [launcher addSubview:launcher.web];
    [launcher.web loadHTMLString:page baseURL:[NSURL URLWithString:@"https://shuttle-launcher.example/"]];
    fprintf(stderr, "stage=03-inputs status=%s\n", apk ? "ready" : "missing");
    return launcher;
}

void shuttle_launcher_set_inputs(NSView *view, NSURL *apk)
{
    ShuttleLauncher *launcher = (ShuttleLauncher *)view;
    launcher.apk = apk;
    if (!launcher.ready) return;
    BOOL bundled = ![NSBundle.mainBundle.infoDictionary[@"ShuttlePublicBuild"] boolValue];
    [launcher send:@"inputs" data:@{@"ready":@(apk != nil), @"bundled":@(bundled)} cached:NO];
    if (!apk) return;
#if defined(SHUTTLE_TEST_AUTOPLAY)
    if ([NSProcessInfo.processInfo.environment[@"SHUTTLE_TEST_AUTOPLAY"] isEqual:@"1"]) {
        dispatch_async(dispatch_get_main_queue(), ^{
            fprintf(stderr, "SHUTTLE test: launcher ready, starting installed host\n");
            [launcher startWithHighResolution:NO fps:30];
        });
    }
#endif
    __weak ShuttleLauncher *owner = launcher;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        NSString *image = background_image(apk);
        if (!image) return;
        dispatch_async(dispatch_get_main_queue(), ^{ [owner send:@"background" data:image cached:NO]; });
    });
}
