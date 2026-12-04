#pragma once

#include "audio/audio_catalog.hpp"

#include <array>
#include <set>
#include <utility>

namespace pvz {

enum class MusicPhase { all, intro, loop, map, menu, result, startup, unmarked };

struct JukeboxTrack {
    std::string name;
    std::string world;
    MusicPhase phase;
};

inline JukeboxTrack describeMusic(const Sound& sound) {
    const std::string_view name = sound.name;
    if (name == "menu") return {sound.name, "interface", MusicPhase::menu};
    if (name == "victory" || name == "defeat") return {sound.name, "interface", MusicPhase::result};
    if (name.starts_with("STARTUPMUSIC_")) return {sound.name, "interface", MusicPhase::startup};

    struct NamedPhase {
        std::string_view suffix;
        MusicPhase phase;
    };
    constexpr std::array phases{NamedPhase{"_intro", MusicPhase::intro},
                                NamedPhase{"_loop", MusicPhase::loop},
                                NamedPhase{"_map", MusicPhase::map}};
    for (const auto& item : phases) {
        if (name.size() > item.suffix.size() && name.ends_with(item.suffix))
            return {sound.name, std::string(name.substr(0, name.size() - item.suffix.size())), item.phase};
    }

    struct NamedTheme {
        std::string_view prefix;
        const char* group;
    };
    constexpr std::array themes{NamedTheme{"MUSIC_FAIRYTALEFORESTMINIGAME_", "fairytaleforest"},
                                NamedTheme{"MUSIC_KONGFU_", "kungfu"},
                                NamedTheme{"MUSIC_PLANTAGENET_", "plantagenet"},
                                NamedTheme{"MUSIC_RENAI_", "renai"},
                                NamedTheme{"MUSIC_SKYCITY_", "skycity"},
                                NamedTheme{"MUSIC_STEAM_", "steam"}};
    for (const auto& theme : themes) {
        if (name.starts_with(theme.prefix)) return {sound.name, theme.group, MusicPhase::unmarked};
    }
    return {sound.name, "other", MusicPhase::unmarked};
}

inline const char* musicPhaseId(MusicPhase phase) {
    constexpr std::array names{"all", "intro", "loop", "map", "menu", "result", "startup", "unmarked"};
    return names[static_cast<std::size_t>(phase)];
}

inline const char* musicPhaseLabel(MusicPhase phase) {
    constexpr std::array names{"所有阶段", "开场", "循环", "地图", "主菜单", "结算", "启动", "未标注"};
    return names[static_cast<std::size_t>(phase)];
}

class Jukebox {
  public:
    explicit Jukebox(const AudioCatalog* catalog) {
        if (!catalog) return;
        std::set<std::string> worlds;
        std::set<MusicPhase> phases;
        for (const auto& sound : catalog->sounds) {
            if (!sound.present || sound.kind == SoundKind::sfx) continue;
            auto track = describeMusic(sound);
            worlds.insert(track.world);
            phases.insert(track.phase);
            library_.push_back(std::move(track));
        }
        worlds_.insert(worlds_.end(), worlds.begin(), worlds.end());
        phases_.insert(phases_.end(), phases.begin(), phases.end());
        updateSelection();
    }

    const JukeboxTrack* selected() const {
        return matches_.empty() ? nullptr : &library_[matches_[selection_]];
    }
    const std::string& world() const { return worlds_[world_]; }
    MusicPhase phase() const { return phases_[phase_]; }
    std::size_t count() const { return library_.size(); }
    std::size_t matches() const { return matches_.size(); }
    std::size_t index() const { return selection_; }

    void nextWorld() {
        world_ = (world_ + 1) % worlds_.size();
        updateSelection();
    }
    void nextPhase() {
        phase_ = (phase_ + 1) % phases_.size();
        updateSelection();
    }
    void move(bool forward) {
        if (matches_.empty()) return;
        selection_ = (selection_ + (forward ? 1 : matches_.size() - 1)) % matches_.size();
    }

  private:
    void updateSelection() {
        matches_.clear();
        selection_ = 0;
        for (std::size_t i = 0; i < library_.size(); ++i) {
            const auto& track = library_[i];
            if (!world().empty() && track.world != world()) continue;
            if (phase() != MusicPhase::all && track.phase != phase()) continue;
            matches_.push_back(i);
        }
    }

    std::vector<JukeboxTrack> library_;
    std::vector<std::size_t> matches_;
    std::vector<std::string> worlds_{""};
    std::vector<MusicPhase> phases_{MusicPhase::all};
    std::size_t selection_ = 0;
    std::size_t world_ = 0;
    std::size_t phase_ = 0;
};

}  // namespace pvz
