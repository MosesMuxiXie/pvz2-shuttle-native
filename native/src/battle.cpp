#include "battle.hpp"
#include "contact.hpp"

#include <algorithm>
#include <iostream>
#include <cmath>
#include <cctype>
#include <limits>
#include <stdexcept>

namespace shuttle {
namespace {

constexpr double stepSeconds = 1.0 / Battle::ticksPerSecond;
constexpr double shotSpeed = 7.0;
constexpr double mowerSpeed = 5.0;
// A lobbed projectile arcs for about nine tenths of a second, so it reaches a
// target that keeps walking while still ignoring whatever stands in the lane.
constexpr int lobFlightTicks = 54;
constexpr double lobSplashRadius = 0.45;
// A boomerang flies out across the lane and comes back, so a zombie in its
// path is struck twice.
constexpr double boomerangSpeed = 6.0;

int ticks(double seconds) {
    if (!std::isfinite(seconds) || seconds < 0 || seconds > 3600) {
        throw std::runtime_error("Unsupported battle timer");
    }
    return static_cast<int>(std::ceil(seconds * Battle::ticksPerSecond - 1e-8));
}

int positiveInteger(const nlohmann::json& definition, const char* key) {
    const auto& value = definition.at(key);
    if (!value.is_number_integer() || value.get<double>() <= 0 || value.get<double>() > 1000000) {
        throw std::runtime_error(std::string("Invalid plant food ") + key);
    }
    return value.get<int>();
}

int optionalFrame(const nlohmann::json& definition, const char* key) {
    const auto found = definition.find(key);
    if (found == definition.end()) {
        return 0;
    }
    if (!found->is_number_integer() || found->get<int>() < 0 || found->get<int>() > 600) {
        throw std::runtime_error(std::string("Invalid plant food ") + key);
    }
    return found->get<int>();
}

int frameOffset(const nlohmann::json& definition, const char* key) {
    const auto& value = definition.at(key);
    if (!value.is_number_integer() || value.get<int>() <= 0 || value.get<int>() > 600) {
        throw std::runtime_error(std::string("Invalid plant food ") + key);
    }
    return value.get<int>();
}

Battle::PlantfoodAbility makePlantfood(const nlohmann::json& definition, Battle::PlantKind kind) {
    using Kind = Battle::PlantKind;
    Battle::PlantfoodAbility ability;
    if (kind == Kind::producer) {
        ability.sunCount = positiveInteger(definition, "sun_count");
        ability.sunValue = positiveInteger(definition, "sun_value");
        const auto& offsets = definition.at("sun_ticks");
        if (!offsets.is_array() || offsets.size() != static_cast<std::size_t>(ability.sunCount)) {
            throw std::runtime_error("Plant-food sun frames must match sun_count");
        }
        int previous = -1;
        for (const auto& entry : offsets) {
            if (!entry.is_number_integer() || entry.get<int>() <= previous || entry.get<int>() > 600) {
                throw std::runtime_error("Invalid plant-food sun frame");
            }
            previous = entry.get<int>();
            ability.sunTicks.push_back(previous);
        }
    } else if (kind == Kind::shooter) {
        ability.projectiles = positiveInteger(definition, "projectiles");
        ability.delayTicks = optionalFrame(definition, "delay_ticks");
        ability.duration = ticks(definition.at("duration").get<double>());
        ability.projectileDamage = definition.at("projectile_damage").get<double>();
        if (ability.duration <= 0 || ability.projectileDamage <= 0 || !std::isfinite(ability.projectileDamage)) {
            throw std::runtime_error("Invalid plant-food burst parameters");
        }
    } else if (kind == Kind::blocker) {
        ability.shieldHealth = positiveInteger(definition, "shield_health");
    } else if (kind == Kind::mine) {
        ability.duplicates = positiveInteger(definition, "duplicates");
        ability.duplicateFlight = ticks(definition.at("duplicate_flight").get<double>());
        ability.duplicateStart = frameOffset(definition, "duplicate_start_ticks");
        ability.duplicateArm = frameOffset(definition, "duplicate_arm_ticks");
        ability.foodDuration = frameOffset(definition, "food_duration_ticks");
        if (ability.duplicateFlight <= 0) { throw std::runtime_error("Invalid mine duplicate flight time"); }
        if (ability.foodDuration < ability.duplicateStart) {
            throw std::runtime_error("Mine plant food ends before its use_action frame");
        }
        if (ability.duplicates > Battle::rows * Battle::columns) {
            throw std::runtime_error("Too many plant-food duplicates");
        }
        ability.blastRadius = definition.at("blast_radius").get<double>();
        if (!std::isfinite(ability.blastRadius) || ability.blastRadius <= 0) {
            throw std::runtime_error("Invalid plant-food mine radius");
        }
        const auto& ranges = definition.at("planting_ranges");
        if (!ranges.is_array() || ranges.empty()) {
            throw std::runtime_error("Missing plant-food planting ranges");
        }
        for (const auto& range : ranges) {
            if (!range.is_array() || range.size() != 2 || !range[0].is_number_integer() ||
                !range[1].is_number_integer() || range[0].get<double>() < 0 ||
                range[1].get<double>() > 1000 || range[0].get<double>() > range[1].get<double>()) {
                throw std::runtime_error("Invalid plant-food planting range");
            }
            ability.plantingRanges.emplace_back(range[0].get<int>(), range[1].get<int>());
        }
    }
    return ability;
}

Battle::Card makeCard(const std::string& id, const nlohmann::json& definition) {
    using Kind = Battle::PlantKind;
    const auto behavior = definition.at("behavior").get<std::string>();
    Kind kind;
    double interval = 0;
    double intervalMin = 0;
    double intervalMax = 0;
    if (behavior == "produce") {
        kind = Kind::producer;
        interval = definition.at("sun_interval").get<double>();
        if (definition.contains("sun_interval_min")) {
            intervalMin = definition.at("sun_interval_min").get<double>();
        }
        if (definition.contains("sun_interval_max")) {
            intervalMax = definition.at("sun_interval_max").get<double>();
        }
    } else if (behavior == "shoot") {
        kind = Kind::shooter;
        interval = definition.at("interval").get<double>();
    } else if (behavior == "mine") {
        kind = Kind::mine;
        interval = definition.at("delay").get<double>();
    } else if (behavior == "lob") {
        kind = Kind::lobber;
        interval = definition.at("interval").get<double>();
    } else if (behavior == "spike") {
        kind = Kind::spike;
        interval = definition.at("interval").get<double>();
    } else if (behavior == "boomerang") {
        kind = Kind::boomerang;
        interval = definition.at("interval").get<double>();
    } else if (behavior == "instant") {
        kind = Kind::instant;
        interval = definition.value("delay", 0.5);
    } else if (behavior == "chomp") {
        kind = Kind::chomper;
        interval = definition.value("interval", 8.0);
    } else if (behavior == "fume") {
        kind = Kind::fumer;
        interval = definition.value("interval", 2.0);
    } else if (behavior == "support") {
        kind = Kind::support;
        interval = definition.value("interval", 1.0);
    } else if (behavior == "wall") {
        kind = Kind::blocker;
    } else {
        throw std::runtime_error("Unsupported seed behavior: " + id);
    }
    Battle::Card card{id, definition.value("name_en", id), kind, definition.at("cost").get<int>(),
            definition.at("hp").get<double>(), definition.value("damage", 0.0),
            ticks(definition.at("cooldown").get<double>()), ticks(interval), definition.value("sun_value", 25)};
    if (const auto ability = definition.find("plantfood_ability"); ability != definition.end()) {
        card.plantfood = makePlantfood(*ability, kind);
    }
    if (const auto splash = definition.find("splash"); splash != definition.end() && splash->is_number()) {
        card.splash = splash->get<double>();
    }
    if (const auto rows = definition.find("rows"); rows != definition.end() && rows->is_array()) {
        std::vector<int> lanes;
        for (const auto& lane : *rows) {
            if (lane.is_number_integer()) {
                lanes.push_back(lane.get<int>());
            }
        }
        if (!lanes.empty()) {
            card.lanes = std::move(lanes);
        }
    }
    card.pierce = definition.value("pierce", false);
    if (const auto slow = definition.find("slow"); slow != definition.end() && slow->is_number()) {
        card.slowFactor = std::clamp(slow->get<double>(), 0.1, 1.0);
    }
    if (const auto extra = definition.find("extra"); extra != definition.end() && extra->is_object()) {
        card.shots = std::clamp(extra->value("shots", 1), 1, 6);
        if (const auto burst = extra->find("burst_interval"); burst != extra->end() && burst->is_number()) {
            card.burstInterval = std::clamp(ticks(burst->get<double>()), 1, 120);
        }
        if (const auto torch = extra->find("fire_multiplier"); torch != extra->end() && torch->is_number()) {
            card.fireMultiplier = torch->get<double>();
        }
        card.blocksLob = extra->value("blocks_lob", false);
    }
    if (intervalMin > 0 || intervalMax > 0) {
        if (intervalMin > 0) {
            card.interval = ticks(intervalMin);
        }
        if (intervalMax > 0) {
            card.intervalMax = ticks(intervalMax);
        }
    }
    return card;
}

bool onBoard(int row, int col) {
    return row >= 0 && row < Battle::rows && col >= 0 && col < Battle::columns;
}

}

Battle::Battle(const Catalog& catalog, const LevelDefinition& level, std::uint32_t seed, EventSink sink)
    : random_(seed), sink_(std::move(sink)), seedBank_(level.seedBank), sun_(level.sun),
      nextSkySun_(ticks(level.extra.value("first_sun", 4.5))),
      skySunBase_(level.extra.value("sky_sun_interval", 8.0)),
      skySunRange_(level.extra.value("sky_sun_range", 0.0)),
      skySunIncrease_(level.extra.value("sky_sun_increase", 0.0)),
      skySunCap_(level.extra.value("sky_sun_cap", 3600.0)),
      skySunValue_(shippedSkySunValue) {
    ticks(skySunBase_);
    ticks(skySunIncrease_);
    ticks(skySunCap_ + skySunRange_);
    if (skySunRange_ < 0 || skySunCap_ < skySunBase_) {
        throw std::runtime_error("Invalid sky sun configuration");
    }
    // The dropper the level actually declares outranks the legacy export in
    // extra: a conveyor level declares none, and two candidates mean the
    // archive itself is ambiguous, so neither may be replaced by a default.
    if (const auto cadence = catalog.sunCadences.find(level.id); cadence != catalog.sunCadences.end()) {
        // A conflicting row (for example countdown_max below countdown_base) is not
        // evidence of a working dropper. Keep the shipped values verbatim and let
        // the level fall back to no sky sun instead of clamping to a guess.
        if (cadence->second.status == "resolved" && cadence->second.issue.empty()) {
            nextSkySun_ = std::max(0, ticks(cadence->second.initialDelay));
            skySunBase_ = cadence->second.countdownBase;
            skySunRange_ = cadence->second.countdownRange;
            skySunIncrease_ = cadence->second.increasePerSun;
            skySunCap_ = cadence->second.countdownMax;
            ticks(skySunBase_);
            ticks(skySunRange_);
            ticks(skySunBase_ + skySunRange_);
        } else {
            nextSkySun_ = std::numeric_limits<int>::max();
            scheduledSkySuns_ = 0;
        }
    }
    // Night levels get no sun from the sky; their decks are paid for by the
    // larger starting bank and by sun-producing plants.
    if (level.extra.value("night", false)) {
        nextSkySun_ = std::numeric_limits<int>::max();
        scheduledSkySuns_ = 0;
    }
    if (const auto timing = level.extra.find("wave_timing"); timing != level.extra.end()) {
        adaptiveTiming_ = true;
        waveTiming_ = {timing->at("jitter").get<double>(), timing->at("health_min").get<double>(),
                       timing->at("health_max").get<double>(), ticks(timing->at("minimum_gap").get<double>()),
                       ticks(timing->at("flag_warning").get<double>())};
        ticks(waveTiming_.jitter);
        if (!std::isfinite(waveTiming_.healthMin) || !std::isfinite(waveTiming_.healthMax) ||
            waveTiming_.healthMin < 0 || waveTiming_.healthMax > 1 || waveTiming_.healthMin > waveTiming_.healthMax) {
            throw std::runtime_error("Invalid wave health threshold");
        }
    }
    for (const auto& id : level.deck) {
        cards_.push_back(makeCard(id, catalog.plants.at(id)));
    }
    const auto carts = level.extra.find("minecarts");
    const auto shipped = catalog.railcarts.find(level.id);
    if (carts != level.extra.end() || shipped != catalog.railcarts.end()) {
        if (carts != level.extra.end()) {
        if (!carts->is_array()) {
            throw std::runtime_error("Invalid minecart rows");
        }
        for (const auto& entry : *carts) {
            if (!entry.is_number_integer()) {
                throw std::runtime_error("Invalid minecart row");
            }
            const int row = entry.get<int>();
            if (row < 0 || row >= rows) {
                throw std::runtime_error("Minecart row is outside the board");
            }
        }
        }
        if (shipped != catalog.railcarts.end()) {
            if (!shipped->second.unsupported.empty()) {
                throw std::runtime_error("Railcart layout is unsupported: " + level.id);
            }
            // Cart columns and rail spans come from the shipped RailcartProperties.
            // A column can carry several spans, so a cart claims the one that
            // actually contains its shipped row; picking the first span in the
            // column sent second-storey carts to the wrong floor.
            for (const auto& cart : shipped->second.carts) {
                int railStart = 0;
                int railEnd = rows - 1;
                const RailcartLayout::Rail* best = nullptr;
                for (const auto& rail : shipped->second.rails) {
                    if (rail.col != cart.col) {
                        continue;
                    }
                    if (cart.row >= rail.rowStart && cart.row <= rail.rowEnd) {
                        best = &rail;
                        break;
                    }
                    if (best == nullptr ||
                        std::abs(cart.row - rail.rowStart) + std::abs(cart.row - rail.rowEnd) <
                            std::abs(cart.row - best->rowStart) + std::abs(cart.row - best->rowEnd)) {
                        best = &rail;
                    }
                }
                if (best != nullptr) {
                    railStart = best->rowStart;
                    railEnd = best->rowEnd;
                }
                railStart = std::clamp(railStart, 0, rows - 1);
                railEnd = std::clamp(railEnd, railStart, rows - 1);
                const int restRow = std::clamp(cart.row, railStart, railEnd);
                minecarts_.push_back(
                    Minecart{restRow, cart.col + 0.5, false, 0, cart.col, static_cast<double>(restRow), railStart, railEnd, 1});
            }
        } else {
            // No preset for this level: park one cart at the left edge of each listed row.
            for (const auto& entry : *carts) {
                const int row = entry.get<int>();
                minecarts_.push_back(Minecart{row, 0.5, false, 0, 0, static_cast<double>(row), 0, rows - 1, 1});
            }
        }
    }
    catalog_ = &catalog;
    if (level.vasebreaker) {
        vasebreaker_ = true;
        const auto layout = level.extra.find("vases");
        if (layout == level.extra.end() || !layout->is_array() || layout->empty()) {
            throw std::runtime_error("Vasebreaker level has no vase layout");
        }
        for (const auto& entry : *layout) {
            if (!entry.is_object()) {
                throw std::runtime_error("Invalid vase entry");
            }
            Vase vase;
            vase.row = entry.at("row").get<int>();
            vase.col = entry.at("col").get<int>();
            if (vase.row < 0 || vase.row >= rows || vase.col < 0 || vase.col >= columns) {
                throw std::runtime_error("Vase is outside the board");
            }
            vase.plant = entry.value("plant", std::string{});
            vase.zombie = entry.value("zombie", std::string{});
            vase.collect = entry.value("collect", std::string{});
            vase.origin = entry.value("origin", std::string{});
            const int hiding = (vase.plant.empty() ? 0 : 1) + (vase.zombie.empty() ? 0 : 1) +
                               (vase.collect.empty() ? 0 : 1);
            if (hiding != 1) {
                throw std::runtime_error("Vase must hide exactly one thing");
            }
            if (!vase.collect.empty() && vase.collect != "plantfood" && vase.collect != "sun") {
                throw std::runtime_error("Vase hides an unknown collectable: " + vase.collect);
            }
            if (!vase.plant.empty() && catalog.plants.find(vase.plant) == catalog.plants.end()) {
                throw std::runtime_error("Vase hides an unknown plant: " + vase.plant);
            }
            if (!vase.zombie.empty() && catalog.zombies.find(vase.zombie) == catalog.zombies.end()) {
                throw std::runtime_error("Vase hides an unknown zombie: " + vase.zombie);
            }
            if (!vase.zombie.empty()) {
                const auto& definition = catalog.zombies.at(vase.zombie);
                double armor = 0;
                if (const auto entries = definition.find("armor"); entries != definition.end()) {
                    for (const auto& entry : *entries) {
                        armor += entry.at("hp").get<double>();
                    }
                }
                vase.hp = definition.at("hp").get<double>() + armor;
                vase.speed = definition.at("speed").get<double>();
                vase.eat = definition.at("eat_dps").get<double>();
                vase.armored = armor > 0;
            }
            vases_.push_back(vase);
        }
    }

    for (const auto& wave : level.waves) {
        auto& spawns = waves_.emplace_back(Wave{ticks(wave.delay), wave.flag, {}}).zombies;
        std::array<double, rows> nextX;
        nextX.fill(columns + 0.2);
        for (const auto& spawn : wave.zombies) {
            const auto& definition = catalog.zombies.at(spawn.type);
            const double body = definition.at("hp").get<double>();
            double armor = 0;
            if (const auto entries = definition.find("armor"); entries != definition.end()) {
                for (const auto& entry : *entries) {
                    armor += entry.at("hp").get<double>();
                }
            }
            const auto append = [&](int row) {
                spawns.push_back({row, nextX[row], body + armor, definition.at("speed").get<double>(),
                                  definition.at("eat_dps").get<double>(), armor > 0, spawn.type});
                nextX[row] += 0.65;
            };
            bool expanded = false;
            for (const auto row : spawn.rows) {
                if (row >= 0 && row < rows) {
                    append(row);
                    expanded = true;
                }
            }
            if (!expanded) {
                const int row = spawn.row.value_or(-1);
                append(row >= 0 && row < rows ? row : static_cast<int>(random_() % rows));
            }
        }
        int remainingFood = wave.additionalPlantfood;
        for (auto& zombie : spawns) {
            if (remainingFood <= 0) {
                break;
            }
            if (catalog.zombies.at(zombie.type).value("can_spawn_plantfood", true)) {
                zombie.carriesPlantfood = true;
                --remainingFood;
            }
        }
    }
    if (vasebreaker_) {
        // The mode is driven entirely by its vases. The shipped wave list is a
        // placeholder for the arcade board, so running it would send zombies no
        // version of the original mode starts with.
        waves_.clear();
    }
    if (!waves_.empty()) {
        nextWaveAt_ = waves_.front().delay;
    }
    if (level.extra.contains("boss")) {
        const auto found = catalog.bosses.find(level.id);
        if (found == catalog.bosses.end()) {
            throw std::runtime_error("Boss level has no boss layout");
        }
        levelId_ = level.id;
        bossDefinition_ = std::make_shared<const BossDefinition>(found->second);
        for (const auto& stage : bossDefinition_->stages) {
            for (const auto& summon : stage.summons) {
                for (const auto& shipped : summon.zombies) {
                    const auto type = resolveZombieType(catalog, shipped, level.id);
                    bossZombieAlias_.emplace(shipped, type);
                    if (bossTemplates_.contains(type)) {
                        continue;
                    }
                    const auto& definition = catalog.zombies.at(type);
                    double armor = 0;
                    if (const auto entries = definition.find("armor"); entries != definition.end()) {
                        for (const auto& entry : *entries) {
                            armor += entry.at("hp").get<double>();
                        }
                    }
                    bossTemplates_.emplace(type, Zombie{0, 0.0, definition.at("hp").get<double>() + armor,
                                                        definition.at("speed").get<double>(),
                                                        definition.at("eat_dps").get<double>(), armor > 0, type, 0, 0,
                                                        false});
                }
            }
        }
    }
}

double Battle::sample(double minimum, double maximum) {
    if (minimum == maximum) {
        return minimum;
    }
    constexpr double rngRange = static_cast<double>(std::mt19937::max()) + 1.0;
    return minimum + (maximum - minimum) * (static_cast<double>(random_()) / rngRange);
}

bool Battle::isPlantCellAvailable(int row, int col) const {
    if (!onBoard(row, col)) {
        return false;
    }
    if (bossDefinition_ && col >= columns - bossDefinition_->reservedColumns) {
        return false;
    }
    if (std::ranges::any_of(plants_, [=](const Plant& p) { return p.row == row && p.col == col; })) {
        return false;
    }
    // An unopened vase occupies its square: planting over it would hide the
    // reward the player is meant to break out.
    return !std::ranges::any_of(vases_, [=](const Vase& vase) {
        return !vase.broken && vase.row == row && vase.col == col;
    });
}

bool Battle::canSelectCard(int card) const {
    if (card < 0 || static_cast<std::size_t>(card) >= cards_.size()) {
        return false;
    }
    const auto& entry = cards_[static_cast<std::size_t>(card)];
    if (entry.selected) {
        return true;
    }
    const auto free = freeSeeds_.find(entry.id);
    return free != freeSeeds_.end() && free->second > 0;
}

bool Battle::toggleCard(int card) {
    if (phase_ != Phase::choosing || card < 0 || static_cast<std::size_t>(card) >= cards_.size()) {
        return false;
    }
    auto& entry = cards_[card];
    if (!entry.selected && std::ranges::count(cards_, true, &Card::selected) >= seedBank_) {
        return false;
    }
    entry.selected = !entry.selected;
    emit("seed_toggled", [&] { return nlohmann::json{{"card", card}, {"plant", entry.id}, {"selected", entry.selected}}; });
    return true;
}

bool Battle::start() {
    if (phase_ != Phase::choosing ||
        (!vasebreaker_ && !std::ranges::any_of(cards_, &Card::selected))) {
        return false;
    }
    phase_ = Phase::playing;
    emit("battle_started", [&] { return nlohmann::json{{"sun", sun_}, {"waves", waves_.size()}}; });
    if (bossDefinition_) {
        const auto& first = bossDefinition_->stages.front();
        boss_.id = nextZombieId_++;
        boss_.row = bossDefinition_->spawnRow;
        boss_.x = bossDefinition_->spawnColumn + 0.5;
        boss_.hp = first.hitPoints;
        boss_.stage = 0;
        boss_.active = true;
        boss_.defeated = false;
        boss_.nextActionAt = tick_ + ticks(first.idleMin);
        emit("boss_spawned", [&] {
            return nlohmann::json{{"mech", bossDefinition_->mech},
                                  {"row", boss_.row},
                                  {"column", boss_.x - 0.5},
                                  {"hp", boss_.hp},
                                  {"stage", boss_.stage}};
        });
    }
    return true;
}

bool Battle::plant(int card, int row, int col) {
    if (phase_ != Phase::playing || !isPlantCellAvailable(row, col) || card < 0 ||
        static_cast<std::size_t>(card) >= cards_.size()) {
        return false;
    }
    auto& entry = cards_[card];
    // A vase can hand out a seed for free, so it ignores the sun cost and the
    // seed packet's recharge until that free copy is used up.
    const auto free = freeSeeds_.find(entry.id);
    const bool granted = free != freeSeeds_.end() && free->second > 0;
    if (!granted && (!entry.selected || tick_ < entry.availableAt || sun_ < entry.cost)) {
        return false;
    }
    // A chomper waits with its mouth open, so its first bite does not wait out
    // the digest interval the way a shooter waits for its rhythm.
    const int firstAction = entry.kind == PlantKind::shooter || entry.kind == PlantKind::chomper
                                    ? tick_
                                    : tick_ + entry.interval;
    plants_.push_back({card, row, col, entry.hp, firstAction});
    plants_.back().instanceId = nextPlantId_++;
    if (granted) {
        if (--free->second <= 0) {
            freeSeeds_.erase(free);
        }
    } else {
        entry.availableAt = tick_ + entry.recharge;
        sun_ -= entry.cost;
    }
    emit("plant_placed", [&] {
        return nlohmann::json{{"plant", entry.id}, {"row", row}, {"col", col},
                              {"cost", granted ? 0 : entry.cost}, {"sun", sun_}};
    });
    return true;
}

bool Battle::breakVase(int row, int col) {
    if (phase_ != Phase::playing) {
        return false;
    }
    const auto vase = std::ranges::find_if(vases_, [=](const Vase& entry) {
        return entry.row == row && entry.col == col && !entry.broken;
    });
    if (vase == vases_.end() ||
        std::ranges::any_of(plants_, [=](const Plant& p) { return p.row == row && p.col == col; })) {
        return false;
    }
    vase->broken = true;
    if (!vase->zombie.empty()) {
        zombies_.push_back({row, col + 0.5, vase->hp, vase->speed, vase->eat, vase->armored,
                            vase->zombie, nextZombieId_++, 0, false});
        emit("vase_broken", [&] {
            return nlohmann::json{{"row", row}, {"col", col}, {"zombie", vase->zombie}};
        });
    } else if (!vase->collect.empty()) {
        if (vase->collect == "plantfood") {
            ++plantfood_;
        } else {
            addSun(row, col, 25, "vase");
        }
        emit("vase_broken", [&] {
            return nlohmann::json{{"row", row}, {"col", col}, {"collect", vase->collect}};
        });
    } else {
        ++freeSeeds_[vase->plant];
        // A vase may hide a plant the level never offered, so its card has to
        // exist before the free seed can be planted.
        if (std::ranges::none_of(cards_, [&](const Card& card) { return card.id == vase->plant; })) {
            cards_.push_back(makeCard(vase->plant, catalog_->plants.at(vase->plant)));
            emit("card_added", [&] {
                return nlohmann::json{{"plant", vase->plant}, {"slot", cards_.size() - 1}};
            });
        }
        emit("vase_broken", [&] {
            return nlohmann::json{{"row", row}, {"col", col}, {"plant", vase->plant}};
        });
    }
    return true;
}

bool Battle::shovel(int row, int col) {
    if (phase_ != Phase::playing ||
        std::erase_if(plants_, [=](const Plant& p) { return p.row == row && p.col == col; }) == 0) {
        return false;
    }
    emit("plant_removed", [&] { return nlohmann::json{{"row", row}, {"col", col}, {"source", "shovel"}}; });
    return true;
}

bool Battle::collectSun(int row, int col) {
    if (phase_ != Phase::playing) {
        return false;
    }
    const auto match = std::ranges::find_if(suns_, [=](const Sun& sun) { return sun.row == row && sun.col == col; });
    if (match == suns_.end()) {
        return false;
    }
    sun_ += match->value;
    emit("sun_collected", [&] { return nlohmann::json{{"row", row}, {"col", col}, {"amount", match->value}, {"sun", sun_}}; });
    suns_.erase(match);
    return true;
}

bool Battle::collectPlantfood(int row, int col) {
    if (phase_ != Phase::playing) {
        return false;
    }
    const auto match = std::ranges::find_if(plantfoodDrops_, [=](const Plantfood& drop) {
        return drop.row == row && drop.col == col;
    });
    if (match == plantfoodDrops_.end()) {
        return false;
    }
    plantfoodDrops_.erase(match);
    ++plantfood_;
    emit("plantfood_collected", [&] { return nlohmann::json{{"row", row}, {"col", col}, {"inventory", plantfood_}}; });
    return true;
}

bool Battle::usePlantfood(int row, int col) {
    if (phase_ != Phase::playing || plantfood_ <= 0) { return false; }
    const auto target = std::ranges::find_if(plants_, [=](const Plant& plant) {
        return plant.row == row && plant.col == col && plant.hp > 0;
    });
    if (target == plants_.end() || target->foodEndsAt > tick_ || target->landingAt > tick_) { return false; }
    const auto& card = cards_[target->card];
    if (!card.plantfood) { return false; }
    const auto& ability = *card.plantfood;
    if (card.kind == PlantKind::blocker && target->armor == ability.shieldHealth) { return false; }

    --plantfood_;
    emit("plantfood_used", [&] {
        return nlohmann::json{{"row", row}, {"col", col}, {"plant", card.id}, {"inventory", plantfood_}};
    });
    if (card.kind == PlantKind::producer) {
        target->foodSuns = 0;
        target->foodStartedAt = tick_;
        target->foodEndsAt = tick_ + ability.sunTicks.back();
    } else if (card.kind == PlantKind::shooter) {
        target->foodShots = ability.projectiles;
        target->foodWarmup = ability.delayTicks;
        target->foodStartedAt = tick_;
        target->foodEndsAt = tick_ + ability.delayTicks + ability.duration;
    } else if (card.kind == PlantKind::blocker) {
        target->hp = std::max(target->hp, card.hp);
        target->armor = ability.shieldHealth;
        emit("plantfood_shield", [&] {
            return nlohmann::json{{"row", row}, {"col", col}, {"hp", target->hp}, {"armor", target->armor}};
        });
        emit("plantfood_finished", [&] { return nlohmann::json{{"plant", card.id}, {"row", row}, {"col", col}}; });
    } else if (card.kind == PlantKind::mine) {
        target->foodStartedAt = tick_;
        target->foodEndsAt = tick_ + ability.foodDuration;
        target->duplicateAt = tick_ + ability.duplicateStart;
        target->actionAt = tick_ + ability.foodDuration;
    }
    return true;
}

void Battle::addSun(int row, int col, int value, const char* source) {
    suns_.push_back({row, col, value, tick_ + 10 * ticksPerSecond});
    emit("sun_dropped", [&] { return nlohmann::json{{"row", row}, {"col", col}, {"amount", value}, {"source", source}}; });
}

void Battle::finish(Phase phase) {
    phase_ = phase;
    emit("battle_finished", [&] {
        return nlohmann::json{{"result", phase == Phase::won ? "won" : "lost"}, {"waves_started", wavesStarted_}};
    });
}

void Battle::updateWaves() {
    if (wavesStarted_ >= waves_.size()) {
        return;
    }
    bool early = false;
    if (!flagWarning_ && adaptiveTiming_ && wavesStarted_ > 0 && tick_ - lastWaveAt_ >= waveTiming_.minimumGap) {
        double remainingHealth = 0;
        for (const auto& zombie : zombies_) {
            if (zombie.wave == wavesStarted_) {
                remainingHealth += std::trunc(zombie.hp);
            }
        }
        early = remainingHealth <= waveHealthThreshold_ && tick_ < nextWaveAt_;
    }
    if (!early && tick_ < nextWaveAt_) {
        return;
    }
    const auto& wave = waves_[wavesStarted_];
    const char* trigger = flagWarning_ ? "warning_elapsed" : early ? "health" : "timer";
    if (wave.flag && !flagWarning_ && waveTiming_.warning > 0) {
        flagWarning_ = true;
        nextWaveAt_ = tick_ + waveTiming_.warning;
        emit("flag_warning", [&] {
            return nlohmann::json{{"wave", wavesStarted_ + 1}, {"spawn_tick", nextWaveAt_}, {"trigger", trigger}};
        });
        return;
    }
    flagWarning_ = false;
    ++wavesStarted_;
    lastWaveAt_ = tick_;
    emit("wave_started", [&] {
        return nlohmann::json{{"wave", wavesStarted_}, {"flag", wave.flag}, {"trigger", trigger}};
    });
    double initialHealth = 0;
    for (auto zombie : wave.zombies) {
        zombie.id = nextZombieId_++;
        zombie.wave = wavesStarted_;
        initialHealth += zombie.hp;
        emit("zombie_spawned", [&] {
            return nlohmann::json{{"zombie", zombie.type}, {"id", zombie.id}, {"row", zombie.row},
                                  {"wave", zombie.wave}, {"hp", zombie.hp}, {"plantfood", zombie.carriesPlantfood}};
        });
        zombies_.push_back(std::move(zombie));
    }
    if (wavesStarted_ < waves_.size()) {
        const auto& next = waves_[wavesStarted_];
        nextWaveAt_ = tick_ + next.delay + (next.flag ? 0 : ticks(sample(0, waveTiming_.jitter)));
        waveHealthThreshold_ = std::trunc(initialHealth * sample(waveTiming_.healthMin, waveTiming_.healthMax));
        emit("wave_scheduled", [&] {
            return nlohmann::json{{"wave", wavesStarted_ + 1}, {"timer_tick", nextWaveAt_},
                                  {"health_threshold", waveHealthThreshold_}};
        });
    }
}

void Battle::step() {
    if (phase_ != Phase::playing) {
        return;
    }
    ++tick_;
    if (tick_ >= nextSkySun_) {
        const int row = static_cast<int>(random_() % rows);
        const int col = static_cast<int>(random_() % columns);
        addSun(row, col, skySunValue_, "sky");
        const double base = std::min(skySunCap_, skySunBase_ + ++scheduledSkySuns_ * skySunIncrease_);
        nextSkySun_ = tick_ + std::max(1, ticks(base + sample(0, skySunRange_)));
    }
    for (const auto& sun : suns_) {
        if (sun.expiresAt <= tick_) {
            emit("sun_expired", [&] { return nlohmann::json{{"row", sun.row}, {"col", sun.col}, {"amount", sun.value}}; });
        }
    }
    std::erase_if(suns_, [this](const Sun& sun) { return sun.expiresAt <= tick_; });
    updatePlants();
    updateMinecarts();
    updateBoss();
    flushPendingShots();
    updateShots();
    flushPendingSummons();
    updateZombies();
    if (phase_ == Phase::lost) {
        return;
    }
    updateMowers();
    for (const auto& plant : plants_) {
        if (plant.hp <= 0) {
            emit("plant_removed", [&] {
                return nlohmann::json{{"row", plant.row}, {"col", plant.col}, {"plant", cards_[plant.card].id},
                                      {"source", cards_[plant.card].kind == PlantKind::mine ? "detonated" : "damage"}};
            });
        }
    }
    std::erase_if(plants_, [](const Plant& p) { return p.hp <= 0; });
    for (const auto& zombie : zombies_) {
        if (zombie.hp > 0) {
            continue;
        }
        emit("zombie_defeated", [&] { return nlohmann::json{{"id", zombie.id}, {"wave", zombie.wave}}; });
        if (zombie.carriesPlantfood) {
            const auto col = std::clamp(static_cast<int>(zombie.x), 0, columns - 1);
            plantfoodDrops_.push_back({zombie.row, col});
            emit("plantfood_dropped", [&] {
                return nlohmann::json{{"id", zombie.id}, {"wave", zombie.wave}, {"row", zombie.row}, {"col", col}};
            });
        }
    }
    std::erase_if(zombies_, [](const Zombie& z) { return z.hp <= 0; });
    if (phase_ == Phase::playing) {
        if (boss_.defeated) {
            // A boss level is won by the Zomboss, not by outlasting the waves.
            finish(Phase::won);
            return;
        }
        updateWaves();
        const bool cleared = wavesStarted_ == waves_.size() && zombies_.empty();
        if (cleared) {
            // Clearing the waves is only a win when the level's own objective is
            // met too: a live Zomboss or an unopened vase means the mode is not
            // over, however empty the lawn looks.
            const bool bossStanding = boss_.active && !boss_.defeated;
            const bool vasesHidden = vasebreaker_ && std::ranges::any_of(vases_, [](const Vase& vase) {
                                         return !vase.broken;
                                     });
            if (!bossStanding && !vasesHidden) {
                finish(Phase::won);
            }
        }
    }
}

void Battle::updatePlantfood(Plant& plant, const Card& card, std::vector<Plant>& spawned) {
    const auto& ability = *card.plantfood;
    if (card.kind == PlantKind::producer) {
        while (plant.foodSuns < static_cast<int>(ability.sunTicks.size()) &&
               tick_ - plant.foodStartedAt >= ability.sunTicks[static_cast<std::size_t>(plant.foodSuns)]) {
            addSun(plant.row, plant.col, ability.sunValue, "plantfood");
            ++plant.foodSuns;
        }
    } else if (card.kind == PlantKind::shooter) {
        // PF_on holds the first pea back until the shooter's warm-up frames pass.
        const auto elapsed = std::clamp(tick_ - plant.foodStartedAt - plant.foodWarmup, 0, ability.duration);
        const auto expected = static_cast<int>(static_cast<std::int64_t>(elapsed) * ability.projectiles / ability.duration);
        while (ability.projectiles - plant.foodShots < expected) {
            shots_.push_back({plant.row, plant.col + 0.5, ability.projectileDamage, true});
            --plant.foodShots;
            emit("plantfood_projectile", [&] {
                return nlohmann::json{{"row", plant.row}, {"col", plant.col}, {"damage", ability.projectileDamage}};
            });
        }
    } else if (card.kind == PlantKind::mine && plant.duplicateAt > 0 && tick_ >= plant.duplicateAt) {
        plant.duplicateAt = 0;
        spawnMineClones(plant, ability, spawned);
    }
    if (tick_ >= plant.foodEndsAt) {
        plant.foodEndsAt = 0;
        plant.foodStartedAt = 0;
        if (card.kind == PlantKind::shooter) { plant.actionAt = tick_ + card.interval; }
        emit("plantfood_finished", [&] {
            return nlohmann::json{{"plant", card.id}, {"row", plant.row}, {"col", plant.col}};
        });
    }
}

void Battle::spawnMineClones(const Plant& source, const PlantfoodAbility& ability, std::vector<Plant>& spawned) {
    const auto occupied = [&](int row, int col) {
        if (!isPlantCellAvailable(row, col)) {
            return true;
        }
        return std::ranges::any_of(spawned, [=](const Plant& plant) { return plant.row == row && plant.col == col; });
    };
    std::vector<std::pair<int, int>> empty;
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < columns; ++col) {
            if (!occupied(row, col)) { empty.emplace_back(row, col); }
        }
    }
    std::vector<int> chosenRows;
    const auto& card = cards_[source.card];
    for (int copy = 0; copy < ability.duplicates && !empty.empty(); ++copy) {
        std::pair<int, int> cell{-1, -1};
        // Ranges are tried in configured order (rightmost first); the first pass keeps
        // duplicate rows distinct, the second pass reuses a row once every row is taken.
        for (int pass = 0; pass < 2 && cell.first < 0; ++pass) {
            for (const auto& [left, right] : ability.plantingRanges) {
                std::vector<std::pair<int, int>> candidates;
                for (const auto& square : empty) {
                    if (square.second < left || square.second > right) { continue; }
                    if (pass == 0 && std::ranges::find(chosenRows, square.first) != chosenRows.end()) { continue; }
                    candidates.push_back(square);
                }
                if (candidates.empty()) { continue; }
                cell = candidates[random_() % candidates.size()];
                break;
            }
        }
        if (cell.first < 0) { break; }
        std::erase(empty, cell);
        chosenRows.push_back(cell.first);
        Plant clone{source.card, cell.first, cell.second, card.hp,
                    tick_ + ability.duplicateFlight + ability.duplicateArm};
        clone.instanceId = nextPlantId_++;
        clone.landingAt = tick_ + ability.duplicateFlight;
        clone.flightFromRow = source.row;
        clone.flightFromCol = source.col;
        emit("plantfood_duplicate", [&] {
            return nlohmann::json{{"plant", card.id}, {"row", clone.row}, {"col", clone.col},
                                  {"armed", false}, {"landing_tick", clone.landingAt}};
        });
        spawned.push_back(clone);
    }
}

void Battle::updatePlants() {
    std::vector<Plant> spawned;
    for (auto& plant : plants_) {
        const auto& card = cards_[plant.card];
        if (plant.landingAt > tick_) { continue; }
        if (plant.landingAt != 0) {
            plant.landingAt = 0;
            emit("plantfood_duplicate_landed", [&] {
                return nlohmann::json{{"plant", card.id}, {"row", plant.row}, {"col", plant.col}};
            });
        }
        if (plant.foodEndsAt > 0) {
            updatePlantfood(plant, card, spawned);
            continue;
        }
        if (tick_ < plant.actionAt) {
            continue;
        }
        const double x = plant.col + 0.5;
        if (card.kind == PlantKind::instant) {
            const bool rowWide = card.splash >= 9.0;
            const double halfHeight = std::max(0.5, card.splash * 0.5);
            for (auto& z : zombies_) {
                if (z.hp <= 0) {
                    continue;
                }
                if (rowWide) {
                    if (z.row != plant.row) {
                        continue;
                    }
                } else if (std::abs(z.row - plant.row) > halfHeight || std::abs(z.x - x) > card.splash) {
                    continue;
                }
                damageZombie(z, card.damage, "instant");
            }
            const double rowSlack = rowWide ? 0.0 : std::max(0.5, card.splash * 0.5);
            if (rowWide ? bossWithin(plant.row, -1.0, columns + 1.0, rowSlack)
                        : bossWithin(plant.row, x - card.splash, x + card.splash, rowSlack)) {
                damageBoss(card.damage, "instant");
            }
            emit("instant_blast", [&] {
                return nlohmann::json{{"plant", card.id}, {"row", plant.row}, {"col", plant.col},
                                      {"damage", card.damage}};
            });
            plant.hp = 0;
        } else if (card.kind == PlantKind::producer) {
            addSun(plant.row, plant.col, card.sunValue, "plant");
            plant.actionAt = tick_ + (card.intervalMax > card.interval
                                          ? card.interval + static_cast<int>(sample(0.0, card.intervalMax - card.interval + 1))
                                          : card.interval);
        } else if (card.kind == PlantKind::shooter) {
            // Every lane the card covers is checked; a repeater fires a burst of peas.
            std::vector<int> firing;
            for (const int offset : card.lanes) {
                const int lane = plant.row + offset;
                if (lane < 0 || lane >= rows) {
                    continue;
                }
                const auto target = std::ranges::find_if(zombies_, [&](const Zombie& z) {
                    return z.hp > 0 && z.row == lane && z.x >= x - 0.2;
                });
                // A Zomboss is not a wave zombie, so shooters aim at it directly.
                if (target != zombies_.end() || bossWithin(lane, x, columns + 1.0)) {
                    firing.push_back(lane);
                }
            }
            if (!firing.empty()) {
                for (const int lane : firing) {
                    for (int shot = 0; shot < card.shots; ++shot) {
                        Shot pea{lane, x, card.damage, false};
                        pea.slow = card.slowFactor;
                        pea.pierce = card.pierce;
                        pea.friendly = true;
                        pendingShots_.push_back({tick_ + shot * card.burstInterval, std::move(pea), plant.instanceId});
                    }
                }
                plant.actionAt = tick_ + card.interval;
            }
        } else if (card.kind == PlantKind::lobber) {
            const auto target = std::ranges::find_if(zombies_, [&](const Zombie& z) {
                return z.hp > 0 && z.row == plant.row && z.x > x;
            });
            const bool bossAhead = bossWithin(plant.row, x, columns + 1.0);
            if (target != zombies_.end() || bossAhead) {
                const bool onBoss = target == zombies_.end();
                const double landingX = onBoss ? boss_.x : target->x;
                const int landingId = onBoss ? boss_.id : target->id;
                Shot cabbage{plant.row, landingX, card.damage, false, true, tick_ + lobFlightTicks, landingId};
                cabbage.friendly = true;
                shots_.push_back(std::move(cabbage));
                emit("lob_launched", [&] {
                    return nlohmann::json{{"plant", card.id}, {"row", plant.row}, {"col", plant.col},
                                          {"target", landingId}, {"landing_tick", tick_ + lobFlightTicks}};
                });
                plant.actionAt = tick_ + card.interval;
            }
        } else if (card.kind == PlantKind::spike) {
            const auto onTile = [&](const Zombie& z) {
                return z.hp > 0 && z.row == plant.row && std::abs(z.x - x) <= 0.5;
            };
            if (std::ranges::any_of(zombies_, onTile)) {
                for (auto& z : zombies_) {
                    if (onTile(z)) {
                        damageZombie(z, card.damage, "spike");
                    }
                }
                plant.actionAt = tick_ + card.interval;
            }
        } else if (card.kind == PlantKind::boomerang) {
            const bool targetAhead = std::ranges::any_of(zombies_, [&](const Zombie& z) {
                return z.hp > 0 && z.row == plant.row && z.x > x;
            });
            if (targetAhead || bossWithin(plant.row, x, columns + 1.0)) {
                Shot shot{plant.row, x, card.damage, false};
                shot.boomerang = true;
                shot.startX = x;
                shots_.push_back(std::move(shot));
                emit("boomerang_launched", [&] {
                    return nlohmann::json{{"plant", card.id}, {"row", plant.row}, {"col", plant.col}};
                });
                plant.actionAt = tick_ + card.interval;
            }
        } else if (card.kind == PlantKind::chomper) {
            const auto target = std::ranges::find_if(zombies_, [&](const Zombie& z) {
                return z.hp > 0 && z.row == plant.row && z.x > x && z.x <= x + 1.2;
            });
            if (target != zombies_.end()) {
                damageZombie(*target, card.damage, "chomp");
                emit("chomp_bite", [&] {
                    return nlohmann::json{{"plant", card.id}, {"row", plant.row}, {"col", plant.col},
                                          {"target", target->id}};
                });
                plant.actionAt = tick_ + card.interval;
            }
        } else if (card.kind == PlantKind::fumer) {
            const auto inRange = [&](const Zombie& z) {
                return z.hp > 0 && z.row == plant.row && z.x > x && z.x <= x + 4.0;
            };
            const bool bossInCloud = bossWithin(plant.row, x, x + 4.0);
            if (std::ranges::any_of(zombies_, inRange) || bossInCloud) {
                for (auto& z : zombies_) {
                    if (inRange(z)) {
                        damageZombie(z, card.damage, "fume");
                    }
                }
                if (bossInCloud) {
                    damageBoss(card.damage, "fume");
                }
                emit("fume_puff", [&] {
                    return nlohmann::json{{"plant", card.id}, {"row", plant.row}, {"col", plant.col}};
                });
                plant.actionAt = tick_ + card.interval;
            }
        } else if (card.kind == PlantKind::mine) {
            const auto contact = [&](const Zombie& z) {
                return z.hp > 0 && z.row == plant.row && std::abs(z.x - x) <= 0.55;
            };
            if (std::ranges::any_of(zombies_, contact)) {
                const double radius = card.plantfood ? card.plantfood->blastRadius : 0.55;
                for (auto& z : zombies_) {
                    if (z.hp > 0 && z.row == plant.row && std::abs(z.x - x) <= radius) {
                        damageZombie(z, card.damage, "mine");
                    }
                }
                plant.hp = 0;
            }
        }
    }
    for (auto& clone : spawned) { plants_.push_back(std::move(clone)); }
}

void Battle::damageZombie(Zombie& zombie, double amount, const char* source) {
    zombie.hp -= amount;
    emit("zombie_damaged", [&] {
        return nlohmann::json{{"id", zombie.id}, {"kind", "zombie"}, {"type", zombie.type},
                              {"wave", zombie.wave}, {"source", source}, {"damage", amount},
                              {"hp", std::max(0.0, zombie.hp)}};
    });
}

void Battle::flushPendingShots() {
    // A volley leaves the muzzle one pea at a time; the spacing is part of the
    // plant's behaviour, so each pea gets its own spawn event.
    for (const auto& pending : pendingShots_) {
        if (pending.at > tick_) {
            continue;
        }
        const bool sourceAlive = std::ranges::any_of(plants_, [&](const Plant& source) {
            return source.instanceId == pending.sourceId && source.hp > 0;
        });
        if (!sourceAlive) {
            continue;
        }
        emit("projectile_spawned", [&] {
            return nlohmann::json{{"row", pending.shot.row}, {"x", pending.shot.x},
                                  {"damage", pending.shot.damage}, {"tick", pending.at}};
        });
        shots_.push_back(pending.shot);
    }
    std::erase_if(pendingShots_, [this](const PendingShot& pending) { return pending.at <= tick_; });
}

void Battle::updateShots() {
    for (auto& shot : shots_) {
        if (shot.boomerang) {
            shot.x += (shot.returning ? -boomerangSpeed : boomerangSpeed) * stepSeconds;
            for (auto& z : zombies_) {
                if (z.hp <= 0 || z.row != shot.row || std::abs(z.x - shot.x) > 0.35) {
                    continue;
                }
                if (std::ranges::find(shot.struck, z.id) != shot.struck.end()) {
                    continue;
                }
                damageZombie(z, shot.damage, "boomerang");
                shot.struck.push_back(z.id);
            }
            if (bossWithin(shot.row, shot.x - 0.35, shot.x + 0.35) &&
                std::ranges::find(shot.struck, boss_.id) == shot.struck.end()) {
                damageBoss(shot.damage, "boomerang");
                shot.struck.push_back(boss_.id);
            }
            if (!shot.returning && shot.x >= columns + 0.5) {
                shot.returning = true;
                shot.struck.clear();
            } else if (shot.returning && shot.x <= shot.startX) {
                shot.damage = 0;
            }
            continue;
        }
        if (shot.lob) {
            if (tick_ < shot.landingAt) {
                continue;
            }
            Zombie* target = nullptr;
            for (auto& z : zombies_) {
                if (z.hp > 0 && z.row == shot.row && z.id == shot.targetId) {
                    target = &z;
                    break;
                }
            }
            if (!target) {
                for (auto& z : zombies_) {
                    if (z.hp > 0 && z.row == shot.row && std::abs(z.x - shot.x) <= lobSplashRadius &&
                        (!target || z.x < target->x)) {
                        target = &z;
                    }
                }
            }
            // An umbrella leaf holds an enemy lobbed shot up before it lands. A
            // friendly cabbage is not an attack on the player's own lawn.
            const int landingColumn = std::clamp(static_cast<int>(std::floor(shot.x - 0.001)), 0, columns - 1);
            const bool blocked = !shot.friendly && std::ranges::any_of(plants_, [&](const Plant& plant) {
                return plant.hp > 0 && plant.row == shot.row && plant.col == landingColumn &&
                       cards_[plant.card].blocksLob;
            });
            int hit = -1;
            if (blocked) {
                emit("lob_blocked", [&] {
                    return nlohmann::json{{"row", shot.row}, {"col", landingColumn}};
                });
            } else if (target) {
                damageZombie(*target, shot.damage, "lob");
                hit = target->id;
            } else if (bossWithin(shot.row, shot.x - lobSplashRadius, shot.x + lobSplashRadius)) {
                damageBoss(shot.damage, "lob");
                hit = boss_.id;
            }
            emit("lob_landed", [&] {
                return nlohmann::json{{"row", shot.row}, {"x", shot.x}, {"hit", hit}};
            });
            shot.damage = 0;
            continue;
        }
        const double next = shot.x + shotSpeed * stepSeconds;
        if (!shot.fire) {
            // Torchwood-style support plants ignite peas that fly over them.
            for (const auto& plant : plants_) {
                if (plant.hp <= 0 || plant.row != shot.row || plant.landingAt > tick_ ||
                    cards_[plant.card].fireMultiplier <= 1.0) {
                    continue;
                }
                const double center = plant.col + 0.5;
                if (shot.x < center && next >= center - 0.1) {
                    shot.fire = true;
                    shot.damage *= cards_[plant.card].fireMultiplier;
                    emit("pea_ignited", [&] { return nlohmann::json{{"row", shot.row}, {"col", plant.col}}; });
                    break;
                }
            }
        }
        // One tick, one segment, one contact: every candidate is placed on that
        // segment and the earliest along the direction wins. Candidacy is geometric,
        // so a Zomboss does not outrank a zombie standing in front of it.
        const double low = std::min(shot.x, next);
        const double high = std::max(shot.x, next);
        Zombie* closest = nullptr;
        std::vector<detail::Contact> contacts;
        std::vector<Zombie*> contactZombies;
        // Orientation: the segment always runs from smaller to larger along the
        // direction of travel, so one interval test serves both directions.
        const double from = shot.dir >= 0 ? shot.x : -shot.x;
        const double to = shot.dir >= 0 ? next : -next;
        const auto lowEdge = [&](double centre) { return shot.dir >= 0 ? centre - 0.5 : -(centre + 0.5); };
        const auto highEdge = [&](double centre) { return shot.dir >= 0 ? centre + 0.5 : -(centre - 0.5); };
        const auto entry = [&](double centre) {
            return detail::segmentEntry(from, to, lowEdge(centre), highEdge(centre));
        };
        for (auto& z : zombies_) {
            if (z.hp <= 0 || z.row != shot.row ||
                std::find(shot.struck.begin(), shot.struck.end(), z.id) != shot.struck.end()) {
                continue;
            }
            // A body the pea already overlaps is touched at 0, not skipped because
            // its near edge sits behind the muzzle.
            const auto at = entry(z.x);
            if (!at) {
                continue;
            }
            contacts.push_back({z.id, false, from + *at * (to - from)});
            contactZombies.push_back(&z);
        }
        // The Zomboss occupies [x-0.5, x+0.5] and competes on the same parameter.
        if (boss_.active && !boss_.defeated && boss_.row == shot.row) {
            if (const auto at = entry(boss_.x)) {
                contacts.push_back({boss_.id, true, from + *at * (to - from)});
            }
        }
        const auto hit = detail::firstContact(contacts);
        if (hit && hit->boss) {
            damageBoss(shot.damage, shot.plantfood ? "plantfood_pea" : "pea");
            shot.damage = 0;
            shot.x = next;
            continue;
        }
        if (hit) {
            for (auto* zombie : contactZombies) {
                if (zombie->id == hit->id) {
                    closest = zombie;
                    break;
                }
            }
        }
        if (closest) {
            damageZombie(*closest, shot.damage, shot.plantfood ? "plantfood_pea" : "pea");
            if (shot.slow < 1.0) {
                closest->slowFactor = shot.slow;
                closest->slowUntil = tick_ + 10 * ticksPerSecond;
                emit("zombie_slowed", [&] {
                    return nlohmann::json{{"id", closest->id}, {"type", closest->type},
                                          {"factor", shot.slow}, {"until", closest->slowUntil}};
                });
            }
            if (shot.pierce) {
                shot.struck.push_back(closest->id);
            } else {
                shot.damage = 0;
            }
        }
        shot.x = next;
    }
    std::erase_if(shots_, [](const Shot& shot) {
        return shot.damage <= 0 || shot.x > columns + 3 || (shot.dir < 0 && shot.x < -1);
    });
}

void Battle::updateBoss() {
    if (!boss_.active || boss_.defeated || !bossDefinition_) {
        return;
    }
    const auto& stage = bossDefinition_->stages[boss_.stage];
    if (tick_ < boss_.nextActionAt) {
        return;
    }
    boss_.nextActionAt = tick_ + std::max(1, ticks(stage.idleMin + sample(0.0, stage.idleMax - stage.idleMin)));
    if (stage.summons.empty()) {
        return;
    }
    double total = 0;
    for (const auto& summon : stage.summons) {
        total += std::max(0.0, summon.weight);
    }
    double pick = sample(0.0, total > 0 ? total : 1.0);
    const BossSummon* chosen = &stage.summons.back();
    for (const auto& summon : stage.summons) {
        pick -= std::max(0.0, summon.weight);
        if (pick <= 0) {
            chosen = &summon;
            break;
        }
    }
    summonBossZombies(*chosen);
}

void Battle::summonBossZombies(const BossSummon& summon) {
    const int count = std::clamp(summon.minCount + static_cast<int>(random_() % std::max(1, summon.maxCount - summon.minCount + 1)),
                                 summon.minCount, summon.maxCount);
    double total = 0;
    for (const auto weight : summon.zombieWeights) {
        total += std::max(0.0, weight);
    }
    // The original action drops its zombies after a spawn delay, so they queue
    // up here and land on the frame the boss actually spawns them.
    const int arrival = tick_ + std::max(0, ticks(summon.spawnDelay));
    for (int index = 0; index < count; ++index) {
        const auto& shipped = summon.zombies[random_() % summon.zombies.size()];
        double pick = sample(0.0, total > 0 ? total : 1.0);
        const std::string* picked = &shipped;
        if (summon.zombieWeights.size() == summon.zombies.size()) {
            for (std::size_t i = 0; i < summon.zombies.size(); ++i) {
                pick -= std::max(0.0, summon.zombieWeights[i]);
                if (pick <= 0) {
                    picked = &summon.zombies[i];
                    break;
                }
            }
        }
        const auto alias = bossZombieAlias_.find(*picked);
        if (alias == bossZombieAlias_.end()) {
            continue;
        }
        const auto found = bossTemplates_.find(alias->second);
        if (found == bossTemplates_.end()) {
            continue;
        }
        const int column = summon.columnStart +
                           static_cast<int>(random_() % static_cast<unsigned>(std::max(1, summon.columnEnd - summon.columnStart + 1)));
        const int row = static_cast<int>(random_() % rows);
        pendingSummons_.push_back({arrival, alias->second, row, column + 0.5});
    }
    emit("boss_summoned", [&] {
        return nlohmann::json{{"stage", boss_.stage}, {"count", count}, {"arrival", arrival},
                              {"fall_time", summon.fallTime}};
    });
}

void Battle::flushPendingSummons() {
    for (auto& pending : pendingSummons_) {
        if (pending.at > tick_) {
            continue;
        }
        const auto found = bossTemplates_.find(pending.type);
        if (found == bossTemplates_.end()) {
            continue;
        }
        auto spawned = found->second;
        spawned.row = pending.row;
        spawned.x = pending.x;
        spawned.id = nextZombieId_++;
        spawned.wave = 0;
        zombies_.push_back(std::move(spawned));
    }
    std::erase_if(pendingSummons_, [&](const PendingSummon& pending) { return pending.at <= tick_; });
}

std::string Battle::resolveZombieType(const Catalog& catalog, const std::string& shipped,
                                      const std::string& levelId) {
    std::string lowered;
    lowered.reserve(shipped.size());
    for (const char letter : shipped) {
        lowered.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(letter))));
    }
    std::string best;
    for (const auto& [id, definition] : catalog.zombies) {
        if (id != "basic" && lowered.find(id) != std::string::npos && id.size() > best.size()) {
            best = id;
        }
    }
    if (!best.empty()) {
        return best;
    }
    const auto world = levelId.find('_');
    if (world != std::string::npos) {
        const auto candidate = levelId.substr(0, world);
        if (catalog.zombies.contains(candidate)) {
            return candidate;
        }
    }
    return "basic";
}

bool Battle::bossWithin(int row, double low, double high, double rowSlack) const {
    return boss_.active && !boss_.defeated && std::abs(boss_.row - row) <= rowSlack && boss_.x + 0.5 >= low && boss_.x - 0.5 <= high;
}

void Battle::damageBoss(double amount, const char* source) {
    if (!boss_.active || boss_.defeated || amount <= 0) {
        return;
    }
    boss_.hp -= amount;
    emit("boss_damaged", [&] {
        return nlohmann::json{{"id", boss_.id}, {"kind", "boss"}, {"source", source}, {"amount", amount},
                              {"hp", boss_.hp}, {"stage", boss_.stage}};
    });
    while (boss_.hp <= 0 && bossDefinition_ && boss_.stage + 1 < bossDefinition_->stages.size()) {
        ++boss_.stage;
        boss_.hp = bossDefinition_->stages[boss_.stage].hitPoints;
        boss_.nextActionAt = tick_ + ticks(bossDefinition_->stages[boss_.stage].idleMin +
                                           bossDefinition_->stages[boss_.stage].stunTime);
        emit("boss_stage", [&] {
            return nlohmann::json{{"stage", boss_.stage}, {"hp", boss_.hp},
                                  {"anim_rate", bossDefinition_->stages[boss_.stage].animRate}};
        });
    }
    if (boss_.hp <= 0) {
        boss_.hp = 0;
        boss_.defeated = true;
        boss_.active = false;
        emit("boss_defeated", [&] { return nlohmann::json{{"stages", boss_.stage + 1}}; });
    }
}

void Battle::updateZombies() {
    for (auto& z : zombies_) {
        if (z.hp <= 0) {
            continue;
        }
        if (z.slowUntil > 0 && tick_ >= z.slowUntil) {
            z.slowUntil = 0;
            z.slowFactor = 1.0;
        }
        const double pace = z.slowUntil > tick_ ? z.slowFactor : 1.0;
        const double next = z.x - z.speed * pace * stepSeconds;
        const auto blocker = std::ranges::find_if(plants_, [&](const Plant& p) {
            if (cards_[p.card].kind == PlantKind::spike) {
                return false;  // Spikeweed stays underfoot; zombies walk over it.
            }
            const double center = p.col + 0.5;
            return p.hp > 0 && p.landingAt <= tick_ && p.row == z.row && z.x >= center - 0.2 && next <= center + 0.44;
        });
        if (blocker != plants_.end()) {
            const auto damage = z.eat * stepSeconds;
            const auto absorbed = std::min(blocker->armor, damage);
            blocker->armor -= absorbed;
            blocker->hp -= damage - absorbed;
            emit("plant_damaged", [&] {
                return nlohmann::json{{"id", z.id}, {"row", blocker->row}, {"col", blocker->col},
                                      {"damage", damage}, {"hp", std::max(0.0, blocker->hp)}, {"armor", blocker->armor}};
            });
            continue;
        }
        z.x = next;
        if (z.x > 0) {
            continue;
        }
        auto& mower = mowers_[z.row];
        if (mower.state == Mower::spent) {
            finish(Phase::lost);
            return;
        }
        if (mower.state == Mower::ready) {
            emit("mower_started", [&] { return nlohmann::json{{"row", z.row}}; });
        }
        mower.state = Mower::rolling;
    }
}

void Battle::updateMinecarts() {
    constexpr double railSpeed = 2.5;  // Rows per second.
    for (auto& cart : minecarts_) {
        if (cart.rolling) {
            cart.y += static_cast<double>(cart.dir) * railSpeed * stepSeconds;
            const int covered = std::clamp(static_cast<int>(std::floor(cart.y + 0.5)), 0, rows - 1);
            cart.row = covered;
            for (auto& zombie : zombies_) {
                if (zombie.hp > 0 && zombie.row == covered && std::abs(zombie.x - cart.x) <= 0.5) {
                    damageZombie(zombie, zombie.hp, "minecart");
                }
            }
            if (cart.dir > 0 && cart.y >= static_cast<double>(cart.railEnd)) {
                cart.y = cart.railEnd;
                cart.dir = -1;
            } else if (cart.dir < 0 && cart.y <= static_cast<double>(cart.railStart)) {
                cart.y = cart.railStart;
                cart.row = cart.railStart;
                cart.dir = 1;
                cart.rolling = false;
                cart.readyAt = tick_ + ticks(5.0);
            }
            continue;
        }
        if (tick_ < cart.readyAt) {
            continue;
        }
        for (const auto& zombie : zombies_) {
            if (zombie.hp <= 0 || zombie.row < cart.railStart || zombie.row > cart.railEnd) {
                continue;
            }
            if (std::abs(zombie.x - cart.x) <= 0.75) {
                cart.rolling = true;
                cart.dir = 1;
                emit("minecart_launched", [&] { return nlohmann::json{{"row", cart.row}, {"col", cart.col}}; });
                break;
            }
        }
    }
}

void Battle::updateMowers() {    for (int row = 0; row < rows; ++row) {
        auto& mower = mowers_[row];
        if (mower.state != Mower::rolling) {
            continue;
        }
        mower.x += mowerSpeed * stepSeconds;
        for (auto& z : zombies_) {
            if (z.hp > 0 && z.row == row && z.x <= mower.x + 0.3) {
                damageZombie(z, z.hp, "mower");
            }
        }
        if (mower.x >= columns + 3) {
            mower.state = Mower::spent;
        }
    }
}

}
