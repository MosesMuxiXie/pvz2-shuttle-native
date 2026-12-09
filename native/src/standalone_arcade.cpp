#include "standalone_arcade.hpp"

#include "catalog.hpp"
#include "engine/plantfood.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace pvz {
namespace {

constexpr int kRollTicks = 12;
constexpr int kTurnoverTicks = 52;
constexpr int kPulseBreak = 20;
constexpr int kTrackTicks = 64;
constexpr int kBeltTicks = 47;
constexpr int kTideTicks = 73;
constexpr int kTideColumn = 6;
constexpr int kBlastTicks = 164;

constexpr std::array kModes{
    std::pair{std::string_view{"whackazombie"}, ArcadeMode::pulse},
    std::pair{std::string_view{"camel"}, ArcadeMode::mosaic},
    std::pair{std::string_view{"bowling"}, ArcadeMode::bank},
    std::pair{std::string_view{"cannon"}, ArcadeMode::signal},
};

constexpr std::uint32_t bit(int slot) { return std::uint32_t{1} << slot; }

} // namespace

std::optional<ArcadeRoute> standaloneArcadeRoute(const std::string& levelId) {
    static const auto routes = [] {
        std::map<std::string, ArcadeRoute> found;
        const auto generated = engine::generatedDir();
        if (generated.empty()) return found;
        const auto path = generated / "minigames.json";
        std::ifstream input(path, std::ios::binary);
        if (!input) return found;
        try {
            const auto document = Json::parse(input);
            for (const auto& [id, level] : document.at("levels").items()) {
                const auto& kinds = level.at("kinds");
                const auto has = [&](std::string_view tag) {
                    return std::find(kinds.begin(), kinds.end(), std::string(tag)) != kinds.end();
                };
                for (const auto& [tag, mode] : kModes) {
                    if (!has(tag)) continue;
                    const bool bank = mode == ArcadeMode::bank;
                    const bool signal = mode == ArcadeMode::signal;
                    found.emplace(id, ArcadeRoute{mode, {
                        (bank || signal) && has("rail"), bank && has("conveyor"), bank && has("tide"),
                        bank && has("protecttheplant"), signal && has("deathexplosion"),
                    }});
                    break;
                }
            }
        } catch (const std::exception& error) {
            throw std::runtime_error("standalone arcade: " + pathUtf8(path) + ": " + error.what());
        }
        return found;
    }();
    const auto found = routes.find(levelId);
    if (found == routes.end()) return std::nullopt;
    return found->second;
}

std::optional<ArcadeMode> standaloneArcadeMode(const std::string& levelId) {
    const auto route = standaloneArcadeRoute(levelId);
    return route ? std::optional{route->mode} : std::nullopt;
}

const char* arcadeModeName(ArcadeMode mode) {
    switch (mode) {
        case ArcadeMode::pulse: return "lantern_pulse";
        case ArcadeMode::mosaic: return "mosaic_relay";
        case ArcadeMode::bank: return "bankshot_gallery";
        case ArcadeMode::signal: return "signal_range";
    }
    return "";
}

const char* arcadeStatusName(ArcadeStatus status) {
    switch (status) {
        case ArcadeStatus::playing: return "playing";
        case ArcadeStatus::won: return "won";
        case ArcadeStatus::lost: return "lost";
    }
    return "playing";
}

ArcadeRound::ArcadeRound(ArcadeMode mode, std::uint32_t seed, int levelIndex, ArcadeModifiers modifiers)
    : mode_(mode), modifiers_(modifiers),
      random_(seed ^ (0x9e3779b9u * static_cast<std::uint32_t>(levelIndex)) ^
                           (0x85ebca6bu * static_cast<std::uint32_t>(mode))) {
    const int variant = std::max(0, levelIndex);
    railOffset_ = variant % 4;
    beltDirection_ = variant % 3;
    nextBeltTick_ = kBeltTicks;
    tideOffset_ = variant % 3;
    switch (mode_) {
        case ArcadeMode::pulse:
            target_ = 10 + variant % 3;
            remaining_ = 4;
            startPulse();
            break;
        case ArcadeMode::mosaic:
            rows_ = variant % 3 == 0 ? 3 : 4;
            columns_ = choiceColumns_ = 4;
            target_ = rows_ * columns_ / 2;
            // A player can discover two new tiles per mismatch. By the last pair, a mate is known.
            remaining_ = 2 * target_ - 1;
            for (int i = 0; i < rows_ * columns_; ++i) field_[i] = i / 2;
            for (int i = rows_ * columns_ - 1; i > 0; --i)
                std::swap(field_[i], field_[random_() % static_cast<unsigned>(i + 1)]);
            break;
        case ArcadeMode::bank:
            columns_ = 8;
            remaining_ = 7;
            bankColumn_ = 4 + variant % 2;
            for (int row = 0; row < rows_; ++row) {
                const int first = static_cast<int>(random_() % 2) + 3;
                const int last = static_cast<int>(random_() % 2) + 6;
                field_[row * columns_ + first] = 1;
                field_[row * columns_ + last] = 1 + static_cast<int>(random_() % 2);
                target_ += 1 + field_[row * columns_ + last];
                if ((variant % 2 + row) % 2 == 0) {
                    field_[row * columns_ + 5] = 1;
                    ++target_;
                }
            }
            if (modifiers_.protect) placeProtectedPlant();
            if (modifiers_.rail || modifiers_.tide || modifiers_.conveyor) ++remaining_;
            break;
        case ArcadeMode::signal:
            columns_ = choiceColumns_ = 9;
            target_ = 5 + variant % 4;
            remaining_ = target_ + 3;
            chooseSignal(true);
            break;
    }
}

void ArcadeRound::placeProtectedPlant() {
    protectedSlot_ = columns_ + bankColumn_;
    protection_ = 2;
    for (int column = bankColumn_; column < columns_; ++column) {
        int& center = field_[columns_ + column];
        int& upper = field_[column];
        int& lower = field_[2 * columns_ + column];
        while (center > 0) {
            ++(upper <= lower ? upper : lower);
            --center;
        }
    }
}

int ArcadeRound::railRow() const {
    static constexpr std::array track{0, 1, 2, 1};
    return modifiers_.rail ? track[(tick_ / kTrackTicks + railOffset_) % track.size()] : -1;
}

int ArcadeRound::tideDrift() const {
    static constexpr std::array currents{1, 0, -1};
    return modifiers_.tide ? currents[(tick_ / kTideTicks + tideOffset_) % currents.size()] : 0;
}

bool ArcadeRound::canChooseLane(int row, int column) const {
    return (!modifiers_.rail || row == railRow()) &&
           (!modifiers_.conveyor || column == beltDirection_);
}

int ArcadeRound::rollRowAtColumn(int row, int column, int bank, int drift) const {
    if (column == bankColumn_) row += bank;
    if (column == kTideColumn) row += drift;
    return std::clamp(row, 0, rows_ - 1);
}

int ArcadeRound::safeRollHits(int row, int bank) const {
    const int drift = tideDrift();
    int pins = 0;
    for (int column = choiceColumns_; column < columns_; ++column) {
        row = rollRowAtColumn(row, column, bank, drift);
        const int slot = row * columns_ + column;
        if (slot == protectedSlot_) return 0;
        if (field_[slot] > 0) ++pins;
    }
    return pins;
}

bool ArcadeRound::blastAffects(int row, int column, std::uint64_t tick) const {
    return blastSlot_ >= 0 && tick < blastUntil_ &&
           std::abs(row - blastSlot_ / columns_) + std::abs(column - blastSlot_ % columns_) <= 2;
}

void ArcadeRound::startPulse() {
    const int previous = active_;
    active_ = static_cast<int>(random_() % 9);
    if (active_ == previous) active_ = (active_ + 1) % 9;
    beacon_ = (active_ + 1 + static_cast<int>(random_() % 8)) % 9;
    pulseLength_ = std::max(52, 88 - score_ * 3);
    phase_ = pulseLength_;
}

void ArcadeRound::endPulse(int fault) {
    remaining_ = std::max(0, remaining_ - fault);
    finishTurn();
    phase_ = kPulseBreak;
    beacon_ = -1;
}

void ArcadeRound::chooseSignal(bool relocate) {
    if (relocate && blastSlot_ >= 0) {
        const int row = blastSlot_ / columns_;
        const int column = blastSlot_ % columns_;
        const int nextRow = row == 1 ? 2 * static_cast<int>(random_() % 2) : 1;
        const int columnShift = column <= 2 ? 1 : column >= 6 ? -1 : random_() % 2 == 0 ? -1 : 1;
        active_ = nextRow * columns_ + column + columnShift;
    } else if (relocate) {
        active_ = static_cast<int>(random_() % 3) * columns_ + 2 + static_cast<int>(random_() % 5);
    }
    wind_ = static_cast<int>(random_() % 5) - 2;
}

void ArcadeRound::finishTurn() {
    if (modifiers_.conveyor) nextBeltTick_ = tick_ + kBeltTicks;
    if (score_ >= target_) status_ = ArcadeStatus::won;
    else if (remaining_ <= 0) status_ = ArcadeStatus::lost;
}

bool ArcadeRound::choose(int slot) {
    if (status_ != ArcadeStatus::playing || slot < 0 || slot >= rows_ * columns_ ||
        slot % columns_ >= choiceColumns_) return false;
    const int row = slot / columns_;
    const int col = slot % columns_;
    switch (mode_) {
        case ArcadeMode::pulse:
            if (beacon_ < 0) return false;
            if (slot == active_) ++score_;
            endPulse(slot == active_ ? 0 : slot == beacon_ ? 2 : 1);
            return true;
        case ArcadeMode::mosaic:
            if (second_ >= 0 || slot == first_ || (matched_ & bit(slot)) != 0) return false;
            if (first_ < 0) {
                first_ = slot;
            } else {
                --remaining_;
                if (field_[first_] == field_[slot]) {
                    matched_ |= bit(first_) | bit(slot);
                    ++score_;
                    first_ = -1;
                    finishTurn();
                } else {
                    second_ = slot;
                    phase_ = kTurnoverTicks;
                }
            }
            return true;
        case ArcadeMode::bank:
            if (movingRow_ >= 0 || !canChooseLane(row, col)) return false;
            --remaining_;
            movingRow_ = row;
            movingColumn_ = 2;
            movingDrift_ = tideDrift();
            if (modifiers_.conveyor) beltDirection_ = (beltDirection_ + 1) % choiceColumns_;
            bank_ = col - 1;
            phase_ = kRollTicks;
            return true;
        case ArcadeMode::signal:
            if (movingRow_ >= 0 || !canChooseLane(row, col)) return false;
            --remaining_;
            movingRow_ = row;
            movingColumn_ = col + wind_;
            flightLength_ = 38 + 3 * col;
            phase_ = flightLength_;
            return true;
    }
    return false;
}

void ArcadeRound::stepRoll() {
    if (++movingColumn_ == columns_) {
        movingRow_ = -1;
        finishTurn();
        return;
    }
    movingRow_ = rollRowAtColumn(movingRow_, movingColumn_, bank_, movingDrift_);
    const int slot = movingRow_ * columns_ + movingColumn_;
    if (slot == protectedSlot_) {
        movingRow_ = -1;
        if (--protection_ == 0) status_ = ArcadeStatus::lost;
        else finishTurn();
        return;
    }
    auto& pin = field_[slot];
    if (pin > 0) {
        --pin;
        ++score_;
    }
    phase_ = kRollTicks;
}

void ArcadeRound::step() {
    if (status_ != ArcadeStatus::playing) return;
    ++tick_;
    if (modifiers_.conveyor && movingRow_ < 0 && tick_ >= nextBeltTick_) {
        beltDirection_ = (beltDirection_ + 1) % choiceColumns_;
        nextBeltTick_ = tick_ + kBeltTicks;
    }
    if (phase_ <= 0 || --phase_ > 0) return;
    switch (mode_) {
        case ArcadeMode::pulse:
            if (beacon_ < 0) startPulse();
            else endPulse(1);
            break;
        case ArcadeMode::mosaic:
            first_ = second_ = -1;
            finishTurn();
            break;
        case ArcadeMode::bank:
            stepRoll();
            break;
        case ArcadeMode::signal: {
            const bool hit = movingRow_ == active_ / columns_ && movingColumn_ == active_ % columns_ &&
                             !blastAffects(movingRow_, movingColumn_, tick_);
            if (hit) {
                ++score_;
                if (modifiers_.deathExplosion) {
                    blastSlot_ = active_;
                    blastUntil_ = tick_ + kBlastTicks;
                }
            }
            movingRow_ = -1;
            finishTurn();
            if (status_ == ArcadeStatus::playing) chooseSignal(hit);
            break;
        }
    }
}

std::optional<int> ArcadeRound::assistedMove() const {
    if (status_ != ArcadeStatus::playing) return std::nullopt;
    switch (mode_) {
        case ArcadeMode::pulse:
            if (beacon_ < 0 || pulseLength_ - phase_ < 7) return std::nullopt;
            return active_;
        case ArcadeMode::mosaic:
            if (second_ >= 0) return std::nullopt;
            for (int i = 0; i < rows_ * columns_; ++i) {
                if ((matched_ & bit(i)) == 0 && i != first_ &&
                    (first_ < 0 || field_[first_] == field_[i])) return i;
            }
            return std::nullopt;
        case ArcadeMode::bank:
            if (movingRow_ >= 0) return std::nullopt;
            if (modifiers_ == ArcadeModifiers{}) {
                for (int row = 0; row < rows_; ++row) {
                    for (int col = choiceColumns_; col < columns_; ++col) {
                        if (field_[row * columns_ + col] > 0) return row * columns_ + 1;
                    }
                }
                return std::nullopt;
            }
            {
                int bestHits = 0;
                std::optional<int> best;
                for (int row = 0; row < rows_; ++row) {
                    for (int col = 0; col < choiceColumns_; ++col) {
                        if (!canChooseLane(row, col)) continue;
                        const int hits = safeRollHits(row, col - 1);
                        if (hits <= bestHits) continue;
                        bestHits = hits;
                        best = row * columns_ + col;
                    }
                }
                return best;
            }
        case ArcadeMode::signal: {
            if (movingRow_ >= 0) return std::nullopt;
            const int row = active_ / columns_;
            const int column = active_ % columns_ - wind_;
            const auto arrival = tick_ + static_cast<std::uint64_t>(38 + 3 * column);
            if (!canChooseLane(row, column) || blastAffects(row, active_ % columns_, arrival))
                return std::nullopt;
            return active_ - wind_;
        }
    }
    return std::nullopt;
}

ArcadeSnapshot ArcadeRound::snapshot() const {
    ArcadeSnapshot view;
    view.rows = rows_;
    view.columns = columns_;
    view.choiceColumns = choiceColumns_;
    view.score = score_;
    view.target = target_;
    view.remaining = remaining_;
    view.railRow = railRow();
    view.conveyorDirection = modifiers_.conveyor ? beltDirection_ : -1;
    view.tideColumn = modifiers_.tide ? kTideColumn : -1;
    view.tideDrift = movingRow_ >= 0 ? movingDrift_ : tideDrift();
    view.protection = protection_;
    if (tick_ < blastUntil_) view.blastTicks = static_cast<int>(blastUntil_ - tick_);
    for (int index = 0; index < rows_ * columns_; ++index) {
        const int row = index / columns_;
        const int column = index % columns_;
        view.inputs[index] = column < choiceColumns_ && canChooseLane(row, column);
        view.blastCells[index] = blastAffects(row, column, tick_);
    }
    switch (mode_) {
        case ArcadeMode::pulse:
            if (beacon_ >= 0) {
                view.cells[active_].face = ArcadeFace::threat;
                view.cells[beacon_].face = ArcadeFace::beacon;
                view.pulseTicks = phase_;
                view.pulseLength = pulseLength_;
            }
            view.busy = beacon_ < 0;
            break;
        case ArcadeMode::mosaic:
            for (int i = 0; i < rows_ * columns_; ++i) {
                if ((matched_ & bit(i)) != 0) view.cells[i] = {ArcadeFace::secured, field_[i]};
                else if (i == first_ || i == second_) view.cells[i] = {ArcadeFace::revealed, field_[i]};
                else view.cells[i].face = ArcadeFace::hidden;
            }
            view.busy = second_ >= 0;
            break;
        case ArcadeMode::bank:
            view.bankColumn = bankColumn_;
            for (int i = 0; i < rows_ * columns_; ++i) {
                const int col = i % columns_;
                if (col < choiceColumns_) view.cells[i] = {ArcadeFace::choice, col};
                else if (i == protectedSlot_) view.cells[i] = {ArcadeFace::protectedPlant, protection_};
                else if (field_[i] > 0)
                    view.cells[i] = {field_[i] > 1 ? ArcadeFace::armored : ArcadeFace::pin, field_[i]};
            }
            view.busy = movingRow_ >= 0;
            if (view.busy) {
                view.projectileRow = static_cast<float>(movingRow_);
                view.projectileColumn = static_cast<float>(movingColumn_) +
                    1.0f - static_cast<float>(phase_) / kRollTicks;
            }
            break;
        case ArcadeMode::signal:
            view.wind = wind_;
            view.cells[active_].face = ArcadeFace::target;
            view.busy = movingRow_ >= 0;
            if (view.busy) {
                const float fraction = 1.0f - static_cast<float>(phase_) / static_cast<float>(flightLength_);
                view.projectileRow = static_cast<float>(movingRow_);
                view.projectileColumn = -0.5f + fraction * (static_cast<float>(movingColumn_) + 0.5f);
                view.projectileHeight = 4.0f * fraction * (1.0f - fraction);
            }
            break;
    }
    return view;
}

} // namespace pvz
