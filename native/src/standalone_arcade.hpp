#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <string_view>

namespace pvz {

enum class ArcadeMode { pulse, mosaic, bank, signal };
enum class ArcadeStatus { playing, won, lost };

struct ArcadeModifiers {
    bool rail = false;
    bool conveyor = false;
    bool tide = false;
    bool protect = false;
    bool deathExplosion = false;
    bool operator==(const ArcadeModifiers&) const = default;
};

struct ArcadeRoute {
    ArcadeMode mode;
    ArcadeModifiers modifiers;
};

/// Give each campaign board its own reproducible shuffle, including equal indices in different worlds.
constexpr std::uint32_t standaloneLevelSeed(std::uint32_t seed, std::string_view levelId) {
    std::uint32_t hash = 2166136261u;
    for (const unsigned char ch : levelId) hash = (hash ^ ch) * 16777619u;
    return seed ^ hash;
}

/// The packaged tags choose the board and its independent Arcade rules.
std::optional<ArcadeRoute> standaloneArcadeRoute(const std::string& levelId);
std::optional<ArcadeMode> standaloneArcadeMode(const std::string& levelId);
const char* arcadeModeName(ArcadeMode mode);
const char* arcadeStatusName(ArcadeStatus status);

enum class ArcadeFace { empty, threat, beacon, hidden, revealed, secured, choice, pin, armored, target, protectedPlant };

struct ArcadeCell {
    ArcadeFace face = ArcadeFace::empty;
    int glyph = 0;
};

struct ArcadeSnapshot {
    std::array<ArcadeCell, 27> cells{};
    int rows = 0;
    int columns = 0;
    int choiceColumns = 0;
    int score = 0;
    int target = 0;
    int remaining = 0;
    bool busy = false;
    int pulseTicks = 0;
    int pulseLength = 0;
    int bankColumn = -1;
    int wind = 0;
    int railRow = -1;
    int conveyorDirection = -1;
    int tideColumn = -1;
    int tideDrift = 0;
    int protection = 0;
    int blastTicks = 0;
    std::array<bool, 27> blastCells{};
    std::array<bool, 27> inputs{};
    float projectileRow = -1;
    float projectileColumn = -1;
    float projectileHeight = 0;
};

class ArcadeRound {
  public:
    static constexpr int ticksPerSecond = 60;

    ArcadeRound(ArcadeMode mode, std::uint32_t seed, int levelIndex, ArcadeModifiers modifiers = {});
    ArcadeSnapshot snapshot() const;
    ArcadeStatus status() const { return status_; }
    std::uint64_t tick() const { return tick_; }

    /// Choose a row-major slot in the board's input area. Locked or invalid input returns false.
    bool choose(int slot);
    void step();
    /// Deterministic input driver for audit builds. The player view uses visible controls.
    std::optional<int> assistedMove() const;

  private:
    void startPulse();
    void endPulse(int fault);
    void chooseSignal(bool relocate);
    void finishTurn();
    void stepRoll();
    void placeProtectedPlant();
    int railRow() const;
    int tideDrift() const;
    bool canChooseLane(int row, int column) const;
    int rollRowAtColumn(int row, int column, int bank, int drift) const;
    int safeRollHits(int row, int bank) const;
    bool blastAffects(int row, int column, std::uint64_t tick) const;

    ArcadeMode mode_;
    ArcadeModifiers modifiers_;
    ArcadeStatus status_ = ArcadeStatus::playing;
    std::mt19937 random_;
    std::uint64_t tick_ = 0;
    std::array<int, 27> field_{};
    int rows_ = 3;
    int columns_ = 3;
    int choiceColumns_ = 3;
    int score_ = 0;
    int target_ = 0;
    int remaining_ = 0;
    int phase_ = 0;

    int active_ = -1;
    int beacon_ = -1;
    int pulseLength_ = 0;

    std::uint32_t matched_ = 0;
    int first_ = -1;
    int second_ = -1;

    int bankColumn_ = 0;
    int bank_ = 0;
    int movingRow_ = -1;
    int movingColumn_ = -1;
    int railOffset_ = 0;
    int beltDirection_ = 0;
    std::uint64_t nextBeltTick_ = 0;
    int tideOffset_ = 0;
    int movingDrift_ = 0;
    int protectedSlot_ = -1;
    int protection_ = 0;

    int wind_ = 0;
    int flightLength_ = 0;
    int blastSlot_ = -1;
    std::uint64_t blastUntil_ = 0;
};

} // namespace pvz
