#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <string>

namespace pvz {

bool isBloomCircuitLevel(const std::string& levelId);
int bloomFrostGoal(const std::string& levelId);

enum class BloomStatus { playing, won, lost };
const char* bloomStatusName(BloomStatus status);

struct BloomMove {
    int first = 0;
    int second = 0;
    bool operator==(const BloomMove&) const = default;
};

struct BloomTurn {
    int cleared = 0;
    int points = 0;
    int cascades = 0;
    bool refreshed = false;
};

class BloomCircuit {
  public:
    static constexpr int side = 6;
    static constexpr int tileKinds = 5;
    using Board = std::array<std::uint8_t, side * side>;

    BloomCircuit(std::uint32_t seed, int levelIndex, int frostGoal = 0);
    const Board& board() const { return board_; }
    int target() const { return target_; }
    int featured() const { return featured_; }
    int points() const { return points_; }
    int movesLeft() const { return movesLeft_; }
    int frostGoal() const { return frostGoal_; }
    int frostedCells() const { return frostedCells_; }
    bool frostBonusEarned() const {
        return status_ == BloomStatus::won && frostGoal_ > 0 && frostedCells_ >= frostGoal_;
    }
    BloomStatus status() const { return status_; }

    /// Settle a win after filling the energy meter, or keep playing for the optional frost goal.
    bool canFinish() const { return status_ == BloomStatus::playing && points_ >= target_; }
    bool finish();
    std::optional<BloomMove> hint() const;
    /// A swap spends one move only when it makes a horizontal or vertical run of three.
    /// All cascades count toward the target. Featured tiles are worth two points.
    std::optional<BloomTurn> play(BloomMove move);

  private:
    std::uint8_t drawTile();
    void refillBoard();
    Board board_{};
    std::mt19937 rng_;
    int target_ = 0;
    int featured_ = 0;
    int points_ = 0;
    int movesLeft_ = 0;
    int frostGoal_ = 0;
    int frostedCells_ = 0;
    BloomStatus status_ = BloomStatus::playing;
};

} // namespace pvz
