// SPDX-License-Identifier: GPL-2.0-or-later
#import <AppKit/AppKit.h>
#import <WebKit/WebKit.h>
#include "../consent-host.h"
#include "../consent-ui/desktop-input.js.h"

char *shuttle_mac_data_uri(const char *mime, const unsigned char *bytes, size_t size)
{
    @autoreleasepool {
        NSData *data = [NSData dataWithBytesNoCopy:(void *)bytes length:size freeWhenDone:NO];
        NSString *uri = [@(mime) stringByAppendingString:[data base64EncodedStringWithOptions:0]];
        return strdup(uri.UTF8String);
    }
}

@interface ShuttleConsent : NSObject <WKURLSchemeHandler, WKNavigationDelegate>
@property(nonatomic, strong) WKWebView *view;
@property(nonatomic, copy) NSString *html;
@property(nonatomic) shuttle_consent_notify_fn notify;
@property(nonatomic) void *context;
@end

static ShuttleConsent *active;

bool shuttle_consent_visible(void) { return active != nil; }

@implementation ShuttleConsent
- (void)finish:(int)kind value:(NSString *)value
{
    if (active != self) return;
    NSView *owner = self.view.superview;
    [self.view removeFromSuperview];
    self.view.navigationDelegate = nil;
    self.view = nil;
    self.notify(kind, value.UTF8String, self.context);
    active = nil;
    [owner.window makeFirstResponder:owner];
}
- (void)webView:(WKWebView *)webView startURLSchemeTask:(id<WKURLSchemeTask>)task
{
    NSURL *url = task.request.URL;
    BOOL page = [url.host isEqualToString:@"shuttle-form"] && [url.path isEqualToString:@"/index.html"];
    BOOL message = [url.host isEqualToString:@"consent"] && [url.path isEqualToString:@"/"];
    if (!page && !message) {
        [task didFailWithError:[NSError errorWithDomain:NSURLErrorDomain code:NSURLErrorUnsupportedURL userInfo:nil]];
        return;
    }
    NSData *body = [(page ? self.html : @"<!doctype html>") dataUsingEncoding:NSUTF8StringEncoding];
    [task didReceiveResponse:[[NSURLResponse alloc] initWithURL:url MIMEType:@"text/html"
        expectedContentLength:body.length textEncodingName:@"utf-8"]];
    [task didReceiveData:body];
    [task didFinish];
    if (!message) return;
    NSMutableDictionary *fields = [NSMutableDictionary dictionary];
    for (NSURLQueryItem *item in [NSURLComponents componentsWithURL:url resolvingAgainstBaseURL:NO].queryItems)
        if (item.value) fields[item.name] = item.value;
    dispatch_async(dispatch_get_main_queue(), ^{
        if (active != self) return;
        NSString *action = fields[@"action"], *value = fields[@"status"];
        if ([action isEqual:@"browser"]) {
            NSURL *link = [NSURL URLWithString:fields[@"url"] ?: @""];
            if (link.host.length && [@[@"http", @"https"] containsObject:link.scheme.lowercaseString])
                [NSWorkspace.sharedWorkspace openURL:link];
        } else if (value.length && [action isEqual:@"event"]) {
            self.notify(SHUTTLE_CONSENT_EVENT, value.UTF8String, self.context);
        } else if (value.length && [action isEqual:@"dismiss"]) {
            [self finish:SHUTTLE_CONSENT_SUBMITTED value:value];
        } else if ([action isEqual:@"load_complete"] && [value hasPrefix:@"Error:"]) {
            [self finish:SHUTTLE_CONSENT_CLOSED value:nil];
        }
    });
}
- (void)webView:(WKWebView *)view stopURLSchemeTask:(id<WKURLSchemeTask>)task {}
- (void)webView:(WKWebView *)view decidePolicyForNavigationAction:(WKNavigationAction *)action
    decisionHandler:(void (^)(WKNavigationActionPolicy))decide
{
    NSString *scheme = action.request.URL.scheme;
    decide([scheme isEqual:@"consent"] || [scheme isEqual:@"about"] ?
           WKNavigationActionPolicyAllow : WKNavigationActionPolicyCancel);
}
- (void)webView:(WKWebView *)view didFailProvisionalNavigation:(WKNavigation *)nav withError:(NSError *)error
{
    [self finish:SHUTTLE_CONSENT_CLOSED value:nil];
}
- (void)webViewWebContentProcessDidTerminate:(WKWebView *)view
{
    [self finish:SHUTTLE_CONSENT_CLOSED value:nil];
}
@end

void shuttle_show_consent(const char *html, const char *config,
                          shuttle_consent_notify_fn notify, void *context)
{
    NSString *page = html ? [NSString stringWithUTF8String:html] : nil;
    NSString *info = config ? [NSString stringWithUTF8String:config] : nil;
    dispatch_async(dispatch_get_main_queue(), ^{
        NSView *owner = NSApp.mainWindow.contentView;
        if (!owner || !page || !info || active) {
            notify(SHUTTLE_CONSENT_CLOSED, NULL, context);
            return;
        }
        active = [ShuttleConsent new];
        active.notify = notify;
        active.context = context;
        active.html = [page stringByAppendingString:@"<style>#overlay{overflow:auto}</style>"];
        WKWebViewConfiguration *settings = [WKWebViewConfiguration new];
        [settings setURLSchemeHandler:active forURLScheme:@"consent"];
        NSData *json = [NSJSONSerialization dataWithJSONObject:@[info] options:0 error:nil];
        NSString *args = [[NSString alloc] initWithData:json encoding:NSUTF8StringEncoding];
        NSString *script = [NSString stringWithFormat:@"%@(...%@);", @(kDesktopInput), args];
        [settings.userContentController addUserScript:[[WKUserScript alloc] initWithSource:script
            injectionTime:WKUserScriptInjectionTimeAtDocumentStart forMainFrameOnly:YES]];
        active.view = [[WKWebView alloc] initWithFrame:owner.bounds configuration:settings];
        active.view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        active.view.navigationDelegate = active;
        [owner addSubview:active.view];
        [owner.window makeFirstResponder:active.view];
        [active.view loadRequest:[NSURLRequest requestWithURL:[NSURL URLWithString:@"consent://shuttle-form/index.html"]]];
    });
}
