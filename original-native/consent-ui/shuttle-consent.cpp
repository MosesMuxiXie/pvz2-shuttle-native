/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "shuttle-consent.h"
#include "desktop-input.js.h"

#include <shlobj.h>
#include <shlwapi.h>
#include <wrl.h>
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include <cstdio>
#include <deque>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <utility>

namespace {

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;

constexpr wchar_t kWindowClass[] = L"ShuttleConsentWebView2";
constexpr wchar_t kPage[] = L"consent://shuttle-form/index.html";
constexpr wchar_t kScript[] = L"consent://shuttle-form/startup.js";
constexpr std::wstring_view kMessagePrefix = L"consent://consent/?";
constexpr char kDesktopMarkup[] = R"(
<style>#overlay { overflow: auto; }</style>
<script defer src="consent://shuttle-form/startup.js"></script>
)";
constexpr UINT kInitialize = WM_APP;
constexpr UINT kDispatch = WM_APP + 1;
constexpr HRESULT kCancelled = HRESULT_FROM_WIN32(ERROR_CANCELLED);

struct FreeCOMString {
    void operator()(wchar_t *value) const noexcept { CoTaskMemFree(value); }
};
using COMString = std::unique_ptr<wchar_t, FreeCOMString>;

HRESULT report_webview_error(HRESULT result, const char *operation)
{
    if (FAILED(result)) {
        std::fprintf(stderr, "WebView2 %s failed (0x%08lx)\n", operation,
                     static_cast<unsigned long>(result));
    }
    return result;
}

void append_js_string(std::string &script, std::string_view text)
{
    constexpr char digits[] = "0123456789abcdef";
    script += '"';
    for (unsigned char ch : text) {
        if (ch == '"' || ch == '\\') {
            script += '\\';
            script += static_cast<char>(ch);
        } else if (ch < 0x20) {
            script += "\\u00";
            script += digits[ch >> 4];
            script += digits[ch & 0xf];
        } else {
            script += static_cast<char>(ch);
        }
    }
    script += '"';
}

HRESULT to_utf8(std::wstring_view input, std::string &output)
{
    const int length = static_cast<int>(input.size());
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                                         input.data(), length, nullptr, 0, nullptr, nullptr);
    if (!size) return HRESULT_FROM_WIN32(GetLastError());
    output.resize(size);
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, input.data(), length,
                             output.data(), size, nullptr, nullptr)) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    return S_OK;
}

class ConsentWindow : public std::enable_shared_from_this<ConsentWindow> {
public:
    ConsentWindow(HWND parent, std::string_view html, std::string_view info,
                  shuttle_consent_event_fn callback, void *context)
        : thread_(GetCurrentThreadId()), parent_(parent), callback_(callback), context_(context),
          html_(html), script_(kDesktopInput)
    {
        html_ += kDesktopMarkup;
        script_ += '(';
        append_js_string(script_, info);
        script_ += ");";
    }

    HRESULT create()
    {
        HMODULE module = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               kWindowClass, &module)) {
            return HRESULT_FROM_WIN32(GetLastError());
        }
        WNDCLASSW window_class{};
        window_class.lpfnWndProc = procedure;
        window_class.hInstance = module;
        window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        window_class.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        window_class.lpszClassName = kWindowClass;
        if (!RegisterClassW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return HRESULT_FROM_WIN32(GetLastError());
        }

        // An embedded form uses this hidden child for its own dispatch messages.
        // Its WebView is parented directly to the game window so it can show the
        // game beneath the original HTML backdrop.
        const DWORD style = parent_ ? WS_CHILD : WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
        const int position = parent_ ? 0 : CW_USEDEFAULT;
        const int width = parent_ ? 0 : 1200;
        const int height = parent_ ? 0 : 690;
        window_ = CreateWindowExW(0, kWindowClass, L"PvZ 2 SHUTTLE",
                                  style, position, position, width, height,
                                  parent_, nullptr, module, this);
        if (!window_) return HRESULT_FROM_WIN32(GetLastError());
        if (!PostMessageW(window_, kInitialize, 0, 0)) {
            const HRESULT error = HRESULT_FROM_WIN32(GetLastError());
            close();
            return error;
        }
        opened_ = true;
        return S_OK;
    }

    bool on_opening_thread() const noexcept
    {
        return GetCurrentThreadId() == thread_;
    }

    void resize()
    {
        update_bounds();
        if (controller_) controller_->NotifyParentWindowPositionChanged();
    }

    void close()
    {
        callback_ = nullptr;
        events_.clear();
        if (window_ && !destroying_) {
            DestroyWindow(window_);
        }
    }

private:
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
    {
        if (message == WM_NCCREATE) {
            const auto create = reinterpret_cast<CREATESTRUCTW *>(lparam);
            auto self = static_cast<ConsentWindow *>(create->lpCreateParams);
            self->window_ = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        auto self = reinterpret_cast<ConsentWindow *>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!self) return DefWindowProcW(window, message, wparam, lparam);
        const auto lifetime = self->shared_from_this();

        switch (message) {
        case kInitialize:
            if (!self->parent_) ShowWindow(window, SW_SHOWNORMAL);
            try {
                self->fail_if_needed(self->initialize());
            } catch (const std::bad_alloc &) {
                self->fail_if_needed(E_OUTOFMEMORY);
            }
            return 0;
        case kDispatch:
            self->dispatch();
            return 0;
        case WM_SIZE:
            self->update_bounds();
            return 0;
        case WM_MOVE:
            if (self->controller_) self->controller_->NotifyParentWindowPositionChanged();
            break;
        case WM_SETFOCUS:
            self->focus_webview();
            return 0;
        case WM_CLOSE:
            self->fail_if_needed(kCancelled);
            return 0;
        case WM_DESTROY:
            self->destroying_ = true;
            if (self->controller_) self->controller_->Close();
            self->controller_.Reset();
            self->environment_.Reset();
            break;
        case WM_NCDESTROY:
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            self->window_ = nullptr;
            if (self->opened_ && self->callback_) {
                self->events_.clear();
                self->error_ = kCancelled;
                self->dispatch();
            }
            break;
        }
        return DefWindowProcW(window, message, wparam, lparam);
    }

    HRESULT initialize()
    {
        HRESULT hr = S_OK;
        std::wstring user_data;
        DWORD size = GetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", nullptr, 0);
        if (size) {
            user_data.resize(size);
            const DWORD length = GetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER",
                                                         user_data.data(), size);
            if (!length || length >= size) return HRESULT_FROM_WIN32(GetLastError());
            user_data.resize(length);
        } else {
            LPWSTR raw_directory = nullptr;
            hr = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw_directory);
            const COMString local_directory(raw_directory);
            if (FAILED(hr)) return hr;
            user_data.assign(local_directory.get());
            // WebView2 rejects a shared browser process with incompatible host DPI settings.
            user_data += parent_ ? L"\\PvZ2SHUTTLE\\ConsentWebView2Game"
                                 : L"\\PvZ2SHUTTLE\\ConsentWebView2Demo";
        }
        if (user_data.empty()) return E_INVALIDARG;

        auto options = Make<CoreWebView2EnvironmentOptions>();
        auto scheme = Make<CoreWebView2CustomSchemeRegistration>(L"consent");
        if (!options || !scheme) return E_OUTOFMEMORY;
        hr = scheme->put_HasAuthorityComponent(TRUE);
        if (FAILED(hr)) return hr;
        hr = scheme->put_TreatAsSecure(TRUE);
        if (FAILED(hr)) return hr;
        LPCWSTR origins[] = {L"consent://shuttle-form"};
        hr = scheme->SetAllowedOrigins(1, origins);
        if (FAILED(hr)) return hr;
        ICoreWebView2CustomSchemeRegistration *schemes[] = {scheme.Get()};
        hr = options->SetCustomSchemeRegistrations(1, schemes);
        if (FAILED(hr)) return hr;

        auto complete = Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [weak = weak_from_this()](HRESULT result, ICoreWebView2Environment *environment) {
                if (const auto self = weak.lock(); self && self->window_) {
                    if (SUCCEEDED(result)) {
                        result = environment ? self->create_controller(environment) : E_UNEXPECTED;
                    } else {
                        report_webview_error(result, "environment creation completion");
                    }
                    self->fail_if_needed(result);
                }
                return S_OK;
            });
        if (!complete) return E_OUTOFMEMORY;
        hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, user_data.c_str(), options.Get(),
                                                       complete.Get());
        return report_webview_error(hr, "CreateCoreWebView2EnvironmentWithOptions");
    }

    HRESULT create_controller(ICoreWebView2Environment *environment)
    {
        environment_ = environment;
        auto complete = Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
            [weak = weak_from_this()](HRESULT result, ICoreWebView2Controller *controller) {
                if (const auto self = weak.lock(); self && self->window_) {
                    if (SUCCEEDED(result)) {
                        result = report_webview_error(controller ? self->attach(controller) : E_UNEXPECTED,
                                                      "controller setup");
                    } else {
                        report_webview_error(result, "controller creation completion");
                    }
                    self->fail_if_needed(result);
                } else if (controller) {
                    controller->Close();
                }
                return S_OK;
            });
        if (!complete) return E_OUTOFMEMORY;
        return report_webview_error(environment->CreateCoreWebView2Controller(host_window(), complete.Get()),
                                    "CreateCoreWebView2Controller");
    }

    HRESULT attach(ICoreWebView2Controller *controller)
    {
        controller_ = controller;
        update_bounds();

        ComPtr<ICoreWebView2Controller2> controller2;
        if (SUCCEEDED(controller_.As(&controller2))) {
            const BYTE alpha = parent_ ? 0 : 255;
            controller2->put_DefaultBackgroundColor({alpha, 0, 0, 0});
        }

        ComPtr<ICoreWebView2> webview;
        HRESULT hr = controller->get_CoreWebView2(&webview);
        if (FAILED(hr)) return hr;

        ComPtr<ICoreWebView2Settings> settings;
        hr = webview->get_Settings(&settings);
        if (FAILED(hr)) return hr;
        settings->put_AreDefaultContextMenusEnabled(FALSE);
        settings->put_AreDevToolsEnabled(FALSE);
        ComPtr<ICoreWebView2Settings3> settings3;
        if (SUCCEEDED(settings.As(&settings3))) {
            settings3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
        }

        ComPtr<ICoreWebView2_22> filtered_webview;
        hr = webview.As(&filtered_webview);
        if (FAILED(hr)) return hr;
        hr = filtered_webview->AddWebResourceRequestedFilterWithRequestSourceKinds(
            L"consent://*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL,
            COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_DOCUMENT);
        if (FAILED(hr)) return hr;

        const auto weak = weak_from_this();
        auto resource = Callback<ICoreWebView2WebResourceRequestedEventHandler>(
            [weak](ICoreWebView2 *, ICoreWebView2WebResourceRequestedEventArgs *args) {
                if (const auto self = weak.lock()) {
                    try {
                        self->fail_if_needed(self->resource_requested(args));
                    } catch (const std::bad_alloc &) {
                        self->fail_if_needed(E_OUTOFMEMORY);
                    }
                }
                return S_OK;
            });
        auto starting = Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) {
                LPWSTR raw_uri = nullptr;
                HRESULT result = args->get_Uri(&raw_uri);
                const COMString uri(raw_uri);
                if (FAILED(result) || !uri || std::wstring_view(uri.get()) != kPage) {
                    args->put_Cancel(TRUE);
                }
                return S_OK;
            });
        auto completed = Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [weak](ICoreWebView2 *, ICoreWebView2NavigationCompletedEventArgs *args) {
                if (const auto self = weak.lock()) {
                    BOOL loaded = FALSE;
                    if (SUCCEEDED(args->get_IsSuccess(&loaded)) && loaded) {
                        if (GetFocus() == self->host_window()) self->focus_webview();
                    } else {
                        COREWEBVIEW2_WEB_ERROR_STATUS status{};
                        args->get_WebErrorStatus(&status);
                        if (status != COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED) {
                            self->fail_if_needed(E_FAIL);
                        }
                    }
                }
                return S_OK;
            });
        auto popup = Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *args) {
                return args->put_Handled(TRUE);
            });
        auto process_failed = Callback<ICoreWebView2ProcessFailedEventHandler>(
            [weak](ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *args) {
                COREWEBVIEW2_PROCESS_FAILED_KIND kind{};
                if (SUCCEEDED(args->get_ProcessFailedKind(&kind)) &&
                    (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED ||
                     kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED)) {
                    if (const auto self = weak.lock()) self->fail_if_needed(E_FAIL);
                }
                return S_OK;
            });
        if (!resource || !starting || !completed || !popup || !process_failed) {
            return E_OUTOFMEMORY;
        }

        // Controller::Close unregisters the view's handlers.
        EventRegistrationToken token{};
        hr = webview->add_WebResourceRequested(resource.Get(), &token);
        if (FAILED(hr)) return hr;
        hr = webview->add_NavigationStarting(starting.Get(), &token);
        if (FAILED(hr)) return hr;
        hr = webview->add_NavigationCompleted(completed.Get(), &token);
        if (FAILED(hr)) return hr;
        hr = webview->add_NewWindowRequested(popup.Get(), &token);
        if (FAILED(hr)) return hr;
        hr = webview->add_ProcessFailed(process_failed.Get(), &token);
        if (FAILED(hr)) return hr;
        return webview->Navigate(kPage);
    }

    HRESULT resource_requested(ICoreWebView2WebResourceRequestedEventArgs *args)
    {
        ComPtr<ICoreWebView2WebResourceRequest> request;
        HRESULT hr = args->get_Request(&request);
        if (FAILED(hr)) return hr;
        LPWSTR raw_uri = nullptr;
        hr = request->get_Uri(&raw_uri);
        const COMString uri(raw_uri);
        if (FAILED(hr)) return hr;
        if (!uri) return E_UNEXPECTED;
        const std::wstring_view address(uri.get());

        std::string event;
        HRESULT result = S_OK;
        if (address == kPage) {
            result = respond(args, html_, 200, L"OK",
                L"Content-Type: text/html; charset=utf-8\r\n"
                L"Content-Security-Policy: default-src 'none'; script-src consent: 'unsafe-inline'; "
                L"style-src 'unsafe-inline'; img-src data:; font-src data:; frame-src consent:");
        } else if (address == kScript) {
            result = respond(args, script_, 200, L"OK",
                             L"Content-Type: text/javascript; charset=utf-8");
        } else if (address.substr(0, kMessagePrefix.size()) == kMessagePrefix) {
            result = to_utf8(address, event);
            if (SUCCEEDED(result)) {
                // A document response lets the form's iframe onload remove it.
                result = respond(args, "<!doctype html>", 200, L"OK",
                                 L"Content-Type: text/html; charset=utf-8");
            }
            if (SUCCEEDED(result) && callback_ && SUCCEEDED(error_)) {
                events_.push_back(std::move(event));
                schedule_dispatch();
            }
        } else {
            result = respond(args, {}, 404, L"Not Found", L"Content-Type: text/plain");
        }
        return result;
    }

    HRESULT respond(ICoreWebView2WebResourceRequestedEventArgs *args, std::string_view data,
                    int status, LPCWSTR reason, LPCWSTR headers)
    {
        if (data.size() > (std::numeric_limits<UINT>::max)()) return E_INVALIDARG;
        ComPtr<IStream> content;
        if (!data.empty()) {
            content.Attach(SHCreateMemStream(reinterpret_cast<const BYTE *>(data.data()),
                                              static_cast<UINT>(data.size())));
            if (!content) return E_OUTOFMEMORY;
        }
        ComPtr<ICoreWebView2WebResourceResponse> response;
        HRESULT hr = environment_->CreateWebResourceResponse(content.Get(), status, reason,
                                                              headers, &response);
        if (FAILED(hr)) return hr;
        return args->put_Response(response.Get());
    }

    void update_bounds()
    {
        if (!controller_) return;
        RECT bounds{};
        if (GetClientRect(host_window(), &bounds)) controller_->put_Bounds(bounds);
    }

    HWND host_window() const noexcept { return parent_ ? parent_ : window_; }

    void focus_webview()
    {
        if (controller_) controller_->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    }

    void fail_if_needed(HRESULT error)
    {
        if (SUCCEEDED(error) || FAILED(error_) || !callback_) return;
        error_ = error;
        schedule_dispatch();
    }

    void schedule_dispatch()
    {
        if (window_ && !dispatching_ && !dispatch_pending_) {
            dispatch_pending_ = PostMessageW(window_, kDispatch, 0, 0) != FALSE;
        }
    }

    void dispatch()
    {
        dispatch_pending_ = false;
        if (dispatching_) return;
        dispatching_ = true;
        while (callback_ && !events_.empty()) {
            auto event = std::move(events_.front());
            events_.pop_front();
            callback_(context_, event.c_str(), S_OK);
        }
        if (callback_ && FAILED(error_)) {
            const auto callback = std::exchange(callback_, nullptr);
            callback(context_, nullptr, error_);
            if (window_ && !destroying_) DestroyWindow(window_);
        }
        dispatching_ = false;
    }

    DWORD thread_;
    HWND parent_;
    shuttle_consent_event_fn callback_;
    void *context_;
    HWND window_ = nullptr;
    std::string html_;
    std::string script_;
    ComPtr<ICoreWebView2Environment> environment_;
    ComPtr<ICoreWebView2Controller> controller_;
    std::deque<std::string> events_;
    HRESULT error_ = S_OK;
    bool opened_ = false;
    bool destroying_ = false;
    bool dispatching_ = false;
    bool dispatch_pending_ = false;
};

} // namespace

struct shuttle_consent {
    std::shared_ptr<ConsentWindow> window;
};

HRESULT WINAPI shuttle_consent_open(HWND parent, const char *html_utf8, const char *info_json_utf8,
                                    shuttle_consent_event_fn callback, void *context,
                                    shuttle_consent **out)
{
    if (!out) return E_POINTER;
    *out = nullptr;
    if (!html_utf8 || !*html_utf8 || !info_json_utf8 || !callback) return E_INVALIDARG;
    if (parent && GetWindowThreadProcessId(parent, nullptr) != GetCurrentThreadId()) {
        return RPC_E_WRONG_THREAD;
    }
    APTTYPE apartment{};
    APTTYPEQUALIFIER qualifier{};
    HRESULT hr = CoGetApartmentType(&apartment, &qualifier);
    if (FAILED(hr)) return hr;
    if (apartment != APTTYPE_STA && apartment != APTTYPE_MAINSTA) return RPC_E_WRONG_THREAD;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, html_utf8, -1, nullptr, 0) ||
        !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, info_json_utf8, -1, nullptr, 0)) {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    try {
        auto form = std::make_unique<shuttle_consent>();
        form->window = std::make_shared<ConsentWindow>(parent, html_utf8, info_json_utf8,
                                                        callback, context);
        hr = form->window->create();
        if (FAILED(hr)) return hr;
        *out = form.release();
        return S_OK;
    } catch (const std::bad_alloc &) {
        return E_OUTOFMEMORY;
    }
}

void WINAPI shuttle_consent_resize(shuttle_consent *form)
{
    if (form && form->window->on_opening_thread()) form->window->resize();
}

void WINAPI shuttle_consent_close(shuttle_consent *form)
{
    if (!form || !form->window->on_opening_thread()) return;
    const std::unique_ptr<shuttle_consent> handle(form);
    handle->window->close();
}
