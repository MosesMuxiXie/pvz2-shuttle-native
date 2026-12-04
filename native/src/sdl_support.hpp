#pragma once
#include "catalog.hpp"
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <vector>
namespace pvz::sdl {
template <class T, void (*Destroy)(T*)> using Handle = std::unique_ptr<T, decltype(Destroy)>;
using Surface = Handle<SDL_Surface, SDL_DestroySurface>;
using Window = Handle<SDL_Window, SDL_DestroyWindow>;
using Renderer = Handle<SDL_Renderer, SDL_DestroyRenderer>;
using Texture = Handle<SDL_Texture, SDL_DestroyTexture>;
inline void require(bool ok, const std::string& operation) {
    if (!ok)
        throw std::runtime_error(operation + ": " + SDL_GetError());
}
struct Context {
    explicit Context(bool headless) : subsystem_(headless ? SDL_INIT_EVENTS : SDL_INIT_VIDEO) {
        require(SDL_InitSubSystem(subsystem_), "initialize the screen SDL subsystem");
    }
    ~Context() { SDL_QuitSubSystem(subsystem_); }
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

private:
    // Audio is owned by the shared runtime and lives across screen changes.
    SDL_InitFlags subsystem_;
};
inline Surface loadArtwork(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    if (!in)
        throw std::runtime_error(pathUtf8(file) + ": cannot open artwork");
    const auto size = in.tellg();
    if (size <= 0 || size > 128 * 1024 * 1024)
        throw std::runtime_error(pathUtf8(file) + ": artwork is empty or exceeds 128 MiB");
    std::vector<char> bytes(static_cast<std::size_t>(size));
    in.seekg(0);
    if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error(pathUtf8(file) + ": cannot read artwork");
    auto* stream = SDL_IOFromConstMem(bytes.data(), bytes.size());
    require(stream != nullptr, pathUtf8(file) + ": create image stream");
    Surface out(IMG_Load_IO(stream, true), SDL_DestroySurface);
    require(bool(out), pathUtf8(file) + ": decode artwork");
    return out;
}
inline Texture texture(SDL_Renderer* renderer, SDL_Surface* surface) {
    Texture out(SDL_CreateTextureFromSurface(renderer, surface), SDL_DestroyTexture);
    require(bool(out), "create artwork texture");
    require(SDL_SetTextureScaleMode(out.get(), SDL_SCALEMODE_LINEAR), "set image scaling");
    return out;
}
inline Texture texture(SDL_Renderer* renderer, const std::filesystem::path& file) {
    const auto surface = loadArtwork(file);
    return texture(renderer, surface.get());
}
inline void snapshot(SDL_Renderer* renderer, const std::filesystem::path& path) {
    Surface pixels(SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface);
    require(bool(pixels), "read frame");
    require(SDL_SaveBMP(pixels.get(), pathUtf8(path).c_str()), pathUtf8(path) + ": save snapshot");
}

inline void logicalViewport(SDL_Renderer* renderer) {
    require(SDL_SetRenderLogicalPresentation(renderer, 1280, 720, SDL_LOGICAL_PRESENTATION_LETTERBOX),
            "set logical viewport");
}

inline float sceneEase(float fraction) {
    const float progress = std::clamp(fraction, 0.f, 1.f);
    return progress * progress * (3.f - 2.f * progress);
}

class ScreenSession;
inline thread_local ScreenSession* screenSession = nullptr;

// Keep the last rendered scene visible while the next page loads its resources. Scene assets
// retain their own lifetimes, while the window, renderer and two compositing textures are reused.
class ScreenSession {
public:
    ScreenSession() : context_(false), previousSession_(screenSession) { screenSession = this; }
    ~ScreenSession() { screenSession = previousSession_; }
    ScreenSession(const ScreenSession&) = delete;
    ScreenSession& operator=(const ScreenSession&) = delete;

    void attach(Window& window, Renderer& renderer, const char* title) {
        if (activeRenderer_ != nullptr) throw std::logic_error("only one interactive screen can own the window");
        if (!window_) {
            window_.reset(SDL_CreateWindow(title, 1280, 720,
                SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN));
            require(bool(window_), "create game window");
            renderer_.reset(SDL_CreateRenderer(window_.get(), nullptr));
            require(bool(renderer_), "create game renderer");
            logicalViewport(renderer_.get());
            frame_ = sceneTexture();
            outgoing_ = sceneTexture();
        }
        if (painted_) {
            std::swap(frame_, outgoing_);
            hasOutgoing_ = true;
        }
        painted_ = false;
        title_ = title;
        window = std::move(window_);
        renderer = std::move(renderer_);
        activeWindow_ = window.get();
        activeRenderer_ = renderer.get();
    }

    void detach(Window& window, Renderer& renderer) {
        SDL_SetRenderTarget(renderer.get(), nullptr);
        window_ = std::move(window);
        renderer_ = std::move(renderer);
        activeWindow_ = nullptr;
        activeRenderer_ = nullptr;
    }

    bool owns(SDL_Renderer* renderer) const { return activeRenderer_ == renderer; }

    void begin(SDL_Renderer* renderer) {
        require(SDL_SetRenderTarget(renderer, frame_.get()), "begin scene frame");
        logicalViewport(renderer);
        require(SDL_SetRenderClipRect(renderer, nullptr), "reset scene clipping");
    }

    void present(SDL_Renderer* renderer, const char* operation) {
        if (SDL_GetRenderTarget(renderer) != frame_.get())
            throw std::logic_error("presenting a scene before beginning its frame");
        require(SDL_SetRenderTarget(renderer, nullptr), "composite scene to the game window");
        const Uint64 now = SDL_GetTicks();
        if (!painted_) openedAt_ = now;
        constexpr float durationMs = 220.f;
        const float mix = sceneEase(static_cast<float>(now - openedAt_) / durationMs);

        require(SDL_SetRenderDrawColor(renderer, 13, 26, 28, 255) && SDL_RenderClear(renderer),
                "clear game window");
        require(SDL_RenderTexture(renderer, frame_.get(), nullptr, nullptr), "show incoming scene");
        if (hasOutgoing_ && mix < 1.f) {
            const auto opacity = static_cast<Uint8>(255.f * (1.f - mix));
            require(SDL_SetTextureAlphaMod(outgoing_.get(), opacity) &&
                    SDL_RenderTexture(renderer, outgoing_.get(), nullptr, nullptr), "blend outgoing scene");
            require(SDL_SetTextureAlphaMod(outgoing_.get(), 255), "reset scene opacity");
        }
        require(SDL_RenderPresent(renderer), operation);
        if (!painted_) {
            require(SDL_SetWindowTitle(activeWindow_, title_.c_str()), "name the active screen");
            if ((SDL_GetWindowFlags(activeWindow_) & SDL_WINDOW_HIDDEN) != 0)
                require(SDL_ShowWindow(activeWindow_), "show game window");
            painted_ = true;
        }
    }

private:
    Texture sceneTexture() {
        Texture texture(SDL_CreateTexture(renderer_.get(), SDL_PIXELFORMAT_RGBA8888,
            SDL_TEXTUREACCESS_TARGET, 1280, 720), SDL_DestroyTexture);
        require(bool(texture), "create scene buffer");
        require(SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_BLEND), "enable scene blend");
        return texture;
    }

    Context context_;
    ScreenSession* previousSession_;
    Window window_{nullptr, SDL_DestroyWindow};
    Renderer renderer_{nullptr, SDL_DestroyRenderer};
    Texture frame_{nullptr, SDL_DestroyTexture};
    Texture outgoing_{nullptr, SDL_DestroyTexture};
    SDL_Window* activeWindow_ = nullptr;
    SDL_Renderer* activeRenderer_ = nullptr;
    std::string title_;
    Uint64 openedAt_ = 0;
    bool painted_ = false;
    bool hasOutgoing_ = false;
};

inline void beginFrame(SDL_Renderer* renderer) {
    if (screenSession && screenSession->owns(renderer)) screenSession->begin(renderer);
}

inline void present(SDL_Renderer* renderer, const char* operation) {
    if (screenSession && screenSession->owns(renderer)) screenSession->present(renderer, operation);
    else require(SDL_RenderPresent(renderer), operation);
}

struct Display {
    Context context;
    Surface framebuffer{nullptr, SDL_DestroySurface};
    Window window{nullptr, SDL_DestroyWindow};
    Renderer renderer{nullptr, SDL_DestroyRenderer};
    Display(bool headless, const char* title) : context(headless),
                                              session_(headless ? nullptr : screenSession) {
        if (session_) {
            session_->attach(window, renderer, title);
            return;
        }
        if (headless) {
            framebuffer.reset(SDL_CreateSurface(1280, 720, SDL_PIXELFORMAT_RGBA32));
            require(bool(framebuffer), "create frame");
            renderer.reset(SDL_CreateSoftwareRenderer(framebuffer.get()));
        } else {
            window.reset(
                SDL_CreateWindow(title, 1280, 720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY));
            require(bool(window), "create window");
            renderer.reset(SDL_CreateRenderer(window.get(), nullptr));
        }
        require(bool(renderer), "create renderer");
        logicalViewport(renderer.get());
    }
    ~Display() {
        if (session_) session_->detach(window, renderer);
    }

private:
    ScreenSession* session_;
};
} // namespace pvz::sdl
