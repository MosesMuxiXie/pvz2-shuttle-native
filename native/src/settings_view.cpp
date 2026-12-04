#include "settings_view.hpp"

#include "audio/audio_runtime.hpp"
#include "audio/jukebox.hpp"
#include "reimagined_ui.hpp"
#include "sdl_support.hpp"
#include "text.hpp"

#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace pvz {
namespace {

constexpr float kWidth = 1280.0f;
constexpr float kHeight = 720.0f;

constexpr SDL_FRect settingsBack{963, 118, 73, 42};
constexpr SDL_FRect settingsMute{811, 431, 209, 39};
constexpr SDL_FRect settingsFps{293, 481, 328, 49};
constexpr SDL_FRect settingsSpeed{659, 481, 361, 49};
constexpr SDL_FRect musicWorld{293, 538, 153, 36};
constexpr SDL_FRect musicPhase{454, 538, 153, 36};
constexpr SDL_FRect musicPrevious{615, 538, 81, 36};
constexpr SDL_FRect musicNext{704, 538, 81, 36};
constexpr SDL_FRect musicPlay{793, 538, 108, 36};
constexpr SDL_FRect musicStop{909, 538, 111, 36};

SDL_FRect audioRow(int row) { return {263, 184 + row * 81.f, 757, 70}; }
SDL_FRect audioTrack(int row) { return {540, audioRow(row).y + 23, 362, 24}; }

void snapshotTo(SDL_Renderer* renderer, const std::filesystem::path& path) {
    if (path.extension() == ".png" || path.extension() == ".PNG") {
        sdl::Surface pixels(SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface);
        sdl::require(bool(pixels), "read frame");
        sdl::require(IMG_SavePNG(pixels.get(), pathUtf8(path).c_str()),
                     pathUtf8(path) + ": save snapshot");
        return;
    }
    sdl::snapshot(renderer, path);
}

const char* rowLabel(int row) {
    switch (static_cast<SettingsRow>(row)) {
        case SettingsRow::master: return "主音量";
        case SettingsRow::music: return "音乐";
        case SettingsRow::sfx: return "音效";
    }
    return "主音量";
}

std::string worldLabel(const std::string& world) {
    static const std::map<std::string, const char*> names{
        {"", "所有世界"}, {"frontyard", "前院"}, {"egypt", "古埃及"}, {"pirate", "海盗湾"},
        {"cowboy", "西部荒野"}, {"dark", "暗夜"}, {"beach", "海滩"}, {"future", "未来"},
        {"lostcity", "失落之城"}, {"chinesegarden", "庭院"}, {"losantosvice", "洛圣都"},
        {"lunarrainbowmarket", "夜市"}, {"fairytaleforest", "童话森林"}, {"kungfu", "功夫主题"},
        {"plantagenet", "王朝主题"}, {"renai", "恋爱剧场"}, {"skycity", "天空城"},
        {"steam", "蒸汽城"}, {"interface", "界面曲目"}, {"other", "其他曲目"}
    };
    const auto found = names.find(world);
    return found == names.end() ? world : found->second;
}

std::string trackLabel(const JukeboxTrack& track) {
    if (track.phase == MusicPhase::unmarked || track.phase == MusicPhase::startup) return track.name;
    if (track.name == "menu") return "主菜单";
    if (track.name == "victory") return "胜利";
    if (track.name == "defeat") return "失败";
    return worldLabel(track.world) + " · " + musicPhaseLabel(track.phase);
}

}  // namespace

SettingsResult runSettingsScreen(const SettingsOptions& options) {
    const auto fontFile = options.assetRoot / "ui/font_zh.ttc";
    if (!std::filesystem::is_regular_file(fontFile))
        throw std::runtime_error(pathUtf8(fontFile) + ": cannot open the Chinese font");

    SettingsResult result;
    result.rows = kSettingsRowCount;
    result.state = options.state;
    result.battle = normalizeBattlePreferences(options.battle);

    const bool headless = options.frames > 0;
    sdl::Display display(headless, "PvZ 2 SHUTTLE - Settings");
    auto* renderer = display.renderer.get();
    TextRenderer text(renderer, fontFile);
    reimagined::Skin skin(renderer);
    using reimagined::Material;
    const auto backdropFile = options.contentRoot / "visuals/reimagined-home.png";
    sdl::Texture backdrop{nullptr, SDL_DestroyTexture};
    if (!options.contentRoot.empty() && std::filesystem::is_regular_file(backdropFile))
        backdrop = sdl::texture(renderer, backdropFile);

    // Same rule as every other screen: a headless run stays away from the sound card, and the
    // settings still take effect on the runtime so the values leave this function as state, not as
    // pixels only.
    auto* audio = attachAudio(options.assetRoot, headless);
    Jukebox jukebox(audio ? &audio->catalog() : nullptr);
    std::string previewNote;
    bool previewPlaying = false;
    const auto stopPreview = [&] {
        if (previewPlaying) audio->stopMusic();
        previewPlaying = false;
        previewNote.clear();
    };
    applyAudioSettingsProcess(result.state.audio);

    int dragging = -1;
    const auto setSlider = [&](int row, float x) {
        const auto track = audioTrack(row);
        const float padding = (track.h + 6) * .5f;
        const float percent = 100.f * (x - track.x - padding) / (track.w - 2 * padding);
        result.state.row = row;
        result.state.setValue(static_cast<int>(std::lround(percent)));
        applyAudioSettingsProcess(result.state.audio);
    };

    bool running = true;
    int frame = 0;
    while (running) {
        bool clicked = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
                continue;
            }
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) dragging = -1;
            if (event.type == SDL_EVENT_MOUSE_MOTION && dragging >= 0) {
                if (SDL_ConvertEventToRenderCoordinates(renderer, &event))
                    setSlider(dragging, event.motion.x);
                continue;
            }
            if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT) {
                if (dragging >= 0 && SDL_ConvertEventToRenderCoordinates(renderer, &event))
                    setSlider(dragging, event.button.x);
                dragging = -1;
            }

            SDL_Keycode input = SDLK_UNKNOWN;
            const bool repeat = event.type == SDL_EVENT_KEY_DOWN && event.key.repeat;
            if (event.type == SDL_EVENT_KEY_DOWN) {
                input = event.key.key;
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
                if (!SDL_ConvertEventToRenderCoordinates(renderer, &event)) continue;
                const SDL_FPoint point{event.button.x, event.button.y};
                for (int row = 0; row < kSettingsRowCount; ++row) {
                    const auto bounds = audioTrack(row);
                    const SDL_FRect slider{bounds.x, bounds.y - 5, bounds.w, bounds.h + 10};
                    if (SDL_PointInRectFloat(&point, &slider)) {
                        dragging = row;
                        setSlider(row, point.x);
                        clicked = true;
                        break;
                    }
                }
                if (SDL_PointInRectFloat(&point, &settingsBack)) input = SDLK_ESCAPE;
                if (SDL_PointInRectFloat(&point, &settingsMute)) input = SDLK_M;
                if (SDL_PointInRectFloat(&point, &settingsFps)) input = SDLK_F;
                if (SDL_PointInRectFloat(&point, &settingsSpeed)) input = SDLK_G;
                if (SDL_PointInRectFloat(&point, &musicWorld)) input = SDLK_W;
                if (SDL_PointInRectFloat(&point, &musicPhase)) input = SDLK_H;
                if (SDL_PointInRectFloat(&point, &musicPrevious)) input = SDLK_LEFTBRACKET;
                if (SDL_PointInRectFloat(&point, &musicNext)) input = SDLK_RIGHTBRACKET;
                if (SDL_PointInRectFloat(&point, &musicPlay)) input = SDLK_T;
                if (SDL_PointInRectFloat(&point, &musicStop)) input = SDLK_P;
            }
            if (input != SDLK_UNKNOWN) {
                SettingsKey key = SettingsKey::none;
                switch (input) {
                    case SDLK_UP: key = SettingsKey::up; break;
                    case SDLK_DOWN: key = SettingsKey::down; break;
                    case SDLK_LEFT: key = SettingsKey::left; break;
                    case SDLK_RIGHT: key = SettingsKey::right; break;
                    case SDLK_M: key = SettingsKey::mute; break;
                    case SDLK_F:
                        if (!repeat)
                            result.battle.frameRate = result.battle.frameRate == 30 ? 60 :
                                                      result.battle.frameRate == 60 ? 120 : 30;
                        break;
                    case SDLK_LEFTBRACKET:
                    case SDLK_RIGHTBRACKET:
                        if (jukebox.matches() > 1 && !repeat) {
                            stopPreview();
                            jukebox.move(input == SDLK_RIGHTBRACKET);
                        }
                        break;
                    case SDLK_W:
                    case SDLK_H:
                        if (jukebox.count() > 0 && !repeat) {
                            stopPreview();
                            if (input == SDLK_W) jukebox.nextWorld();
                            else jukebox.nextPhase();
                        }
                        break;
                    case SDLK_T:
                        if (!repeat) {
                            if (const auto* track = jukebox.selected()) {
                                stopPreview();
                                previewPlaying = audio->previewMusic(track->name);
                                previewNote = previewPlaying ? "已开始试听" : "这首曲目当前无法播放";
                            }
                        }
                        break;
                    case SDLK_P:
                        if (!repeat) stopPreview();
                        break;
                    case SDLK_G:
                        if (!repeat)
                            result.battle.speedPercent = result.battle.speedPercent == 100 ? 150 :
                                result.battle.speedPercent == 150 ? 200 :
                                result.battle.speedPercent == 200 ? 300 : 100;
                        break;
                    case SDLK_ESCAPE: key = SettingsKey::back; break;
                    default: break;
                }
                if (key != SettingsKey::none) {
                    const SettingsStepResult step = applySettingsKey(result.state, key);
                    result.state = step.state;
                    if (step.closed) {
                        result.closed = true;
                        running = false;
                    }
                    if (step.changed) {
                        // Audible before the next frame: the player hears the bus they are moving.
                        applyAudioSettingsProcess(result.state.audio);
                        clicked = true;
                    }
                    if (step.moved) clicked = true;
                }
            }
        }

        if (clicked) playAudioClick();
        pumpAudio();

        const auto mouse = reimagined::pointer(renderer, headless);
        sdl::beginFrame(renderer);
        skin.face({-15, -15, kWidth + 30, kHeight + 30}, Material::dark);
        if (backdrop) {
            const SDL_FRect canvas{0, 0, kWidth, kHeight};
            sdl::require(SDL_RenderTexture(renderer, backdrop.get(), nullptr, &canvas), "draw settings background");
            sdl::require(SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND), "blend settings background");
            sdl::require(SDL_SetRenderDrawColor(renderer, 11, 19, 21, 158), "color settings shade");
            sdl::require(SDL_RenderFillRect(renderer, &canvas), "shade settings background");
        }
        skin.frame({224, 97, 832, 548}, Material::paper, 12);
        skin.band({240, 110, 800, 60});
        reimagined::title(text, 611, 118, 32, "设置");
        const auto button = [&](const SDL_FRect& box, Material material, const std::string& label) {
            skin.button(box, material, SDL_PointInRectFloat(&mouse, &box));
            reimagined::centered(text, box.x + box.w * .5f, box.y + box.h * .5f - 13,
                                 18, reimagined::cream, label);
        };
        button(settingsBack, Material::bronze, "返回");

        for (int row = 0; row < kSettingsRowCount; ++row) {
            const SDL_FRect bounds = audioRow(row);
            const bool selected = row == result.state.rowIndex();
            skin.tile(bounds, selected ? Material::bronze : Material::dark);
            SettingsState slider = result.state;
            slider.row = row;
            reimagined::label(text, bounds.x + 27, bounds.y + 18, 23, reimagined::cream, rowLabel(row));
            skin.meter(audioTrack(row), static_cast<float>(slider.value()) / 100, true);
            const std::string value = std::to_string(slider.value()) + "%";
            reimagined::label(text, bounds.x + bounds.w - 31 - text.width(value, 22), bounds.y + 20,
                              22, reimagined::cream, value);
        }

        text.draw(293, 436, 21, reimagined::walnutInk, "静音");
        button(settingsMute, result.state.audio.muted ? Material::leaf : Material::dark,
               result.state.audio.muted ? "已开启 [M]" : "已关闭 [M]");

        const int speed = result.battle.speedPercent;
        const std::string factor = speed == 150 ? "1.5" : std::to_string(speed / 100);
        button(settingsFps, Material::dark, "帧率  " + std::to_string(result.battle.frameRate) + " FPS [F]");
        button(settingsSpeed, Material::dark, "战斗速度  " + factor + " 倍 [G]");

        if (jukebox.count() > 0) {
            const auto* selected = jukebox.selected();
            const auto navigation = jukebox.matches() > 1 ? Material::dark : Material::locked;
            button(musicWorld, Material::bronze, worldLabel(jukebox.world()) + " [W]");
            button(musicPhase, Material::bronze, std::string(musicPhaseLabel(jukebox.phase())) + " [H]");
            button(musicPrevious, navigation, "上一首");
            button(musicNext, navigation, "下一首");
            button(musicPlay, selected ? Material::leaf : Material::locked, "试听 [T]");
            button(musicStop, previewPlaying ? Material::dark : Material::locked, "停止 [P]");
            const std::string track = selected ? std::to_string(jukebox.index() + 1) + "/" +
                std::to_string(jukebox.matches()) + "   " + trackLabel(*selected) : "没有符合条件的曲目";
            const SDL_Rect trackLabel{293, 579, 492, 26};
            sdl::require(SDL_SetRenderClipRect(renderer, &trackLabel), "fit music track name");
            text.draw(293, 579, 16, reimagined::walnutInk, track);
            sdl::require(SDL_SetRenderClipRect(renderer, nullptr), "restore settings viewport");
            if (!previewNote.empty()) text.draw(793, 579, 16, reimagined::walnutInk, previewNote);
        } else text.draw(293, 555, 16, reimagined::walnutInk, "本地暂无可试听的曲目");
        text.draw(293, 606, 15, reimagined::walnutInk,
                  "拖动旋钮调音量 · ↑↓ 选择 · ←→ 调整 · [ / ] 换曲 · Esc 返回");

        if (!options.snapshot.empty()) snapshotTo(renderer, options.snapshot);
        sdl::present(renderer, "present settings screen");
        ++frame;
        if (headless && frame >= options.frames) break;
        if (!headless) SDL_Delay(16);
    }

    stopPreview();
    const auto* selected = jukebox.selected();
    result.jukebox = nlohmann::json{{"library", jukebox.count()}, {"matches", jukebox.matches()},
                                   {"world", jukebox.world()}, {"phase", musicPhaseId(jukebox.phase())},
                                   {"track", selected ? selected->name : std::string{}}};
    result.frames = frame;
    return result;
}

nlohmann::json renderSettingsHeadless(const std::filesystem::path& assetRoot, int frames,
                                      const std::filesystem::path& snapshot,
                                      const AudioSettings& start, BattlePreferences battle,
                                      const std::filesystem::path& contentRoot) {
    SettingsOptions options;
    options.assetRoot = assetRoot;
    options.contentRoot = contentRoot;
    options.state.audio = clampAudioSettings(start);
    options.battle = battle;
    options.snapshot = snapshot;
    options.frames = std::max(1, frames);
    const SettingsResult result = runSettingsScreen(options);
    // The runtime already has the values; write them into the save is the caller's job (it owns
    // the `--progress` file). Returning the JSON keeps this function free of file policy.
    return result.json();
}

}  // namespace pvz
