/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <wrl.h>
#include <WebView2.h>
#include "../installer/diagnostics.h"
#include "../installer/update-path.h"
#include "../diagnostic-summary.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <regex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
constexpr UINT deliver = WM_APP + 17;
constexpr UINT open_saves = WM_APP + 18;
constexpr size_t metadata_limit = 1024 * 1024;
constexpr wchar_t notice_cache[] = L"game-data\\config\\official-notices.json";
constexpr wchar_t notice_temp[] = L"game-data\\config\\official-notices.tmp";
constexpr wchar_t hostname[] = L"shuttle-launcher.example";
constexpr wchar_t origin[] = L"https://shuttle-launcher.example/index.html";
constexpr wchar_t news_url[] = L"https://down.pvz2shuttle.cn/manifest.json";
constexpr wchar_t release_manifest_url[] = L"https://github.com/MosesMuxiXie/pvz2-shuttle-native/releases/latest/download/desktop-release-manifest.json";
constexpr wchar_t repo[] = L"MosesMuxiXie/pvz2-shuttle-native";
#if defined(_M_ARM64)
constexpr wchar_t platform[] = L"Windows-arm64";
#else
constexpr wchar_t platform[] = L"Windows-x64";
#endif

std::mutex launcher_log_mutex;

std::wstring launcher_log_path(const wchar_t *name)
{
    wchar_t path[MAX_PATH];
    if (!shuttle_diagnostic_log_path(path, ARRAYSIZE(path), name)) return name;
    return path;
}

bool export_diagnostics(HWND owner)
{
    wchar_t file[112];
    swprintf_s(file, L"SHUTTLE-diagnostics-%lu-%llu.txt", GetCurrentProcessId(), GetTickCount64());
    const auto destination = launcher_log_path(file);
    FILE *out = nullptr;
    if (destination == file || _wfopen_s(&out, destination.c_str(), L"wbx") || !out) return false;
    int rows = 0;
    bool ok = fputs("PvZ 2 SHUTTLE t3 - Windows\n", out) >= 0;
    for (const auto name : {L"shuttle-startup.log", L"shuttle-startup.previous.log", L"shuttle-startup.fallback.log",
                            L"shuttle-launcher.log", L"shuttle-runtime.log", L"shuttle-crash.log",
                            L"shuttle-memory.log", L"shuttle-network.log"}) {
        FILE *in = nullptr;
        if (_wfopen_s(&in, launcher_log_path(name).c_str(), L"rb") || !in) continue;
        if (fprintf(out, "\n[%ls]\n", name) < 0) ok = false;
        const int n = shuttle_summary_write(in, out);
        fclose(in);
        if (n < 0) ok = false;
        rows += n;
    }
    if (fclose(out) || !ok || !rows) return false;
    return reinterpret_cast<INT_PTR>(ShellExecuteW(owner, L"open", destination.c_str(), nullptr,
                                                    nullptr, SW_SHOWNORMAL)) > 32;
}

void launcher_log(const char *event, const char *detail)
{
    std::lock_guard<std::mutex> guard(launcher_log_mutex);
    const auto path = launcher_log_path(L"shuttle-launcher.log");
    const auto previous = launcher_log_path(L"shuttle-launcher.previous.log");
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        OutputDebugStringA("LOG-001: could not open launcher diagnostic log\r\n");
        return;
    }
    LARGE_INTEGER size;
    if (GetFileSizeEx(file, &size) && size.QuadPart > (1ll << 20)) {
        CloseHandle(file);
        if (MoveFileExW(path.c_str(), previous.c_str(), MOVEFILE_REPLACE_EXISTING))
            file = CreateFileW(path.c_str(), FILE_APPEND_DATA,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        else
            file = CreateFileW(path.c_str(), FILE_APPEND_DATA,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) {
            OutputDebugStringA("LOG-001: could not reopen launcher diagnostic log\r\n");
            return;
        }
    }
    SYSTEMTIME now;
    GetSystemTime(&now);
    char line[1024];
    int count = snprintf(line, sizeof(line),
        "time=%04u-%02u-%02uT%02u:%02u:%02u.%03uZ event=%s %s\r\n",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
        now.wMilliseconds, event ? event : "unknown", detail ? detail : "");
    DWORD written = 0;
    if (count > 0 && (size_t)count < sizeof(line)) {
        if (!WriteFile(file, line, (DWORD)count, &written, nullptr) || written != (DWORD)count)
            OutputDebugStringA("LOG-001: could not write launcher diagnostic log\r\n");
    }
    CloseHandle(file);
}

void launcher_log_download_result(const char *result, uint64_t bytes)
{
    char detail[192];
    snprintf(detail, sizeof(detail), "result=%s bytes=%llu",
             result, (unsigned long long)bytes);
    launcher_log("installer-download", detail);
}

std::string utf8(const std::wstring &value)
{
    if (value.empty()) return {};
    int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(static_cast<size_t>(size), '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), result.data(), size, nullptr, nullptr)) return {};
    for (char &character : result)
        if (character == '\r' || character == '\n' || character == '\t' || character == ' ') character = '_';
    return result;
}

struct RequestTrace {
    ULONGLONG started = GetTickCount64();
    std::string host = "unknown";
    DWORD status = 0;
    DWORD last_error = ERROR_SUCCESS;
    uint64_t transferred = 0;
    bool succeeded = false;
    void capture_error()
    {
        const DWORD observed_error = GetLastError();
        if (!succeeded && observed_error != ERROR_SUCCESS) last_error = observed_error;
    }
    ~RequestTrace()
    {
        char detail[256];
        snprintf(detail, sizeof(detail), "host=%s http_status=%lu win32_error=%lu bytes=%llu duration_ms=%llu result=%s",
                 host.c_str(), (unsigned long)status, (unsigned long)last_error,
                 (unsigned long long)transferred,
                 (unsigned long long)(GetTickCount64() - started), succeeded ? "ok" : "failed");
        launcher_log("network-request", detail);
    }
};

std::wstring utf16(const std::string &bytes)
{
    if (bytes.empty()) return {};
    const int size = static_cast<int>(bytes.size());
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, nullptr, 0);
    if (!length) return {};
    std::wstring text(length, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, text.data(), length);
    return text;
}

std::string read_file(const wchar_t *path, size_t limit)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (size <= 0 || static_cast<uint64_t>(size) > limit) return {};
    std::string bytes(static_cast<size_t>(size), '\0');
    file.seekg(0);
    return file.read(bytes.data(), static_cast<std::streamsize>(bytes.size())) ? bytes : std::string{};
}

struct HttpHandle {
    HINTERNET handle = nullptr;
    ~HttpHandle() { if (handle) WinHttpCloseHandle(handle); }
};

template<class Sink>
bool fetch(const std::wstring &url, uint64_t maximum, bool asset, uint64_t range_start,
           uint64_t *accepted_start, Sink sink, const std::function<void(uint64_t)> &progress = {})
{
    RequestTrace trace;
    HttpHandle session{WinHttpOpen(L"PvZ2SHUTTLE Windows Launcher", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    nullptr, nullptr, 0)};
    if (!session.handle) { trace.capture_error(); return false; }
    if (!WinHttpSetTimeouts(session.handle, 5000, 5000, 15000, 15000)) {
        trace.capture_error();
        return false;
    }
    std::wstring target = url;
    for (int redirect = 0; redirect < 2; ++redirect) {
        URL_COMPONENTS parts{sizeof(parts)};
        parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
        if (!WinHttpCrackUrl(target.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS ||
            parts.nPort != INTERNET_DEFAULT_HTTPS_PORT) { trace.capture_error(); return false; }
        const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
        trace.host = utf8(host);
        if (redirect && host != L"release-assets.githubusercontent.com") return false;
        std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
        if (parts.dwExtraInfoLength) path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
        HttpHandle connection{WinHttpConnect(session.handle, host.c_str(), parts.nPort, 0)};
        if (!connection.handle) { trace.capture_error(); return false; }
        HttpHandle request{WinHttpOpenRequest(connection.handle, L"GET", path.c_str(), nullptr, nullptr,
                                               nullptr, WINHTTP_FLAG_SECURE)};
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        if (!request.handle || !WinHttpSetOption(request.handle, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy)) ||
            (asset && range_start && !WinHttpAddRequestHeaders(request.handle,
                (L"Range: bytes=" + std::to_wstring(range_start) + L"-\r\n").c_str(),
                static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE)) ||
            !WinHttpSendRequest(request.handle, nullptr, 0, nullptr, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.handle, nullptr)) { trace.capture_error(); return false; }
        DWORD status = 0, status_size = sizeof(status);
        if (!WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 nullptr, &status, &status_size, nullptr)) { trace.capture_error(); return false; }
        trace.status = status;
        if ((asset || url == release_manifest_url) && !redirect && (status == 302 || status == 307)) {
            wchar_t location[8192];
            DWORD length = sizeof(location);
            if (!WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_LOCATION, nullptr, location, &length, nullptr)) { trace.capture_error(); return false; }
            target = location;
            continue;
        }
        if (status != 200 && status != 206) return false;
        const uint64_t start = asset && range_start && status == 206 ? range_start : 0;
        if (accepted_start) *accepted_start = start;
        std::vector<char> buffer(128 * 1024);
        uint64_t total = start;
        for (;;) {
            DWORD count = 0;
            if (!WinHttpReadData(request.handle, buffer.data(), static_cast<DWORD>(buffer.size()), &count)) { trace.capture_error(); return false; }
            if (!count) {
                trace.succeeded = total != 0 && (!asset || total == maximum);
                return trace.succeeded;
            }
            total += count;
            trace.transferred = total - start;
            if (progress) progress(total);
            if (total > maximum || !sink(buffer.data(), count)) { trace.capture_error(); return false; }
        }
    }
    return false;
}

std::wstring metadata(const std::wstring &url)
{
    std::string bytes;
    const bool ok = fetch(url, metadata_limit, false, 0, nullptr, [&](const char *data, DWORD count) {
        bytes.append(data, count);
        return true;
    });
    return ok ? utf16(bytes) : std::wstring{};
}

std::wstring verified_installer(const std::wstring &url, const std::wstring &expected, uint64_t size,
                               const std::shared_ptr<std::atomic<bool>> &cancelled,
                               const std::shared_ptr<std::atomic<DWORD>> &failure,
                               const std::function<void(uint64_t)> &progress)
{
    wchar_t temp[MAX_PATH];
    const DWORD length = GetTempPathW(MAX_PATH, temp);
    if (!length || length >= MAX_PATH) return {};
    wchar_t completed[MAX_PATH];
    if (!shuttle_update_directory(completed, MAX_PATH, TRUE)) return {};
    const std::wstring part = std::wstring(temp) + L"Shuttle-" + expected + L".part";
    const std::wstring path = std::wstring(completed) + L"\\Shuttle-" + expected + L".exe";
    if (path.size() >= MAX_PATH) return {};
    HANDLE output = CreateFileW(part.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE) return {};
    LARGE_INTEGER existing_size = {0};
    if (!GetFileSizeEx(output, &existing_size) || existing_size.QuadPart < 0 ||
        static_cast<uint64_t>(existing_size.QuadPart) > size) {
        LARGE_INTEGER zero = {0};
        SetFilePointerEx(output, zero, nullptr, FILE_BEGIN);
        SetEndOfFile(output);
        existing_size.QuadPart = 0;
    }
    uint64_t existing = static_cast<uint64_t>(existing_size.QuadPart);
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    unsigned char digest[32];
    const bool valid = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0 &&
        BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) == 0;
    bool prefix_valid = valid;
    if (prefix_valid && existing) {
        LARGE_INTEGER zero = {0};
        SetFilePointerEx(output, zero, nullptr, FILE_BEGIN);
        char buffer[128 * 1024];
        uint64_t read_total = 0;
        while (read_total < existing) {
            DWORD wanted = static_cast<DWORD>(std::min<uint64_t>(sizeof buffer, existing - read_total));
            DWORD got = 0;
            if (!ReadFile(output, buffer, wanted, &got, nullptr) || !got ||
                BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer), got, 0) != 0) {
                prefix_valid = false;
                break;
            }
            read_total += got;
        }
        LARGE_INTEGER end = existing_size;
        SetFilePointerEx(output, end, nullptr, FILE_BEGIN);
    }
    if (prefix_valid && existing == size) {
        unsigned char complete_digest[32];
        std::wstring complete;
        constexpr wchar_t complete_hex[] = L"0123456789abcdef";
        if (BCryptFinishHash(hash, complete_digest, sizeof(complete_digest), 0) == 0) {
            for (auto byte : complete_digest) { complete += complete_hex[byte >> 4]; complete += complete_hex[byte & 15]; }
            if (complete == expected) {
                if (progress) progress(size);
                if (hash) BCryptDestroyHash(hash);
                if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
                FlushFileBuffers(output);
                CloseHandle(output);
                if (MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return path;
                return {};
            }
        }
        if (hash) BCryptDestroyHash(hash);
        hash = nullptr;
        LARGE_INTEGER zero = {0};
        SetFilePointerEx(output, zero, nullptr, FILE_BEGIN);
        SetEndOfFile(output);
        existing_size.QuadPart = 0;
        existing = 0;
        if (BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) != 0) prefix_valid = false;
    }
    if (!prefix_valid && algorithm) {
        if (hash) BCryptDestroyHash(hash);
        hash = nullptr;
        LARGE_INTEGER zero = {0};
        SetFilePointerEx(output, zero, nullptr, FILE_BEGIN);
        SetEndOfFile(output);
        existing = 0;
        prefix_valid = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) == 0;
    }
    ULARGE_INTEGER free_bytes{};
    if (!GetDiskFreeSpaceExW(temp, &free_bytes, nullptr, nullptr)) {
        if (failure) failure->store(GetLastError());
        if (hash) BCryptDestroyHash(hash);
        if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
        CloseHandle(output);
        return {};
    }
    const uint64_t remaining = size - std::min<uint64_t>(existing, size);
    constexpr uint64_t download_reserve = 32ull * 1024 * 1024;
    if (free_bytes.QuadPart < remaining || free_bytes.QuadPart - remaining < download_reserve) {
        if (failure) failure->store(ERROR_DISK_FULL);
        if (hash) BCryptDestroyHash(hash);
        if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
        CloseHandle(output);
        return {};
    }
    if (prefix_valid && progress) progress(existing);
    uint64_t accepted = existing;
    bool first_chunk = true;
    const bool downloaded = prefix_valid && fetch(url, size, true, existing, &accepted, [&](char *data, DWORD count) {
            if (cancelled && cancelled->load()) return false;
            if (first_chunk && accepted != existing) {
                LARGE_INTEGER zero = {0};
                if (!SetFilePointerEx(output, zero, nullptr, FILE_BEGIN) || !SetEndOfFile(output)) return false;
                if (hash) BCryptDestroyHash(hash);
                hash = nullptr;
                if (BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) != 0) return false;
            }
            first_chunk = false;
            DWORD written = 0;
            if (!WriteFile(output, data, count, &written, nullptr)) {
                const DWORD error = GetLastError();
                if (failure) failure->store(error);
                SetLastError(error);
                return false;
            }
            if (written != count) {
                if (failure) failure->store(ERROR_DISK_FULL);
                SetLastError(ERROR_DISK_FULL);
                return false;
            }
            if (BCryptHashData(hash, reinterpret_cast<PUCHAR>(data), count, 0) != 0) {
                if (failure) failure->store(ERROR_INVALID_DATA);
                SetLastError(ERROR_INVALID_DATA);
                return false;
            }
            return true;
        }, progress) && BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0;
    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    FlushFileBuffers(output);
    CloseHandle(output);
    std::wstring actual;
    constexpr wchar_t hex[] = L"0123456789abcdef";
    if (downloaded) for (auto byte : digest) { actual += hex[byte >> 4]; actual += hex[byte & 15]; }
    if (downloaded && actual == expected && MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return path;
    return {};
}

struct Delivery {
    std::wstring message;
    std::wstring installer;
};

struct Queue {
    std::mutex mutex;
    HWND window = nullptr;
    std::vector<Delivery> pending;

    void post(Delivery item)
    {
        std::lock_guard<std::mutex> guard(mutex);
        if (window) {
            pending.push_back(std::move(item));
            PostMessageW(window, deliver, 0, 0);
        } else if (!item.installer.empty()) {
            DeleteFileW(item.installer.c_str());
        }
    }
};

struct Launcher : std::enable_shared_from_this<Launcher> {
    HWND window = nullptr;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> view;
    std::shared_ptr<Queue> queue = std::make_shared<Queue>();
    std::wstring tag, installer, pending_notice;
    int result = 0;
    int fps = 0;
    bool high = true;
    bool ready = false;
    bool bundled = false;
    bool checking = false;
    bool downloading = false;
    bool initialized = false;
    bool static_manifest_verified = false;
    std::shared_ptr<std::atomic<bool>> download_cancel;
    void (__cdecl *saves)() = nullptr;

    void send(const std::wstring &message)
    {
        if (view) view->PostWebMessageAsString(message.c_str());
    }

    void refresh()
    {
        if (checking) return;
        launcher_log("update-check", "result=started source=static-manifest-plus-notices");
        checking = true;
        static_manifest_verified = false;
        std::thread([out = queue] {
            const auto cached = utf16(read_file(notice_cache, metadata_limit));
            if (!cached.empty()) out->post({L"news-cached\n" + cached, {}});
            const auto news = metadata(news_url);
            launcher_log("update-news", news.empty() ? "result=unavailable cache_fallback=available" : "result=received");
            if (!news.empty()) out->post({L"news\n" + news, {}});
            else if (cached.empty()) out->post({L"news\nnull", {}});
            const auto release_manifest = metadata(release_manifest_url);
            if (!release_manifest.empty()) {
                launcher_log("update-manifest", "result=received verification=pending");
                out->post({L"manifest\n" + release_manifest, {}});
            }
            else {
                launcher_log("update-manifest", "result=unavailable fallback=github-api");
                const auto release = metadata(std::wstring(L"https://api.github.com/repos/") + repo + L"/releases/latest");
                out->post({L"release\n" + (release.empty() ? L"null" : release), {}});
            }
            launcher_log("update-check", "result=completed");
            out->post({L"checked", {}});
        }).detach();
    }

    void download(const std::wstring &command)
    {
        if (downloading) return;
        const std::wregex format(LR"(^download\|((?:https://github\.com/MosesMuxiXie/pvz2-shuttle-native/releases/download/|https://release-assets\.githubusercontent\.com/|https://down\.pvz2shuttle\.cn/)[^|]+)\|sha256:([0-9a-f]{64})\|([0-9]{1,10})$)");
        std::wsmatch match;
        if (!std::regex_match(command, match, format)) { send(L"download\nfalse"); return; }
        const std::wstring url = match[1], digest = match[2];
        const uint64_t size = std::stoull(match[3]);
        if (!size || size >= (1ull << 31) || url.find(platform) == std::wstring::npos ||
            url.size() < 4 || url.substr(url.size() - 4) != L".exe") {
            launcher_log("installer-download", "result=rejected reason=asset_metadata_invalid");
            send(L"download\nfalse");
            return;
        }
        char detail[192];
        snprintf(detail, sizeof(detail), "result=started size=%llu sha256_prefix=%.*ls",
                 (unsigned long long)size, 12, digest.c_str());
        launcher_log("installer-download", detail);
        downloading = true;
        download_cancel = std::make_shared<std::atomic<bool>>(false);
        const auto cancelled = download_cancel;
        const auto failure = std::make_shared<std::atomic<DWORD>>(ERROR_SUCCESS);
        std::thread([out = queue, url, digest, size, cancelled, failure] {
            auto last_report = std::chrono::steady_clock::time_point{};
            auto last_logged = std::chrono::steady_clock::time_point{};
            uint64_t last_logged_bytes = 0;
            const auto progress = [out, size, &last_report, &last_logged, &last_logged_bytes](uint64_t received) {
                const auto now = std::chrono::steady_clock::now();
                if (received < size && last_report.time_since_epoch().count() &&
                    now - last_report < std::chrono::milliseconds(250)) return;
                last_report = now;
                out->post({L"progress\n{\"received\":" + std::to_wstring(received) +
                           L",\"total\":" + std::to_wstring(size) + L"}", {}});
                if (!last_logged.time_since_epoch().count() || received >= size ||
                    now - last_logged >= std::chrono::seconds(5)) {
                    const auto elapsed = last_logged.time_since_epoch().count()
                        ? std::chrono::duration_cast<std::chrono::milliseconds>(now - last_logged).count() : 0;
                    const uint64_t delta = received >= last_logged_bytes ? received - last_logged_bytes : received;
                    const uint64_t rate = elapsed > 0 ? delta * 1000 / static_cast<uint64_t>(elapsed) : 0;
                    char detail[192];
                    snprintf(detail, sizeof(detail), "received_bytes=%llu total_bytes=%llu elapsed_ms=%lld rate_bytes_per_second=%llu",
                             (unsigned long long)received, (unsigned long long)size,
                             static_cast<long long>(elapsed), (unsigned long long)rate);
                    launcher_log("installer-download-progress", detail);
                    last_logged = now;
                    last_logged_bytes = received;
                }
            };
            progress(0);
            auto path = verified_installer(url, digest, size, cancelled, failure, progress);
            const DWORD error = failure->load();
            const bool disk_full = error == ERROR_DISK_FULL || error == ERROR_HANDLE_DISK_FULL;
            if (disk_full) launcher_log("installer-download", "error_code=DISK-001 detail=temporary_space_insufficient");
            launcher_log_download_result(!path.empty() ? "verified" : cancelled->load() ? "cancelled_or_resumable" :
                                         disk_full ? "DISK-001" : "failed",
                                         path.empty() ? 0 : size);
            const std::wstring result = !path.empty() ? L"download\ntrue" :
                disk_full ? L"download\n\"disk-full\"" :
                cancelled->load() ? L"download\n\"cancelled\"" : L"download\nfalse";
            out->post({result, std::move(path)});
        }).detach();
    }

    void cache_notice()
    {
        if (pending_notice.empty()) return;
        const int chars = static_cast<int>(pending_notice.size());
        const int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, pending_notice.data(), chars,
                                             nullptr, 0, nullptr, nullptr);
        if (count > 0 && static_cast<size_t>(count) <= metadata_limit) {
            std::string bytes(count, '\0');
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, pending_notice.data(), chars,
                                bytes.data(), count, nullptr, nullptr);
            CreateDirectoryW(L"game-data", nullptr);
            CreateDirectoryW(L"game-data\\config", nullptr);
            std::ofstream file(notice_temp, std::ios::binary | std::ios::trunc);
            file.write(bytes.data(), count);
            file.close();
            if (!file || !MoveFileExW(notice_temp, notice_cache, MOVEFILE_REPLACE_EXISTING)) DeleteFileW(notice_temp);
        }
        pending_notice.clear();
    }

    void message(const std::wstring &command)
    {
        if (command == L"ready" && !initialized) {
            initialized = true;
            const auto quality_source = [] {
                wchar_t source[96] = {0};
                const DWORD length = GetEnvironmentVariableW(L"SHUTTLE_QUALITY_SOURCE", source, ARRAYSIZE(source));
                return length > 0 && length < ARRAYSIZE(source)
                    ? utf8(source) : std::string("unknown");
            }();
            char profile[224];
            snprintf(profile, sizeof(profile), "initial_resolution=%s source=%s total_memory_threshold_mib=8192",
                     high ? "high" : "standard", quality_source.c_str());
            launcher_log("performance-profile", profile);
            send(L"config\n{\"tag\":\"" + tag + L"\",\"platform\":\"" + platform +
                 L"\",\"high\":" + (high ? L"true" : L"false") + L"}");
            send(std::wstring(L"inputs\n{\"ready\":") + (ready ? L"true" : L"false") +
                 L",\"bundled\":" + (bundled ? L"true" : L"false") + L"}");
        } else if (command == L"refresh") refresh();
        else if (command == L"manifest-verified") {
            static_manifest_verified = true;
            launcher_log("update-manifest", "result=verified signature=ed25519");
        }
        else if (command == L"fallback-release") {
            std::thread([out = queue] {
                const auto release = metadata(std::wstring(L"https://api.github.com/repos/") + repo + L"/releases/latest");
                out->post({L"release\n" + (release.empty() ? L"null" : release), {}});
            }).detach();
        }
        else if (command == L"cache-news") cache_notice();
        else if (command == L"saves") PostMessageW(window, open_saves, 0, 0);
        else if (command == L"export-diagnostics") {
            const bool ok = export_diagnostics(window);
            launcher_log("diagnostics-export", ok ? "result=ok" : "result=failed");
            send(ok ? L"diagnostics\ntrue" : L"diagnostics\nfalse");
        }
        else if (command == L"show-log") {
            const auto startup_log = launcher_log_path(L"shuttle-startup.log");
            const auto launcher_log_file = launcher_log_path(L"shuttle-launcher.log");
            ShellExecuteW(window, L"open", startup_log.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            ShellExecuteW(window, L"open", launcher_log_file.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        else if (command == L"cancel-download" && downloading && download_cancel) {
            launcher_log("installer-download", "result=cancellation_requested");
            download_cancel->store(true);
        }
        else if (command == L"inputs" && !ready) {
            MessageBoxW(window, L"请重新运行 Windows 安装程序并选择有效的 APK 和 OBB。\n"
                                 L"Run Windows Setup again and select the verified APK and OBB.",
                        L"PvZ 2 SHUTTLE", MB_OK | MB_ICONINFORMATION);
            send(L"inputs\n{\"ready\":false,\"bundled\":false}");
        } else if (command.rfind(L"play|", 0) == 0 && ready && !downloading) {
            if ((command.size() != 8 && command.size() != 9) ||
                (command[5] != L'0' && command[5] != L'1' && command[5] != L'2') || command[6] != L'|') return;
            const auto value = command.substr(7);
            if (value != L"0" && value != L"30" && value != L"60") return;
            if (command[5] == L'2' && value != L"30") return;
            SetEnvironmentVariableW(L"SHUTTLE_LOW_MEMORY", command[5] == L'2' ? L"1" : L"0");
            high = command[5] == L'1';
            fps = std::stoi(value);
            launcher_log("launch-settings", high
                ? (fps == 30 ? "resolution=high fps=30" : fps == 60 ? "resolution=high fps=60" : "resolution=high fps=default")
                : (fps == 30 ? "resolution=standard fps=30" : fps == 60 ? "resolution=standard fps=60" : "resolution=standard fps=default"));
            result = 1;
            DestroyWindow(window);
        } else if (command.rfind(L"download|", 0) == 0 && command.size() < 512) download(command);
    }

    void error(HRESULT hr)
    {
        if (!window) return;
        char diagnostic[96];
        snprintf(diagnostic, sizeof(diagnostic), "result=failed hresult=0x%08lx",
                 static_cast<unsigned long>(hr));
        launcher_log("webview2", diagnostic);
        wchar_t detail[240];
        swprintf_s(detail, L"无法打开 SHUTTLE 启动器。请检查 Microsoft Edge WebView2 Runtime。\n\n0x%08lx",
                   static_cast<unsigned long>(hr));
        MessageBoxW(window, detail, L"PvZ 2 SHUTTLE", MB_OK | MB_ICONERROR);
        DestroyWindow(window);
    }

    void init()
    {
        const std::weak_ptr<Launcher> weak = shared_from_this();
        const HRESULT started = CreateCoreWebView2EnvironmentWithOptions(nullptr, L"game-data\\cache\\launcher-webview2", nullptr,
            Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>([weak](HRESULT hr, ICoreWebView2Environment *env) -> HRESULT {
                const auto self = weak.lock();
                if (!self || !self->window) return S_OK;
                if (FAILED(hr) || !env) { self->error(hr); return S_OK; }
                hr = env->CreateCoreWebView2Controller(self->window,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>([weak](HRESULT status, ICoreWebView2Controller *new_controller) -> HRESULT {
                        const auto host = weak.lock();
                        if (!host || !host->window) return S_OK;
                        if (FAILED(status) || !new_controller) { host->error(status); return S_OK; }
                        host->attach(new_controller);
                        return S_OK;
                    }).Get());
                if (FAILED(hr)) self->error(hr);
                return S_OK;
            }).Get());
        if (FAILED(started)) error(started);
    }

    void resize()
    {
        RECT bounds;
        if (controller && GetClientRect(window, &bounds)) controller->put_Bounds(bounds);
    }

    void attach(ICoreWebView2Controller *new_controller)
    {
        controller = new_controller;
        HRESULT hr = controller->get_CoreWebView2(&view);
        if (FAILED(hr)) { error(hr); return; }
        ComPtr<ICoreWebView2_3> local;
        hr = view.As(&local);
        if (SUCCEEDED(hr)) hr = local->SetVirtualHostNameToFolderMapping(
            hostname, L"launcher-ui", COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY);
        if (FAILED(hr)) { error(hr); return; }
        ComPtr<ICoreWebView2Settings> settings;
        if (SUCCEEDED(view->get_Settings(&settings))) {
            settings->put_AreDevToolsEnabled(FALSE);
            settings->put_AreDefaultContextMenusEnabled(FALSE);
            settings->put_AreHostObjectsAllowed(FALSE);
        }
        EventRegistrationToken token;
        view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
                wchar_t *uri = nullptr;
                args->get_Uri(&uri);
                args->put_Cancel(!uri || wcscmp(uri, origin) != 0);
                CoTaskMemFree(uri);
                return S_OK;
            }).Get(), &token);
        view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
            [](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *args) -> HRESULT {
                return args->put_Handled(TRUE);
            }).Get(), &token);
        const std::weak_ptr<Launcher> weak = shared_from_this();
        view->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
            [weak](ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *args) -> HRESULT {
                wchar_t *source = nullptr, *value = nullptr;
                const auto host = weak.lock();
                if (host && host->window && SUCCEEDED(args->get_Source(&source)) && source && !wcscmp(source, origin) &&
                    SUCCEEDED(args->TryGetWebMessageAsString(&value)) && value) host->message(value);
                CoTaskMemFree(source);
                CoTaskMemFree(value);
                return S_OK;
            }).Get(), &token);
        resize();
        controller->put_IsVisible(TRUE);
        view->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
            [weak](ICoreWebView2 *, ICoreWebView2NavigationCompletedEventArgs *args) -> HRESULT {
                const auto host = weak.lock();
                BOOL success = FALSE;
                if (host && host->window && SUCCEEDED(args->get_IsSuccess(&success)) && !success)
                    host->error(HRESULT_FROM_WIN32(ERROR_OPEN_FAILED));
                return S_OK;
            }).Get(), &token);
        const HRESULT navigated = view->Navigate(origin);
        if (FAILED(navigated)) error(navigated);
    }
};

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_NCCREATE) {
        const auto create = reinterpret_cast<CREATESTRUCTW *>(lp);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto host = reinterpret_cast<Launcher *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (host) switch (message) {
    case WM_CLOSE:
        if (!host->downloading) break;
        MessageBoxW(window, L"正在下载更新。下载结束后可以关闭窗口。", L"PvZ 2 SHUTTLE", MB_OK);
        return 0;
    case WM_SIZE: host->resize(); return 0;
    case open_saves:
        if (host->saves) {
            EnableWindow(window, FALSE);
            host->saves();
            EnableWindow(window, TRUE);
            SetActiveWindow(window);
        }
        return 0;
    case deliver: {
        std::vector<Delivery> pending;
        {
            std::lock_guard<std::mutex> guard(host->queue->mutex);
            pending.swap(host->queue->pending);
        }
        for (auto &item : pending) {
            if (item.message == L"checked") host->checking = false;
            if (item.message.rfind(L"download\n", 0) == 0) host->downloading = false;
            if (!item.installer.empty()) {
                host->installer = std::move(item.installer);
                host->result = 2;
                DestroyWindow(window);
                break;
            }
            if (item.message.rfind(L"news\n", 0) == 0) host->pending_notice = item.message.substr(5);
            host->send(item.message);
        }
        return 0;
    }
    case WM_DESTROY: {
        std::lock_guard<std::mutex> guard(host->queue->mutex);
        host->queue->window = nullptr;
        for (const auto &item : host->queue->pending)
            if (!item.installer.empty()) DeleteFileW(item.installer.c_str());
        host->window = nullptr;
        return 0;
    }
    }
    return DefWindowProcW(window, message, wp, lp);
}
} // namespace

extern "C" __declspec(dllexport) int __cdecl shuttle_launcher(
    const wchar_t *release_tag, int ready, int bundled, int *high, int *fps,
    wchar_t *update_path, size_t path_capacity, void (__cdecl *saves)())
{
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(com)) return -1;
    const auto run = [&] {
        auto host = std::make_shared<Launcher>();
        if (GetFileAttributesW(L"launcher-ui\\index.html") == INVALID_FILE_ATTRIBUTES) return -1;
        host->tag = release_tag;
        host->high = *high != 0;
        host->ready = ready != 0;
        host->bundled = bundled != 0;
        host->saves = saves;
        constexpr wchar_t window_class[] = L"ShuttleNativeLauncher";
        const HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSW style{};
        style.lpfnWndProc = window_proc;
        style.hInstance = instance;
        style.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        style.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        style.hIcon = static_cast<HICON>(LoadImageW(nullptr, L"shuttle.ico", IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE));
        style.lpszClassName = window_class;
        if (!RegisterClassW(&style)) return -1;
        RECT work{0, 0, 1200, 720};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        const int width = std::min<LONG>(1200, work.right - work.left);
        const int height = std::min<LONG>(720, work.bottom - work.top);
        host->window = CreateWindowExW(0, window_class, L"PvZ 2 SHUTTLE", WS_OVERLAPPEDWINDOW,
            work.left + (work.right - work.left - width) / 2, work.top + (work.bottom - work.top - height) / 2,
            width, height, nullptr, nullptr, instance, host.get());
        if (!host->window) return -1;
        host->queue->window = host->window;
        ShowWindow(host->window, SW_SHOW);
        host->init();
        MSG message;
        while (host->window && GetMessageW(&message, nullptr, 0, 0) > 0) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (host->window) DestroyWindow(host->window);
        if (host->controller) host->controller->Close();
        *high = host->high ? 1 : 0;
        *fps = host->fps;
        if (host->result == 2 && wcscpy_s(update_path, path_capacity, host->installer.c_str()) != 0) {
            DeleteFileW(host->installer.c_str());
            return -1;
        }
        return host->result;
    };
    const int result = run();
    CoUninitialize();
    return result;
}
