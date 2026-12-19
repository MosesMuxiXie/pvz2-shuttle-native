/* SPDX-License-Identifier: GPL-2.0-or-later */
#import "launcher.h"
#import "game-inputs.h"
#import <CommonCrypto/CommonDigest.h>
#import <WebKit/WebKit.h>
#import "diagnostics.h"
#include "../diagnostic-summary.h"
#include "husk-tl-internal.h"
#include <stdio.h>
#include <stdlib.h>

static NSString *const newsURL = @"https://down.pvz2shuttle.cn/manifest.json";
static NSString *const launcherOrigin = @"https://shuttle-launcher.example/";
static NSString *const releaseManifestURL = @"https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/latest/download/desktop-release-manifest.json";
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

static BOOL export_diagnostics(void)
{
    NSString *folder = [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Logs/PvZ2SHUTTLE-OriginalNative"];
    NSString *name = [NSString stringWithFormat:@"SHUTTLE-diagnostics-%@.txt", NSUUID.UUID.UUIDString];
    NSURL *destination = [NSURL fileURLWithPath:[folder stringByAppendingPathComponent:name]];
    FILE *out = fopen(destination.fileSystemRepresentation, "wbx");
    if (!out) return NO;
    BOOL ok = fputs("PvZ 2 SHUTTLE t3 - macOS\n", out) >= 0;
    int rows = 0;
    for (NSString *file in @[@"shuttle-startup.log", @"shuttle-startup.previous.log", @"shuttle-runtime.log",
                              @"shuttle-crash.log", @"shuttle-memory.log", @"shuttle-network.log"]) {
        FILE *in = fopen([folder stringByAppendingPathComponent:file].fileSystemRepresentation, "rb");
        if (!in) continue;
        if (fprintf(out, "\n[%s]\n", file.UTF8String) < 0) ok = NO;
        int count = shuttle_summary_write(in, out);
        fclose(in);
        if (count < 0) ok = NO;
        rows += count;
    }
    return !fclose(out) && ok && rows > 0 && [NSWorkspace.sharedWorkspace openURL:destination];
}

static BOOL valid_asset(NSDictionary *asset)
{
    NSString *address = asset[@"url"];
    NSString *pattern = [NSString stringWithFormat:
        @"\\A%@original-native-([0-9]{1,3}\\.[0-9]{1,3}\\.[0-9]{1,3})(?:-[rt][0-9]{1,5}(?:\\.[0-9]{1,3})?)?/PvZ2SHUTTLE-OriginalNative-Setup-\\1-%@\\.pkg\\z",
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
@property NSTimeInterval lastProgressLog;
@property (copy) void (^play)(BOOL, NSInteger);
@property (copy) void (^saves)(void);
@property (copy) void (^selectInputs)(void);
@property (strong) NSDictionary *latestRelease;
@property (strong) NSDictionary *latestManifest;
@property NSUInteger pendingChecks;
@property BOOL ready;
@property BOOL awaitingInitialPage;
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
    NSTimeInterval now = NSProcessInfo.processInfo.systemUptime;
    if (!self.lastProgressLog || now - self.lastProgressLog >= 5.0 || totalBytesWritten == totalBytesExpectedToWrite) {
        self.lastProgressLog = now;
        shuttle_diagnostic_event("19-installer-download", "progress",
            [[NSString stringWithFormat:@"received_bytes=%lld total_bytes=%lld",
                (long long)totalBytesWritten, (long long)totalBytesExpectedToWrite] UTF8String]);
    }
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
    const char *stageName = [url isEqual:[NSURL URLWithString:newsURL]] ? "16-update-news" :
        [url isEqual:[NSURL URLWithString:releaseManifestURL]] ? "17-release-manifest" : "18-release-api";
    uint64_t stageStarted = shuttle_diagnostic_stage_begin(stageName);
    NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:url];
    [request setValue:@"PvZ2SHUTTLE-Desktop" forHTTPHeaderField:@"User-Agent"];
    [[self.metadataSession downloadTaskWithRequest:request completionHandler:^(NSURL *file, NSURLResponse *response, NSError *error) {
        NSHTTPURLResponse *http = (NSHTTPURLResponse *)response;
        BOOL trustedResponse = [http.URL isEqual:url] ||
            ([url.host isEqualToString:@"github.com"] && [http.URL.host isEqualToString:@"release-assets.githubusercontent.com"]);
        NSData *bytes = !error && http.statusCode == 200 && trustedResponse ? bounded_data(file, 512 * 1024) : nil;
        NSDictionary *value = dictionary_from_data(bytes);
        char detail[160];
        snprintf(detail, sizeof(detail), "http_status=%ld bytes=%llu error_code=%ld json_valid=%s",
                 (long)http.statusCode, (unsigned long long)bytes.length, (long)error.code,
                 value ? "true" : "false");
        shuttle_diagnostic_stage_end(stageName, stageStarted,
            value ? "ok" : error.code == NSURLErrorCancelled ? "cancelled" :
            error ? "network-error" : "invalid-response", detail);
        if (error.code == NSURLErrorCancelled) return;
        dispatch_async(dispatch_get_main_queue(), ^{ completion(value, bytes); });
    }] resume];
}

- (void)refresh
{
    if (self.pendingChecks || self.downloading) return;
    shuttle_diagnostic_event("16-update-check", "begin", "local_game_start_remains_available=true");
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
       bundledResources:(NSURL *)bundledResources stageStarted:(uint64_t)stageStarted
{
    NSHTTPURLResponse *http = (NSHTTPURLResponse *)response;
    NSURL *package = nil;
    BOOL preserveFailed = NO;
    BOOL trustedOrigin = [http.URL.scheme isEqual:@"https"] &&
        ([http.URL.host isEqual:@"release-assets.githubusercontent.com"] ||
         [http.URL.host isEqual:@"down.pvz2shuttle.cn"] || [http.URL isEqual:[NSURL URLWithString:asset[@"url"]]]);
    BOOL integrityOK = !error && (http.statusCode == 200 || http.statusCode == 206) && trustedOrigin &&
        verify_download(temporary, asset[@"size"], asset[@"digest"]);
    if (integrityOK) {
        preserveFailed = bundledResources && !shuttle_preserve_bundled_inputs(bundledResources, data);
        NSURL *folder = [data URLByAppendingPathComponent:@"updates" isDirectory:YES];
        NSFileManager *files = NSFileManager.defaultManager;
        if (!preserveFailed && [files createDirectoryAtURL:folder withIntermediateDirectories:YES attributes:nil error:NULL]) {
            NSURL *target = [folder URLByAppendingPathComponent:[NSUUID.UUID.UUIDString stringByAppendingPathExtension:@"pkg"]];
            if ([files moveItemAtURL:temporary toURL:target error:NULL]) package = target;
        }
    }
    char detail[192];
    snprintf(detail, sizeof(detail), "http_status=%ld expected_bytes=%llu trusted_origin=%s integrity=%s error_code=%ld",
             (long)http.statusCode, (unsigned long long)[asset[@"size"] unsignedLongLongValue],
             trustedOrigin ? "true" : "false", integrityOK ? "passed" : "failed", (long)error.code);
    shuttle_diagnostic_stage_end("19-installer-download", stageStarted,
        error.code == NSURLErrorCancelled ? "cancelled" : package ? "verified" : preserveFailed ? "preserve-failed" : "failed",
        detail);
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
    uint64_t stageStarted = shuttle_diagnostic_stage_begin("19-installer-download");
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
            [self finishDownload:temporary response:response error:error owner:owner asset:asset data:data bundledResources:bundledResources stageStarted:stageStarted];
        }]
        : [self.session downloadTaskWithURL:url completionHandler:^(NSURL *temporary, NSURLResponse *response, NSError *error) {
        [self finishDownload:temporary response:response error:error owner:owner asset:asset data:data bundledResources:bundledResources stageStarted:stageStarted];
    }];
    self.downloadTask = task;
    self.lastProgressLog = 0;
    shuttle_diagnostic_event("19-installer-download", resumeData ? "resuming" : "starting",
                             resumeData ? "resume_data_available=true" : "resume_data_available=false");
    [self.downloadTask resume];
}

- (void)startWithHighResolution:(BOOL)high fps:(NSInteger)fps
{
    if (self.closing || !self.apk || (fps != 0 && fps != 30 && fps != 60)) return;
    shuttle_diagnostic_event("05-launch-settings", "selected",
        high ? (fps == 0 ? "resolution=high fps=default" : fps == 30 ? "resolution=high fps=30" : "resolution=high fps=60")
             : (fps == 0 ? "resolution=standard fps=default" : fps == 30 ? "resolution=standard fps=30" : "resolution=standard fps=60"));
    self.closing = YES;
    [self.session invalidateAndCancel];
    [self.metadataSession invalidateAndCancel];
    self.play(high, fps);
}

- (void)userContentController:(WKUserContentController *)controller didReceiveScriptMessage:(WKScriptMessage *)message
{
    if (self.closing) return;
    if (!message.frameInfo.mainFrame) {
        shuttle_diagnostic_event("04-launcher", "message-rejected", "reason=subframe");
        return;
    }
    if (![message.body isKindOfClass:NSDictionary.class]) {
        shuttle_diagnostic_event("04-launcher", "message-rejected", "reason=invalid-body");
        return;
    }
    NSDictionary *data = message.body;
    NSString *action = data[@"action"];
    if (![action isKindOfClass:NSString.class]) {
        shuttle_diagnostic_event("04-launcher", "message-rejected", "reason=invalid-action");
        return;
    }
    if ([action isEqual:@"ready"] && !self.ready) {
        self.ready = YES;
        shuttle_diagnostic_event("04-launcher", "ready", "source=launcher-ui");
        NSString *tag = NSBundle.mainBundle.infoDictionary[@"ShuttleReleaseTag"];
        [self send:@"config" data:@{@"tag":tag ?: @"original-native-26.11.1-t3", @"platform":platform} cached:NO];
        shuttle_launcher_set_inputs(self, self.apk);
    } else if ([action isEqual:@"inputs"] && !self.apk) {
        self.selectInputs();
    } else if ([action isEqual:@"refresh"]) {
        [self refresh];
    } else if ([action isEqual:@"saves"]) {
        self.saves();
    } else if ([action isEqual:@"export-diagnostics"]) {
        [self send:@"diagnostics" data:@(export_diagnostics()) cached:NO];
    } else if ([action isEqual:@"show-log"]) {
        NSURL *log = [NSURL fileURLWithPath:[NSHomeDirectory() stringByAppendingPathComponent:@"Library/Logs/PvZ2SHUTTLE-OriginalNative/shuttle-startup.log"]];
        [NSWorkspace.sharedWorkspace openURL:log];
    } else if ([action isEqual:@"manifest-verified"]) {
        self.latestManifestVerified = YES;
        shuttle_diagnostic_event("17-release-manifest", "verified", "signature=ed25519");
    } else if ([action isEqual:@"fallback-release"]) {
        shuttle_diagnostic_event("17-release-manifest", "rejected", "signature-or-schema-invalid; api-fallback=true");
        [self fetch:releaseURL completion:^(NSDictionary *release, NSData *bytes) {
            (void)bytes;
            if (!self || self.closing) return;
            self.latestRelease = release;
            [self send:@"release" data:release cached:NO];
        }];
    } else if ([action isEqual:@"cancel-download"] && self.downloading) {
        shuttle_diagnostic_event("19-installer-download", "cancellation-requested", "partial-download-resume-enabled=true");
        [self.downloadTask cancelByProducingResumeData:^(NSData *resumeData) {
            if (resumeData) [resumeData writeToURL:self.downloadResumeURL options:NSDataWritingAtomic error:NULL];
        }];
    } else if ([action isEqual:@"play"] && self.apk && [data[@"fps"] isKindOfClass:NSNumber.class] &&
               [data[@"high"] isKindOfClass:NSNumber.class]) {
        shuttle_diagnostic_event("04-launcher", "play-accepted", "source=launcher-ui");
        BOOL low = [data[@"lowMemory"] isEqual:@YES];
        setenv("SHUTTLE_LOW_MEMORY", low ? "1" : "0", 1);
        [self startWithHighResolution:low ? NO : [data[@"high"] boolValue] fps:low ? 30 : [data[@"fps"] integerValue]];
    } else if ([action isEqual:@"download"]) {
        [self download:data];
    }
}

- (void)webView:(WKWebView *)view decidePolicyForNavigationAction:(WKNavigationAction *)action
    decisionHandler:(void (^)(WKNavigationActionPolicy))decision
{
    // loadHTMLString can report its synthetic base URL instead of about:blank.
    // The bridge belongs only to the initial, in-memory main document.
    NSString *address = action.request.URL.absoluteString;
    BOOL allowed = self.awaitingInitialPage && view == self.web && action.targetFrame.mainFrame &&
        action.navigationType == WKNavigationTypeOther &&
        ([address isEqualToString:launcherOrigin] || [address isEqualToString:@"about:blank"]);
    if (allowed) self.awaitingInitialPage = NO;
    shuttle_diagnostic_event("04-launcher", allowed ? "navigation-allowed" : "navigation-rejected",
        [address isEqualToString:launcherOrigin] ? "document=launcher" :
        [address isEqualToString:@"about:blank"] ? "document=blank" : "document=other");
    decision(allowed ? WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
}

- (void)webView:(WKWebView *)view didFinishNavigation:(WKNavigation *)navigation
{
    self.awaitingInitialPage = NO;
    shuttle_diagnostic_event("04-launcher", "loaded", self.ready ? "bridge=ready" : "bridge=pending");
}

- (void)webView:(WKWebView *)view didFailProvisionalNavigation:(WKNavigation *)navigation withError:(NSError *)error
{
    shuttle_diagnostic_event("04-launcher", "load-failed",
        [[NSString stringWithFormat:@"error_code=%ld", (long)error.code] UTF8String]);
}

- (void)webView:(WKWebView *)view didFailNavigation:(WKNavigation *)navigation withError:(NSError *)error
{
    shuttle_diagnostic_event("04-launcher", "navigation-failed",
        [[NSString stringWithFormat:@"error_code=%ld", (long)error.code] UTF8String]);
}

- (void)webViewWebContentProcessDidTerminate:(WKWebView *)view
{
    shuttle_diagnostic_event("04-launcher", "web-process-exited", NULL);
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
    launcher.awaitingInitialPage = YES;
    [launcher.web loadHTMLString:page baseURL:[NSURL URLWithString:launcherOrigin]];
    fprintf(stderr, "stage=03-inputs status=%s\n", apk ? "ready" : "missing");
#if defined(SHUTTLE_TEST_AUTOPLAY)
    if (apk) dispatch_async(dispatch_get_main_queue(), ^{
        fprintf(stderr, "SHUTTLE test: launcher view mounted, starting installed host\n");
        [launcher startWithHighResolution:NO fps:30];
    });
#endif
    return launcher;
}

void shuttle_launcher_set_inputs(NSView *view, NSURL *apk)
{
    ShuttleLauncher *launcher = (ShuttleLauncher *)view;
    launcher.apk = apk;
    if (!launcher.ready) return;
    BOOL bundled = ![NSBundle.mainBundle.infoDictionary[@"ShuttlePublicBuild"] boolValue];
    [launcher send:@"inputs" data:@{@"ready":@(apk != nil), @"bundled":@(bundled)} cached:NO];
    shuttle_diagnostic_event("04-launcher", apk ? "inputs-ready" : "inputs-missing",
                             bundled ? "source=bundled" : "source=installed");
    if (!apk) return;
    __weak ShuttleLauncher *owner = launcher;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        NSString *image = background_image(apk);
        if (!image) return;
        dispatch_async(dispatch_get_main_queue(), ^{ [owner send:@"background" data:image cached:NO]; });
    });
}
