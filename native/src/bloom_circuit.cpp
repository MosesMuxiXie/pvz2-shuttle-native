#include "bloom_circuit.hpp"
#include "catalog.hpp"
#include "engine/mechanics.hpp"
#include "engine/plantfood.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <stdexcept>

namespace pvz {
namespace {

using MatchMask = std::array<bool, BloomCircuit::side * BloomCircuit::side>;
constexpr int side = BloomCircuit::side;
constexpr std::uint8_t coldDew = 3;

MatchMask matches(const BloomCircuit::Board& board) {
    MatchMask mask{};
    for (int row = 0; row < side; ++row) {
        for (int col = 0; col < side; ++col) {
            const auto at = static_cast<std::size_t>(row * side + col);
            if (col + 2 < side && board[at] == board[at + 1] && board[at] == board[at + 2]) {
                mask[at] = mask[at + 1] = mask[at + 2] = true;
            }
            if (row + 2 < side && board[at] == board[at + side] && board[at] == board[at + side * 2]) {
                mask[at] = mask[at + side] = mask[at + side * 2] = true;
            }
        }
    }
    return mask;
}

int matchPoints(const BloomCircuit::Board& board, const MatchMask& mask, int featured) {
    int points = 0;
    for (std::size_t i = 0; i < mask.size(); ++i) {
        if (mask[i]) points += 1 + (board[i] == featured ? 1 : 0);
    }
    return points;
}

int frostCoverage(const BloomCircuit::Board& board, const MatchMask& mask) {
    MatchMask frosted{};
    for (int spot = 0; spot < side * side; ++spot) {
        if (!mask[spot] || board[spot] != coldDew) continue;
        const int row = spot / side;
        const int col = spot % side;
        for (int r = std::max(0, row - 1); r <= std::min(side - 1, row + 1); ++r)
            for (int c = std::max(0, col - 1); c <= std::min(side - 1, col + 1); ++c)
                frosted[r * side + c] = true;
    }
    return static_cast<int>(std::count(frosted.begin(), frosted.end(), true));
}

bool adjacent(BloomMove move) {
    if (move.first < 0 || move.second < 0 || move.first >= side * side || move.second >= side * side) return false;
    return std::abs(move.first / side - move.second / side) + std::abs(move.first % side - move.second % side) == 1;
}

} // namespace

bool isBloomCircuitLevel(const std::string& levelId) {
    static const auto ids = [] {
        std::set<std::string> tagged;
        const auto path = engine::generatedDir() / "minigames.json";
        std::ifstream input(path);
        if (!input) return tagged;
        try {
            const auto document = Json::parse(input);
            for (const auto& [id, record] : document.at("levels").items()) {
                const auto& kinds = record.at("kinds");
                if (std::find(kinds.begin(), kinds.end(), "beghouled") != kinds.end()) tagged.insert(id);
            }
        } catch (const std::exception& error) {
            throw std::runtime_error("Bloom Circuit: " + pathUtf8(path) + ": " + error.what());
        }
        return tagged;
    }();
    return ids.contains(levelId);
}

const char* bloomStatusName(BloomStatus status) {
    switch (status) {
        case BloomStatus::won: return "won";
        case BloomStatus::lost: return "lost";
        case BloomStatus::playing: return "playing";
    }
    return "playing";
}

int bloomFrostGoal(const std::string& levelId) {
    const auto* mechanics = engine::LevelMechanicsTable::shared().find(levelId);
    if (!mechanics) return 0;
    for (const auto& goal : mechanics->mutators.objectives) {
        if (goal.kind != "conditions") continue;
        if (std::find(goal.filters.begin(), goal.filters.end(), "freeze") != goal.filters.end() ||
            std::find(goal.filters.begin(), goal.filters.end(), "chill") != goal.filters.end())
            return std::max(0, goal.value);
    }
    return 0;
}

BloomCircuit::BloomCircuit(std::uint32_t seed, int levelIndex, int frostGoal)
    : rng_(seed ^ (0x9e3779b9u * static_cast<std::uint32_t>(levelIndex))),
      target_(40 + 3 * (std::max(0, levelIndex) % 5)),
      featured_(static_cast<int>(rng_() % tileKinds)),
      movesLeft_(12 + std::max(0, (target_ - 43) / 3)), frostGoal_(std::max(0, frostGoal)) {
    refillBoard();
}

std::uint8_t BloomCircuit::drawTile() {
    const auto tile = rng_() % (tileKinds + (frostGoal_ > 0 ? 1 : 0));
    return tile == tileKinds ? coldDew : static_cast<std::uint8_t>(tile);
}

void BloomCircuit::refillBoard() {
    // Fix one four-tile opening so generating a playable board always takes one pass.
    const auto opening = static_cast<std::uint8_t>(rng_() % tileKinds);
    const auto first = frostGoal_ > frostedCells_ ? coldDew : opening;
    const auto second = static_cast<std::uint8_t>((first + 1u + rng_() % (tileKinds - 1)) % tileKinds);
    for (std::size_t i = 0; i < board_.size(); ++i) {
        if (i == 0 || i == 2 || i == side + 1) {
            board_[i] = first;
            continue;
        }
        if (i == 1) {
            board_[i] = second;
            continue;
        }
        const auto start = drawTile();
        for (unsigned offset = 0; offset < tileKinds; ++offset) {
            const auto tile = static_cast<std::uint8_t>((start + offset) % tileKinds);
            if (i % side >= 2 && board_[i - 1] == tile && board_[i - 2] == tile) continue;
            if (i >= side * 2 && board_[i - side] == tile && board_[i - side * 2] == tile) continue;
            board_[i] = tile;
            break;
        }
    }
}

bool BloomCircuit::finish() {
    if (!canFinish()) return false;
    status_ = BloomStatus::won;
    return true;
}

std::optional<BloomMove> BloomCircuit::hint() const {
    if (status_ != BloomStatus::playing) return std::nullopt;
    Board candidate = board_;
    int bestPoints = 0;
    std::optional<BloomMove> best;
    const auto compare = [&](int first, int second) {
        auto& a = candidate[static_cast<std::size_t>(first)];
        auto& b = candidate[static_cast<std::size_t>(second)];
        if (a == b) return;
        std::swap(a, b);
        const auto mask = matches(candidate);
        int points = matchPoints(candidate, mask, featured_);
        if (frostGoal_ > frostedCells_ && (canFinish() || movesLeft_ > 1))
            points += std::min(frostGoal_ - frostedCells_, frostCoverage(candidate, mask));
        if (points > bestPoints) {
            bestPoints = points;
            best = BloomMove{first, second};
        }
        std::swap(a, b);
    };
    for (int at = 0; at < side * side; ++at) {
        if (at % side + 1 < side) compare(at, at + 1);
        if (at / side + 1 < side) compare(at, at + side);
    }
    return best;
}

std::optional<BloomTurn> BloomCircuit::play(BloomMove move) {
    if (status_ != BloomStatus::playing || !adjacent(move)) return std::nullopt;
    auto& first = board_[static_cast<std::size_t>(move.first)];
    auto& second = board_[static_cast<std::size_t>(move.second)];
    std::swap(first, second);
    auto mask = matches(board_);
    if (std::none_of(mask.begin(), mask.end(), [](bool tile) { return tile; })) {
        std::swap(first, second);
        return std::nullopt;
    }
    --movesLeft_;
    BloomTurn turn;
    for (; turn.cascades < 64; ++turn.cascades) {
        const auto cleared = std::count(mask.begin(), mask.end(), true);
        if (cleared == 0) break;
        turn.cleared += static_cast<int>(cleared);
        turn.points += matchPoints(board_, mask, featured_);
        if (frostGoal_ > 0) frostedCells_ += frostCoverage(board_, mask);
        for (int col = 0; col < side; ++col) {
            int sink = (side - 1) * side + col;
            for (int source = sink; source >= 0; source -= side) {
                if (mask[static_cast<std::size_t>(source)]) continue;
                board_[static_cast<std::size_t>(sink)] = board_[static_cast<std::size_t>(source)];
                sink -= side;
            }
            for (; sink >= 0; sink -= side) {
                board_[static_cast<std::size_t>(sink)] = drawTile();
            }
        }
        mask = matches(board_);
    }
    points_ += turn.points;
    if (points_ >= target_ && (frostedCells_ >= frostGoal_ || movesLeft_ == 0)) finish();
    else if (movesLeft_ == 0) status_ = BloomStatus::lost;
    if (turn.cascades == 64 || (status_ == BloomStatus::playing && !hint())) {
        refillBoard();
        turn.refreshed = true;
    }
    return turn;
}

} // namespace pvz
