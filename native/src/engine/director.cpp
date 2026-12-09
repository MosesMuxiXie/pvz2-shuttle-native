#include "director.hpp"
#include "tuning.hpp"
#include <algorithm>

namespace pvz::engine {
namespace {
constexpr std::uint64_t ticksOf(double seconds) {
    return static_cast<std::uint64_t>(seconds / tuning::kStepSeconds + 0.5);
}
int pickRow(const ZombieSpawn& spawn, int rows, std::mt19937& rng) {
    if (spawn.row) {
        return *spawn.row;
    }
    if (!spawn.rows.empty()) {
        std::uniform_int_distribution<std::size_t> pick(0, spawn.rows.size() - 1);
        return spawn.rows[pick(rng)];
    }
    std::uniform_int_distribution<int> pick(0, rows > 0 ? rows - 1 : 0);
    return pick(rng);
}
bool isHeavy(const std::string& type) {
    // The heavyweight families enter a beat later so they never stack on a normal
    // zombie in the same frame. S3 replaces this with the real ZombieClass check.
    return type.find("gargantuar") != std::string::npos || type.find("zomboss") != std::string::npos ||
           type.find("mech") != std::string::npos;
}
} // namespace

Director::Director(const LevelDefinition& level, int rows, std::mt19937& rng) {
    waveCount_ = level.waves.size();
    remaining_.assign(waveCount_, 0);
    emptyWaveTicks_.resize(waveCount_);
    if (level.wavePacing) waveStarts_.resize(waveCount_);
    schedule_.reserve(level.waves.size() * 8);
    double clock = 0;
    for (std::size_t w = 0; w < level.waves.size(); ++w) {
        const auto& wave = level.waves[w];
        clock += wave.delay > 0 ? wave.delay : 0.0;
        const auto base = ticksOf(clock);
        const double spread = wave.flag ? tuning::kFlagWaveSpreadSeconds : 0.0;
        const std::size_t count = wave.zombies.size();
        if (count == 0) emptyWaveTicks_[w] = base;
        for (std::size_t i = 0; i < count; ++i) {
            const auto& spawn = wave.zombies[i];
            double offset = 0;
            if (count > 1) {
                offset = spread > 0 ? spread * static_cast<double>(i) / static_cast<double>(count - 1)
                                    : tuning::kMinSpawnSeparationSeconds * static_cast<double>(i);
            }
            if (isHeavy(spawn.type)) {
                offset += tuning::kGargantuarSmashExtraSeconds;
            }
            Spawn entry;
            entry.tick = base + ticksOf(offset);
            entry.type = spawn.type;
            entry.row = pickRow(spawn, rows, rng);
            entry.wave = w;
            entry.flag = wave.flag;
            entry.final = (w + 1 == waveCount_);
            schedule_.push_back(entry);
            ++remaining_[w];
        }
    }
    std::stable_sort(schedule_.begin(), schedule_.end(), [](const Spawn& a, const Spawn& b) {
        if (a.tick != b.tick) return a.tick < b.tick;
        if (a.wave != b.wave) return a.wave < b.wave;
        return a.type < b.type;
    });
    if (!waveStarts_.empty()) {
        for (const auto& spawn : schedule_) {
            if (!waveStarts_[spawn.wave]) waveStarts_[spawn.wave] = spawn.tick;
        }
    }
}

void Director::retimeOpening(double seconds) {
    if (cursor_ != 0 || spawnedWaves_ != 0 || seconds <= 0) return;
    std::optional<std::uint64_t> previous;
    if (!schedule_.empty()) previous = schedule_.front().tick;
    for (const auto time : emptyWaveTicks_) {
        if (time && (!previous || *time < *previous)) previous = time;
    }
    if (!previous) return;
    const auto next = ticksOf(seconds);
    for (auto& spawn : schedule_) spawn.tick = next + (spawn.tick - *previous);
    for (auto& start : waveStarts_) {
        if (start) *start = next + (*start - *previous);
    }
    for (auto& time : emptyWaveTicks_) {
        if (time) *time = next + (*time - *previous);
    }
}

std::optional<std::size_t> Director::waveEligibleForAdvance(std::uint64_t tick,
                                                           std::uint64_t minimumGap) const {
    if (waveStarts_.empty() || cursor_ >= schedule_.size()) return std::nullopt;
    const auto& next = schedule_[cursor_];
    if (next.wave == 0 || next.wave != spawnedWaves_ || tick >= next.tick ||
        waveStarts_[next.wave] != next.tick) return std::nullopt;
    const auto previous = waveStarts_[next.wave - 1];
    if (!previous || tick < *previous || tick - *previous < minimumGap) return std::nullopt;
    // A future wave that already overlapped an earlier group keeps its original timing.
    for (auto i = next.wave + 1; i < waveStarts_.size(); ++i) {
        if (waveStarts_[i] && *waveStarts_[i] < next.tick) return std::nullopt;
    }
    return next.wave - 1;
}

void Director::advanceNextWave(std::uint64_t tick) {
    const auto scheduledTick = schedule_[cursor_].tick;
    const auto skipped = scheduledTick - tick;
    const auto nextWave = schedule_[cursor_].wave;
    for (auto i = cursor_; i < schedule_.size(); ++i) schedule_[i].tick -= skipped;
    for (auto wave = nextWave; wave < waveStarts_.size(); ++wave) {
        if (waveStarts_[wave]) *waveStarts_[wave] -= skipped;
    }
    for (auto wave = nextWave; wave < emptyWaveTicks_.size(); ++wave) {
        auto& time = emptyWaveTicks_[wave];
        if (time) *time = tick + (std::max(*time, scheduledTick) - scheduledTick);
    }
}

std::vector<Spawn> Director::takeDue(std::uint64_t tick) {
    std::vector<Spawn> due;
    while (cursor_ < schedule_.size() && schedule_[cursor_].tick <= tick) {
        const auto& entry = schedule_[cursor_];
        due.push_back(entry);
        if (entry.wave < remaining_.size() && remaining_[entry.wave] > 0) {
            --remaining_[entry.wave];
        }
        ++cursor_;
    }
    while (spawnedWaves_ < waveCount_ && remaining_[spawnedWaves_] == 0) {
        const auto time = emptyWaveTicks_[spawnedWaves_];
        if (time && *time > tick) break;
        ++spawnedWaves_;
    }
    return due;
}

std::uint64_t Director::lastTick() const {
    auto last = schedule_.empty() ? std::uint64_t{0} : schedule_.back().tick;
    for (const auto time : emptyWaveTicks_) if (time) last = std::max(last, *time);
    return last;
}

} // namespace pvz::engine
