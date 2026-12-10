#include "progress.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <system_error>

#ifdef _WIN32
#include <thread>
#endif

#include "engine/entity.hpp"
#include "engine/plant_levels.hpp"
#include "engine/world.hpp"

namespace pvz {
namespace {

void ensureOpeningWorldKey(Progress& progress) {
  // Egypt requires one key, but ordinary key drops start after Egypt 3.
  // The opening win guarantees access for both new players and existing saves.
  const auto* opening = progress.find("frontyard_1");
  if (opening && opening->cleared) progress.keys = std::max(1, progress.keys);
}

[[noreturn]] void fail(const std::string& origin, const std::string& what) {
  throw std::runtime_error("progress " + origin + ": " + what);
}

std::string readFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    throw std::runtime_error("cannot open " + path.string());
  }
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

double numberOr(const Json& json, const char* key, double fallback) {
  const auto it = json.find(key);
  if (it == json.end() || !it->is_number()) {
    return fallback;
  }
  return it->get<double>();
}

int intOr(const Json& json, const char* key, int fallback) {
  const auto it = json.find(key);
  if (it == json.end() || !it->is_number()) {
    return fallback;
  }
  return static_cast<int>(it->get<double>());
}

std::string stringOr(const Json& json, const char* key) {
  const auto it = json.find(key);
  if (it == json.end() || !it->is_string()) {
    return {};
  }
  return it->get<std::string>();
}

}  // namespace

StarKind starKindOf(const std::string& text) {
  if (text == "mode_reserve") return StarKind::mode_reserve;
  if (text == "mode_frost") return StarKind::mode_frost;
  if (text == "beat") {
    return StarKind::beat;
  }
  if (text == "mowers") {
    return StarKind::mowers;
  }
  if (text == "kill") {
    return StarKind::kill;
  }
  if (text == "sun_used") {
    return StarKind::sun_used;
  }
  if (text == "sun_produced") {
    return StarKind::sun_produced;
  }
  if (text == "plants_lost") {
    return StarKind::plants_lost;
  }
  if (text == "time") {
    return StarKind::time_limit;
  }
  return StarKind::unknown;
}

bool starKindIsMeasured(StarKind kind) {
  switch (kind) {
    case StarKind::beat:
    case StarKind::mowers:
    case StarKind::kill:
    case StarKind::mode_reserve:
    case StarKind::mode_frost:
      return true;
    case StarKind::sun_used:
    case StarKind::sun_produced:
    case StarKind::plants_lost:
    case StarKind::time_limit:
    case StarKind::unknown:
      break;
  }
  return false;
}

const char* starKindName(StarKind kind) {
  switch (kind) {
    case StarKind::beat:
      return "beat";
    case StarKind::mowers:
      return "mowers";
    case StarKind::kill:
      return "kill";
    case StarKind::mode_reserve:
      return "mode_reserve";
    case StarKind::mode_frost:
      return "mode_frost";
    case StarKind::sun_used:
      return "sun_used";
    case StarKind::sun_produced:
      return "sun_produced";
    case StarKind::plants_lost:
      return "plants_lost";
    case StarKind::time_limit:
      return "time";
    case StarKind::unknown:
      break;
  }
  return "unknown";
}

const std::vector<StarGoal>* StarTable::find(const std::string& levelId) const {
  const auto it = levels.find(levelId);
  return it == levels.end() ? nullptr : &it->second;
}

StarTable parseStarTable(const std::string& text, const std::string& origin) {
  Json json;
  try {
    json = Json::parse(text);
  } catch (const std::exception& error) {
    fail(origin, std::string("not json: ") + error.what());
  }
  if (!json.is_object()) {
    fail(origin, "top level must be an object of level id -> goals");
  }
  StarTable table;
  for (const auto& [levelId, goals] : json.items()) {
    if (!goals.is_array()) {
      fail(origin, "level \"" + levelId + "\" must map to an array of goals");
    }
    std::vector<StarGoal> parsed;
    parsed.reserve(goals.size());
    for (const auto& raw : goals) {
      if (!raw.is_object()) {
        fail(origin, "level \"" + levelId + "\" has a non-object goal");
      }
      StarGoal goal;
      goal.typeText = stringOr(raw, "type");
      if (goal.typeText.empty()) {
        fail(origin, "level \"" + levelId + "\" has a goal without \"type\"");
      }
      goal.kind = starKindOf(goal.typeText);
      if (goal.kind == StarKind::unknown) {
        ++table.unknownKinds;
      }
      goal.value = numberOr(raw, "value", 0.0);
      goal.hasCount = raw.find("count") != raw.end() && raw["count"].is_number();
      goal.count = goal.hasCount ? intOr(raw, "count", 0) : static_cast<int>(goal.value);
      goal.max = numberOr(raw, "max", 0.0);
      goal.target = numberOr(raw, "target", 0.0);
      goal.seconds = numberOr(raw, "seconds", 0.0);
      goal.text = stringOr(raw, "text_zh");
      ++table.byKind[goal.typeText];
      parsed.push_back(std::move(goal));
    }
    table.goals += parsed.size();
    table.levels.emplace(levelId, std::move(parsed));
  }
  if (table.levels.empty()) {
    fail(origin, "no levels in star table");
  }
  return table;
}

StarTable loadStarTable(const std::filesystem::path& path) {
  return parseStarTable(readFile(path), path.string());
}

bool LevelRecord::operator==(const LevelRecord& other) const {
  return cleared == other.cleared && stars == other.stars && attempts == other.attempts &&
         bestTick == other.bestTick && goals == other.goals;
}

int Progress::totalStars() const {
  int sum = 0;
  for (const auto& entry : levels) {
    sum += entry.second.stars;
  }
  return sum;
}

int Progress::clearedLevels() const {
  int sum = 0;
  for (const auto& entry : levels) {
    if (entry.second.cleared) {
      ++sum;
    }
  }
  return sum;
}

const LevelRecord* Progress::find(const std::string& levelId) const {
  const auto it = levels.find(levelId);
  return it == levels.end() ? nullptr : &it->second;
}

BattleOutcome outcomeOf(const engine::World& world) {
  BattleOutcome outcome;
  outcome.won = world.status() == "won";
  outcome.tick = world.tick();
  outcome.sun = static_cast<int>(world.sun());
  outcome.sunSpent = static_cast<int>(world.sunSpent());
  outcome.mowersLeft = world.mowersLeft();
  outcome.zombiesKilled = static_cast<int>(world.killedZombies());
  outcome.plantsLost = world.plantsLost();
  if (outcome.won) {
    outcome.milestones.winningDamageKills = outcome.zombiesKilled;
    outcome.milestones.victoryWithMowersReady =
        outcome.zombiesKilled > 0 && outcome.mowersLeft == world.rows();
  }
  std::set<engine::EntityId> plantedTallNuts;
  std::set<engine::EntityId> fedTallNuts;
  std::set<engine::EntityId> fedPlants;
  for (const auto& event : world.events()) {
    const auto& kind = event.at("type").get_ref<const std::string&>();
    const auto& details = event.at("details");
    if (kind == "sun_collected") ++outcome.milestones.sunPickups;
    if (kind == "plant_blast" && details.at("type") == "potatomine" && details.value("defeats", 0) > 0)
      outcome.milestones.potatoMineDefeat = true;
    if (kind == "zombie_died") {
      const auto& type = details.at("type");
      if (type == "treasureyeti") outcome.milestones.defeatedYeti = true;
      if (type == "eighties_gargantuar") outcome.milestones.defeatedMetalGargantuar = true;
    }
    if (kind != "planted" && kind != "plant_fed") continue;
    const auto& type = details.at("type").get_ref<const std::string&>();
    const auto id = details.at("id").get<engine::EntityId>();
    if (kind == "planted") {
      if (type == "snapdragon") ++outcome.milestones.snapdragons;
      if (type == "thymewarp") ++outcome.milestones.thymeWarps;
      if (type == "tallnut") plantedTallNuts.insert(id);
      if (type == "wallnut" && details.contains("cart")) outcome.milestones.wallNutOnCart = true;
    } else {
      fedPlants.insert(id);
      if (plantedTallNuts.contains(id)) fedTallNuts.insert(id);
    }
  }
  outcome.milestones.fedTallNuts = static_cast<int>(fedTallNuts.size());
  outcome.milestones.distinctFedPlants = static_cast<int>(fedPlants.size());
  return outcome;
}

StarOutcome evaluateStars(const std::vector<StarGoal>& goals, const BattleOutcome& outcome) {
  StarOutcome result;
  result.passed.reserve(goals.size());
  for (const auto& goal : goals) {
    bool passed = false;
    switch (goal.kind) {
      case StarKind::beat:
        passed = outcome.won;
        break;
      case StarKind::mowers:
        passed = outcome.mowersLeft >= static_cast<int>(goal.value);
        break;
      case StarKind::kill:
        passed = outcome.zombiesKilled >= goal.count;
        break;
      case StarKind::mode_reserve:
        passed = outcome.won && outcome.mode && outcome.mode->remaining >= goal.count;
        break;
      case StarKind::mode_frost:
        passed = outcome.won && outcome.mode && outcome.mode->frostedCells >= goal.count;
        break;
      case StarKind::sun_used:
      case StarKind::sun_produced:
      case StarKind::plants_lost:
      case StarKind::time_limit:
        // The engine keeps no sun-spend / sun-production / plant-loss /
        // wall-clock counters yet, so these goals cannot be judged. Reporting
        // them as failed (with `starKindIsMeasured == false`) is honest: the UI
        // shows them as 未统计 instead of unmet, and nothing silently passes.
        //
        // S6 note: `BattleOutcome` now carries `sunSpent` and `plantsLost`, but
        // flipping these two kinds on would change the star total of 67 levels
        // without a decision from the design owner, so they stay unmeasured here
        // and are reported as such in docs/reviews/2026-11-21-s6-progress.md.
        passed = false;
        break;
      case StarKind::unknown:
        passed = false;
        break;
    }
    result.passed.push_back(passed);
    if (passed) {
      ++result.stars;
    }
  }
  return result;
}

StarOutcome evaluateStars(const std::vector<StarGoal>& goals, const engine::World& world) {
  // One definition of the rules: the world is only a source of the recorded numbers.
  return evaluateStars(goals, outcomeOf(world));
}

bool AudioSettings::operator==(const AudioSettings& other) const {
  return master == other.master && music == other.music && sfx == other.sfx &&
         muted == other.muted;
}

bool AudioSettings::isDefault() const { return *this == AudioSettings{}; }

bool RewardLogEntry::operator==(const RewardLogEntry& other) const {
  return kind == other.kind && id == other.id && amount == other.amount;
}

void sortUniqueRewardLog(std::vector<RewardLogEntry>& log) {
  // Order is (kind, id, amount), the same order `progressToJson` writes them in, so a loaded save
  // and a freshly landed one serialize to the same bytes.
  std::sort(log.begin(), log.end(), [](const RewardLogEntry& a, const RewardLogEntry& b) {
    if (a.kind != b.kind) return a.kind < b.kind;
    if (a.id != b.id) return a.id < b.id;
    return a.amount < b.amount;
  });
  log.erase(std::unique(log.begin(), log.end()), log.end());
}

AudioSettings clampAudioSettings(AudioSettings settings) {
  const auto clamp = [](int value) { return std::clamp(value, 0, 100); };
  settings.master = clamp(settings.master);
  settings.music = clamp(settings.music);
  settings.sfx = clamp(settings.sfx);
  return settings;
}

Json audioSettingsJson(const AudioSettings& settings) {
  const AudioSettings clean = clampAudioSettings(settings);
  Json json = Json::object();
  json["master"] = clean.master;
  json["music"] = clean.music;
  json["sfx"] = clean.sfx;
  json["muted"] = clean.muted;
  return json;
}

AudioSettings readAudioSettings(const Json& json) {
  // One member at a time: a save that only remembers `master` keeps its other two defaults rather
  // than failing as a whole, which is what lets an older file stay readable.
  AudioSettings settings;
  if (!json.is_object()) return settings;
  settings.master = intOr(json, "master", settings.master);
  settings.music = intOr(json, "music", settings.music);
  settings.sfx = intOr(json, "sfx", settings.sfx);
  if (const auto muted = json.find("muted"); muted != json.end() && muted->is_boolean()) {
    settings.muted = muted->get<bool>();
  }
  return clampAudioSettings(settings);
}

BattlePreferences normalizeBattlePreferences(BattlePreferences preferences) {
  if (preferences.frameRate != 30 && preferences.frameRate != 60 && preferences.frameRate != 120)
    preferences.frameRate = 60;
  if (preferences.speedPercent != 100 && preferences.speedPercent != 150 &&
      preferences.speedPercent != 200 && preferences.speedPercent != 300)
    preferences.speedPercent = 100;
  return preferences;
}

Json battlePreferencesJson(BattlePreferences preferences) {
  preferences = normalizeBattlePreferences(preferences);
  return Json{{"frameRate", preferences.frameRate}, {"speedPercent", preferences.speedPercent}};
}

bool validCalendarDay(const std::string& day) {
  if (day.size() != 10 || day[4] != '-' || day[7] != '-') return false;
  for (std::size_t i = 0; i < day.size(); ++i) {
    if (i != 4 && i != 7 && (day[i] < '0' || day[i] > '9')) return false;
  }
  const auto y = std::stoi(day.substr(0, 4));
  const auto m = std::stoi(day.substr(5, 2));
  const auto d = std::stoi(day.substr(8, 2));
  return y > 0 && std::chrono::year_month_day{std::chrono::year(y), std::chrono::month(m),
                                             std::chrono::day(d)}.ok();
}

std::string localToday() {
    if (const char* forced = std::getenv("PVZ_LOCAL_DATE")) {
        const std::string value(forced);
        if (!value.empty()) return validCalendarDay(value) ? value : std::string{};
    }
    const std::time_t now = std::time(nullptr);
    if (now <= 0) return {};
    std::tm local{};
#if defined(_WIN32)
    if (localtime_s(&local, &now) != 0) return {};
#else
    if (localtime_r(&now, &local) == nullptr) return {};
#endif
    char buffer[16] = {};
    if (std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &local) == 0) return {};
    return std::string(buffer);
}

Progress parseProgress(const Json& json, const std::string& origin) {
  if (!json.is_object()) {
    fail(origin, "top level must be an object");
  }
  Progress progress;
  progress.version = intOr(json, "version", 1);
  progress.updated = static_cast<std::int64_t>(numberOr(json, "updated", 0.0));
  progress.keys = intOr(json, "keys", 0);
  progress.coins = intOr(json, "coins", 0);
  if (const auto battle = json.find("battlePreferences"); battle != json.end() && battle->is_object()) {
    const auto readChoice = [&](const char* key) {
      const double value = numberOr(*battle, key, 0);
      return value >= 0 && value <= 300 && std::floor(value) == value ? static_cast<int>(value) : 0;
    };
    progress.battle = normalizeBattlePreferences({readChoice("frameRate"), readChoice("speedPercent")});
  }
  if (const auto daily = json.find("daily"); daily != json.end() && daily->is_object()) {
    for (const auto& [day, entry] : daily->items()) {
      if (!validCalendarDay(day) || !entry.is_object()) continue;
      auto& record = progress.daily[day];
      const auto gardenPlanted = entry.find("gardenPlanted");
      record.gardenPlanted = gardenPlanted != entry.end() && *gardenPlanted == true;
      const auto supply = entry.find("supplyCollected");
      record.supplyCollected = supply != entry.end() && *supply == true;
      record.seedPacketsEarned = static_cast<int>(std::clamp(
          numberOr(entry, "seedPacketsEarned", 0), 0.0, 1000000.0));
      if (const auto wins = entry.find("adventureWins"); wins != entry.end() && wins->is_number()) {
        record.adventureWins = static_cast<int>(std::clamp(wins->get<double>(), 0.0, 5.0));
      }
      const auto readIds = [&](const char* key, std::set<std::string>& ids) {
        const auto values = entry.find(key);
        if (values == entry.end() || !values->is_array()) return;
        for (const Json& value : *values) {
          if (!value.is_string()) continue;
          const auto& id = value.get_ref<const std::string&>();
          if (!id.empty() && id.size() <= 128) ids.insert(id);
        }
      };
      readIds("trialWins", record.trialWins);
      readIds("claims", record.claims);
    }
  }
  if (const auto garden = json.find("zenGarden"); garden != json.end() && garden->is_object()) {
    progress.gardenHarvests = static_cast<int>(std::clamp(numberOr(*garden, "harvests", 0), 0.0, 1000000.0));
    if (const auto pots = garden->find("pots"); pots != garden->end() && pots->is_array()) {
      for (const auto& pot : *pots) {
        if (!pot.is_object()) continue;
        const double slot = numberOr(pot, "slot", -1);
        const auto plant = pot.find("plant");
        if (slot < 0 || slot >= 12 || std::floor(slot) != slot || plant == pot.end() ||
            !plant->is_string() || plant->get_ref<const std::string&>().empty()) continue;
        const auto harvestable = pot.find("harvestable");
        const auto ready = static_cast<std::int64_t>(
            std::clamp(numberOr(pot, "readyAt", 0), 0.0, 253402300799.0));
        progress.garden[static_cast<int>(slot)] = GardenPlanting{
            plant->get<std::string>(), ready, harvestable != pot.end() && *harvestable == true, pot.contains("watered") && pot["watered"] == true,
            pot.contains("fertilized") && pot["fertilized"] == true,
            pot.contains("pollinated") && pot["pollinated"] == true};
      }
    }
  }
  if (const auto packets = json.find("seedPackets"); packets != json.end() && packets->is_object()) {
    for (const auto& [plant, amount] : packets->items()) {
      if (!plant.empty() && amount.is_number_integer() && amount.get<double>() > 0)
        progress.seedPackets[plant] = static_cast<int>(std::min(1000000.0, amount.get<double>()));
    }
  }
  progress.seedPacketsReceived = static_cast<int>(
      std::clamp(numberOr(json, "seedPacketsReceived", 0), 0.0, 1000000.0));
  if (const auto milestones = json.find("bestBattle");
      milestones != json.end() && milestones->is_object()) {
    const auto count = [&](const char* key, double target) {
      return static_cast<int>(std::clamp(numberOr(*milestones, key, 0.0), 0.0, target));
    };
    progress.bestBattle.snapdragons = count("snapdragons", 10);
    progress.bestBattle.thymeWarps = count("thymeWarps", 3);
    progress.bestBattle.fedTallNuts = count("fedTallNuts", 5);
    progress.bestBattle.sunPickups = count("sunPickups", 10);
    progress.bestBattle.distinctFedPlants = count("distinctFedPlants", 3);
    progress.bestBattle.winningDamageKills = count("winningDamageKills", 20);
    const auto accomplished = [&](const char* key) {
      const auto flag = milestones->find(key);
      return flag != milestones->end() && *flag == true;
    };
    progress.bestBattle.wallNutOnCart = accomplished("wallNutOnCart");
    progress.bestBattle.potatoMineDefeat = accomplished("potatoMineDefeat");
    progress.bestBattle.defeatedYeti = accomplished("defeatedYeti");
    progress.bestBattle.defeatedMetalGargantuar = accomplished("defeatedMetalGargantuar");
    progress.bestBattle.victoryWithMowersReady = accomplished("victoryWithMowersReady");
  }
  progress.gems = intOr(json, "gems", 0);
  if (const auto boosts = json.find("gardenBoosts"); boosts != json.end() && boosts->is_object()) {
    for (const auto& [id, value] : boosts->items()) {
      const int count = std::clamp(intOr(*boosts, id.c_str(), 0), 0, 20);
      if (!id.empty() && count > 0) progress.gardenBoosts[id] = count;
    }
  }
  progress.mints = std::max(0, intOr(json, "mints", 0));
  progress.sprouts = std::max(0, intOr(json, "sprouts", 0));
  if (const auto items = json.find("battleItems"); items != json.end() && items->is_object()) {
    for (const auto& [id, amount] : items->items()) {
      if (id != "ice_charge" && id != "gust_charge" && id != "shock_charge") continue;
      const int count = std::clamp(intOr(*items, id.c_str(), 0), 0, 999);
      if (count > 0) progress.battleItems[id] = count;
    }
  }

  progress.mowers = intOr(json, "mowers", 0);
  progress.xp = intOr(json, "xp", 0);
  progress.plantfoodSlots = intOr(json, "plantfoodSlots", 0);
  progress.plantfoodRefresh = json.value("plantfoodRefresh", false);
  if (const auto costumes = json.find("costumes");
      costumes != json.end() && costumes->is_array()) {
    for (const Json& entry : *costumes) {
      if (!entry.is_string()) continue;
      const std::string id = entry.get<std::string>();
      if (id.empty()) continue;
      progress.costumes.push_back(id);
    }
    std::sort(progress.costumes.begin(), progress.costumes.end());
    progress.costumes.erase(std::unique(progress.costumes.begin(), progress.costumes.end()),
                            progress.costumes.end());
  }
  if (const auto equipped = json.find("equippedCostumes"); equipped != json.end() && equipped->is_object()) {
    for (const auto& [plant, id] : equipped->items()) {
      if (plant.empty() || !id.is_string()) continue;
      const auto costume = id.get<std::string>();
      if (std::binary_search(progress.costumes.begin(), progress.costumes.end(), costume))
        progress.equippedCostumes.emplace(plant, costume);
    }
  }
  if (const auto settings = json.find("settings");
      settings != json.end() && settings->is_object()) {
    for (const auto& [name, value] : settings->items()) {
      if (name.empty()) continue;
      // Only scalar switches survive: a nested object in the settings block is not something
      // this client wrote, and copying it through would launder unknown data into the save.
      if (value.is_boolean() || value.is_number() || value.is_string()) {
        progress.settings.emplace(name, value);
      }
    }
  }
  if (const auto audio = json.find("audio"); audio != json.end()) {
    // A save from before the settings screen simply has no block; a present-but-wrong one (an
    // array, a string) is ignored the same way, because refusing to load the whole save would
    // cost the player every star over a volume preference.
    progress.audio = readAudioSettings(*audio);
  }
  if (const auto purchases = json.find("purchases");
      purchases != json.end() && purchases->is_array()) {
    for (const Json& entry : *purchases) {
      if (entry.is_string()) {
        progress.purchases.push_back(entry.get<std::string>());
      }
    }
    std::sort(progress.purchases.begin(), progress.purchases.end());
  }

  // lastLevel is a top-level field, not part of `seeds`. It used to sit inside the seeds
  // branch, so a save without a `seeds` key silently lost the continue pointer — and
  // saveProgress always writes `seeds`, which is why a round-trip test could not see it.
  if (const auto last = json.find("lastLevel"); last != json.end() && last->is_string()) {
    progress.lastLevel = last->get<std::string>();
  }

  if (const auto seeds = json.find("seeds"); seeds != json.end() && seeds->is_array()) {
    for (const Json& entry : *seeds) {
      if (!entry.is_string()) continue;
      const std::string id = entry.get<std::string>();
      if (id.empty()) continue;
      progress.seeds.push_back(id);
    }
    std::sort(progress.seeds.begin(), progress.seeds.end());
    progress.seeds.erase(std::unique(progress.seeds.begin(), progress.seeds.end()),
                         progress.seeds.end());
  }
  if (const auto trophies = json.find("trophies");
      trophies != json.end() && trophies->is_array()) {
    for (const Json& entry : *trophies) {
      if (!entry.is_string()) continue;
      const std::string id = entry.get<std::string>();
      if (id.empty()) continue;
      progress.trophies.push_back(id);
    }
    std::sort(progress.trophies.begin(), progress.trophies.end());
    progress.trophies.erase(std::unique(progress.trophies.begin(), progress.trophies.end()),
                            progress.trophies.end());
  }
  // `unlockedPlants` and `rewardLog` are the reward-landing fields. A save written before they
  // existed simply has no such key, and an entry of the wrong shape is skipped rather than
  // failing the whole save: an old save must stay readable.
  if (const auto plants = json.find("unlockedPlants");
      plants != json.end() && plants->is_array()) {
    for (const Json& entry : *plants) {
      if (!entry.is_string()) continue;
      const std::string id = entry.get<std::string>();
      if (id.empty()) continue;
      progress.unlockedPlants.push_back(id);
    }
    std::sort(progress.unlockedPlants.begin(), progress.unlockedPlants.end());
    progress.unlockedPlants.erase(
        std::unique(progress.unlockedPlants.begin(), progress.unlockedPlants.end()),
        progress.unlockedPlants.end());
  }
  // B1 (T90): the per-plant battle levels. A save written before the field existed has no such key,
  // and one entry of the wrong shape is skipped rather than failing the whole save - the same policy
  // the two landing fields above follow. An explicit 1 is kept: it is what the player asked for, and
  // keeping it is what makes load/save/load stable instead of silently dropping keys.
  if (const auto levels = json.find("plantLevels");
      levels != json.end() && levels->is_object()) {
    for (auto entry = levels->begin(); entry != levels->end(); ++entry) {
      if (!entry.value().is_number_integer() && !entry.value().is_number_unsigned()) continue;
      const int level = entry.value().get<int>();
      if (level < 1) continue;
      progress.plantLevels[entry.key()] = level;
    }
  }
  if (const auto log = json.find("rewardLog"); log != json.end() && log->is_array()) {
    for (const Json& entry : *log) {
      if (!entry.is_object()) continue;
      RewardLogEntry row;
      row.kind = entry.value("kind", std::string());
      row.id = entry.value("id", std::string());
      row.amount = intOr(entry, "amount", 0);
      if (row.kind.empty() && row.id.empty()) continue;
      progress.rewardLog.push_back(std::move(row));
    }
    sortUniqueRewardLog(progress.rewardLog);
  }
  const auto levels = json.find("levels");
  if (levels != json.end()) {
    if (!levels->is_object()) {
      fail(origin, "\"levels\" must be an object");
    }
    for (const auto& [levelId, raw] : levels->items()) {
      if (!raw.is_object()) {
        fail(origin, "level \"" + levelId + "\" must be an object");
      }
      LevelRecord record;
      record.cleared = raw.value("cleared", false);
      record.stars = intOr(raw, "stars", 0);
      record.attempts = intOr(raw, "attempts", 0);
      record.bestTick = static_cast<std::uint64_t>(numberOr(raw, "bestTick", 0.0));
      const auto goals = raw.find("goals");
      if (goals != raw.end() && goals->is_array()) {
        for (const auto& flag : *goals) {
          record.goals.push_back(flag.is_boolean() && flag.get<bool>());
        }
      }
      progress.levels.emplace(levelId, std::move(record));
    }
  }
  ensureOpeningWorldKey(progress);
  return progress;
}

Progress loadProgress(const std::filesystem::path& path) {
  std::error_code error;
  if (!std::filesystem::exists(path, error) || error) {
    return Progress{};
  }
  const auto text = readFile(path);
  if (text.find_first_not_of(" \t\r\n") == std::string::npos) {
    return Progress{};
  }
  Json json;
  try {
    json = Json::parse(text);
  } catch (const std::exception& failure) {
    fail(path.string(), std::string("not json: ") + failure.what());
  }
  return parseProgress(json, path.string());
}

Json progressToJson(const Progress& progress) {
  Json json = Json::object();
  json["version"] = progress.version;
  json["updated"] = progress.updated;
  json["keys"] = progress.keys;
  json["coins"] = progress.coins;
  const auto battle = normalizeBattlePreferences(progress.battle);
  if (battle.frameRate != 60 || battle.speedPercent != 100)
    json["battlePreferences"] = battlePreferencesJson(battle);
  for (const auto& [day, row] : progress.daily) {
    json["daily"][day] = Json{{"adventureWins", row.adventureWins},
                              {"trialWins", row.trialWins}, {"claims", row.claims}};
    if (row.gardenPlanted) json["daily"][day]["gardenPlanted"] = true;
    if (row.supplyCollected) json["daily"][day]["supplyCollected"] = true;
    if (row.seedPacketsEarned > 0) json["daily"][day]["seedPacketsEarned"] = row.seedPacketsEarned;
  }
  if (!progress.garden.empty() || progress.gardenHarvests != 0) {
    auto pots = Json::array();
    for (const auto& [slot, planting] : progress.garden) {
      Json row{{"slot", slot}, {"plant", planting.plant}, {"readyAt", planting.readyAt},
               {"harvestable", planting.harvestable}};
      if (planting.watered) row["watered"] = true;
      if (planting.fertilized) row["fertilized"] = true;
      if (planting.pollinated) row["pollinated"] = true;
      pots.push_back(std::move(row));
    }
    json["zenGarden"] = Json{{"pots", std::move(pots)}, {"harvests", progress.gardenHarvests}};
  }
  if (!progress.seedPackets.empty()) json["seedPackets"] = progress.seedPackets;
  if (progress.seedPacketsReceived > 0) json["seedPacketsReceived"] = progress.seedPacketsReceived;
  const auto& best = progress.bestBattle;
  if (best.snapdragons || best.thymeWarps || best.fedTallNuts || best.wallNutOnCart ||
      best.potatoMineDefeat || best.defeatedYeti || best.defeatedMetalGargantuar ||
      best.sunPickups || best.distinctFedPlants || best.winningDamageKills || best.victoryWithMowersReady) {
    json["bestBattle"] = Json{{"snapdragons", best.snapdragons}, {"thymeWarps", best.thymeWarps},
                                {"fedTallNuts", best.fedTallNuts}, {"wallNutOnCart", best.wallNutOnCart},
                                {"potatoMineDefeat", best.potatoMineDefeat},
                                {"defeatedYeti", best.defeatedYeti},
                                {"defeatedMetalGargantuar", best.defeatedMetalGargantuar}};
  }
  if (best.sunPickups) json["bestBattle"]["sunPickups"] = best.sunPickups;
  if (best.distinctFedPlants) json["bestBattle"]["distinctFedPlants"] = best.distinctFedPlants;
  if (best.winningDamageKills) json["bestBattle"]["winningDamageKills"] = best.winningDamageKills;
  if (best.victoryWithMowersReady) json["bestBattle"]["victoryWithMowersReady"] = true;
  // The five fields below are written only when they differ from the default. A player who has
  // never bought a shop row keeps a byte-identical save, which is what lets the existing
  // round-trip and snapshot tests keep comparing whole files.
  if (progress.gems != 0) {
    json["gems"] = progress.gems;
  }
  if (!progress.gardenBoosts.empty()) json["gardenBoosts"] = progress.gardenBoosts;
  if (progress.mints > 0) json["mints"] = progress.mints;
  if (progress.sprouts > 0) json["sprouts"] = progress.sprouts;
  if (!progress.battleItems.empty()) json["battleItems"] = progress.battleItems;
  if (!progress.equippedCostumes.empty()) json["equippedCostumes"] = progress.equippedCostumes;
  if (progress.mowers != 0) {
    json["mowers"] = progress.mowers;
  }
  if (progress.xp != 0) {
    json["xp"] = progress.xp;
  }
  if (progress.plantfoodSlots != 0) {
    json["plantfoodSlots"] = progress.plantfoodSlots;
  }
  if (progress.plantfoodRefresh) {
    json["plantfoodRefresh"] = true;
  }
  if (!progress.costumes.empty()) {
    Json costumes = Json::array();
    for (const std::string& id : progress.costumes) {
      costumes.push_back(id);
    }
    json["costumes"] = std::move(costumes);
  }
  if (!progress.settings.empty()) {
    Json settings = Json::object();
    for (const auto& [name, value] : progress.settings) {
      settings[name] = value;
    }
    json["settings"] = std::move(settings);
  }
  if (!progress.audio.isDefault()) {
    // Written only when the player changed something, for the same reason the counters above are:
    // a save that never touched the settings screen stays byte-identical, so the existing
    // whole-file comparisons keep working.
    json["audio"] = audioSettingsJson(progress.audio);
  }
  Json purchases = Json::array();
  for (const std::string& id : progress.purchases) {
    purchases.push_back(id);
  }
  json["purchases"] = std::move(purchases);

  Json seeds = Json::array();
  for (const std::string& id : progress.seeds) {
    seeds.push_back(id);
  }
  json["seeds"] = std::move(seeds);
  if (!progress.trophies.empty()) {
    Json trophies = Json::array();
    for (const std::string& id : progress.trophies) {
      trophies.push_back(id);
    }
    json["trophies"] = std::move(trophies);
  }
  // Both landing fields are written only when they hold something, which is what keeps a save
  // written before they existed byte-identical through a load/save round trip.
  if (!progress.unlockedPlants.empty()) {
    Json plants = Json::array();
    for (const std::string& id : progress.unlockedPlants) {
      plants.push_back(id);
    }
    json["unlockedPlants"] = std::move(plants);
  }
  // B1 (T90): written only when a plant actually fights above level 1, for the same reason the
  // counters above are conditional - a save that never raised one stays byte-identical. The map is
  // ordered, and a JSON object is emitted in key order, so the bytes do not depend on insertion.
  if (!progress.plantLevels.empty()) {
    Json levels = Json::object();
    for (const auto& [type, level] : progress.plantLevels) {
      levels[type] = level;
    }
    json["plantLevels"] = std::move(levels);
  }
  if (!progress.rewardLog.empty()) {
    Json log = Json::array();
    for (const RewardLogEntry& entry : progress.rewardLog) {
      log.push_back(Json{{"kind", entry.kind}, {"id", entry.id}, {"amount", entry.amount}});
    }
    json["rewardLog"] = std::move(log);
  }
  if (!progress.lastLevel.empty()) {
    json["lastLevel"] = progress.lastLevel;
  }
  Json levels = Json::object();
  for (const auto& [levelId, record] : progress.levels) {
    Json entry = Json::object();
    entry["cleared"] = record.cleared;
    entry["stars"] = record.stars;
    entry["attempts"] = record.attempts;
    entry["bestTick"] = record.bestTick;
    Json goals = Json::array();
    for (const bool hit : record.goals) {
      goals.push_back(hit);
    }
    entry["goals"] = std::move(goals);
    levels[levelId] = std::move(entry);
  }
  json["levels"] = std::move(levels);
  return json;
}

int lifetimeSeedPackets(const Progress& progress) {
  constexpr int cap = 1000000;
  const auto add = [](int total, int count) { return total + std::clamp(count, 0, cap - total); };
  int held = 0;
  for (const auto& [plant, count] : progress.seedPackets) {
    (void)plant;
    held = add(held, count);
  }
  int dated = 0;
  for (const auto& [day, record] : progress.daily) {
    (void)day;
    dated = add(dated, record.seedPacketsEarned);
  }
  return std::max({progress.seedPacketsReceived, held, dated});
}

bool ownsPlant(const Progress& progress, const std::string& plant) {
  return plant == "peashooter" || plant == "sunflower" ||
      std::find(progress.unlockedPlants.begin(), progress.unlockedPlants.end(), plant) != progress.unlockedPlants.end() ||
      std::find(progress.seeds.begin(), progress.seeds.end(), plant) != progress.seeds.end();
}

PlantUpgrade plantUpgrade(const Catalog& catalog, const Progress& progress, const std::string& plant) {
  PlantUpgrade quote;
  if (!catalog.plants.contains(plant)) return quote;
  quote.owned = ownsPlant(progress, plant);
  const auto packets = progress.seedPackets.find(plant);
  if (packets != progress.seedPackets.end()) quote.packetsHeld = packets->second;
  const auto* ladder = engine::PlantLevelTable::shared().find(plant);
  if (ladder == nullptr) return quote;
  quote.cap = ladder->levelCount;
  const auto stored = progress.plantLevels.find(plant);
  if (stored != progress.plantLevels.end()) quote.level = ladder->clamp(stored->second);
  if (quote.level >= quote.cap) return quote;
  // Reimagined's local prices use the current level as the multiplier.
  quote.packets = 10 * quote.level;
  quote.coins = 100 * quote.level;
  quote.ready = quote.owned && quote.packetsHeld >= quote.packets && progress.coins >= quote.coins;
  return quote;
}

bool upgradePlant(const Catalog& catalog, Progress& progress, const std::string& plant) {
  const PlantUpgrade quote = plantUpgrade(catalog, progress, plant);
  if (!quote.ready) return false;
  progress.plantLevels.insert_or_assign(plant, quote.level + 1);
  progress.seedPacketsReceived = lifetimeSeedPackets(progress);
  if (quote.packetsHeld == quote.packets) progress.seedPackets.erase(plant);
  else progress.seedPackets.at(plant) -= quote.packets;
  progress.coins -= quote.coins;
  return true;
}

bool canPlantInGarden(const Progress& progress, const std::string& plant) {
  return ownsPlant(progress, plant);
}

bool plantGardenPot(Progress& progress, int slot, const std::string& plant, std::int64_t now,
                    const std::string& day) {
  constexpr int growthSeconds = 60 * 60;
  if (slot < 0 || slot >= 12 || plant.empty() || !canPlantInGarden(progress, plant) ||
      progress.garden.contains(slot) || now <= 0 || now > 253402300799LL - growthSeconds) return false;
  progress.garden.emplace(slot, GardenPlanting{plant, now + growthSeconds, false});
  if (validCalendarDay(day)) progress.daily[day].gardenPlanted = true;
  return true;
}

bool gardenPotReady(const GardenPlanting& planting, std::int64_t now) {
  return planting.harvestable || (planting.readyAt > 0 && now >= planting.readyAt);
}

bool tendGardenPot(Progress& progress, int slot, GardenCare care, std::int64_t now,
                   const std::string& day) {
  auto pot = progress.garden.find(slot);
  if (pot == progress.garden.end() || now <= 0 || gardenPotReady(pot->second, now)) return false;
  auto& plant = pot->second;
  switch (care) {
    case GardenCare::water:
      if (plant.watered) return false;
      plant.watered = true;
      break;
    case GardenCare::fertilizer:
      if (plant.fertilized || progress.coins < 15) return false;
      plant.fertilized = true;
      progress.coins -= 15;
      break;
    case GardenCare::bee:
      if (plant.pollinated || !validCalendarDay(day) ||
          !progress.daily[day].claims.emplace("garden_bee").second) return false;
      plant.pollinated = true;
      break;
  }
  plant.readyAt = std::max(now, plant.readyAt - 900);
  return true;
}

bool harvestGardenPot(Progress& progress, int slot, std::int64_t now) {
  constexpr int coins = 50;
  const auto pot = progress.garden.find(slot);
  if (pot == progress.garden.end() || !gardenPotReady(pot->second, now) ||
      progress.coins > std::numeric_limits<int>::max() - coins) return false;
  progress.coins += coins;
  if (pot->second.watered && (pot->second.fertilized || pot->second.pollinated)) {
    auto& boosts = progress.gardenBoosts[pot->second.plant];
    boosts = std::min(20, boosts + 1);
  }
  progress.garden.erase(pot);
  progress.gardenHarvests = std::min(1000000, progress.gardenHarvests + 1);
  return true;
}

void saveProgress(const std::filesystem::path& path, Progress progress, std::int64_t now) {
  progress.updated = now;
  const auto parent = path.parent_path();
  if (!parent.empty()) {
    std::error_code error;
    std::filesystem::create_directories(parent, error);
  }
  // A distinct staging name per call keeps two saves from truncating each
  // other's temporary file.
  static std::atomic<unsigned> counter{0};
  auto staging = std::filesystem::path(path);
  staging += ".tmp" + std::to_string(static_cast<unsigned long>(counter.fetch_add(1)));
  {
    std::ofstream out(staging, std::ios::binary | std::ios::trunc);
    if (!out) {
      throw std::runtime_error("cannot write " + staging.string());
    }
    out << progressToJson(progress).dump(1, ' ') << "\n";
    if (!out) {
      throw std::runtime_error("cannot finish writing " + staging.string());
    }
  }
  std::error_code error;
  std::filesystem::rename(staging, path, error);
#ifdef _WIN32
  // A reader or sync client may briefly hold the old save without delete sharing.
  // Retry the atomic replacement while the old save is still intact.
  for (int retry = 0; retry < 8 && (error == std::errc::permission_denied ||
                                     error == std::errc::device_or_resource_busy); ++retry) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    std::filesystem::rename(staging, path, error);
  }
#endif
  if (error) {
    std::error_code ignored;
    std::filesystem::remove(staging, ignored);
    throw std::runtime_error("cannot replace " + path.string() + ": " + error.message());
  }
}

namespace {

/// The one place a finished attempt is folded into a save. Both `recordAttempt` (which
/// takes a live world) and `recordBattle` (which takes a recorded outcome) go through here,
/// so "stars never regress" and "attempts always increase" cannot drift apart.
void foldAttempt(Progress& progress, const std::string& levelId, const StarOutcome& outcome,
                 const BattleOutcome& attempt) {
  // Win or lose, this is now the level the player was on; "continue" starts here.
  progress.lastLevel = levelId;
  auto& best = progress.bestBattle;
  best.snapdragons = std::min(10, std::max(best.snapdragons, attempt.milestones.snapdragons));
  best.thymeWarps = std::min(3, std::max(best.thymeWarps, attempt.milestones.thymeWarps));
  best.fedTallNuts = std::min(5, std::max(best.fedTallNuts, attempt.milestones.fedTallNuts));
  best.wallNutOnCart = best.wallNutOnCart || attempt.milestones.wallNutOnCart;
  best.potatoMineDefeat = best.potatoMineDefeat || attempt.milestones.potatoMineDefeat;
  best.defeatedYeti = best.defeatedYeti || attempt.milestones.defeatedYeti;
  best.defeatedMetalGargantuar = best.defeatedMetalGargantuar || attempt.milestones.defeatedMetalGargantuar;
  best.sunPickups = std::min(10, std::max(best.sunPickups, attempt.milestones.sunPickups));
  best.distinctFedPlants = std::min(3, std::max(best.distinctFedPlants, attempt.milestones.distinctFedPlants));
  if (attempt.won) {
    best.winningDamageKills = std::min(20, std::max(best.winningDamageKills, attempt.milestones.winningDamageKills));
    best.victoryWithMowersReady = best.victoryWithMowersReady || attempt.milestones.victoryWithMowersReady;
  }
  LevelRecord& record = progress.levels[levelId];
  if (record.goals.size() < outcome.passed.size()) {
    record.goals.resize(outcome.passed.size(), false);
  }
  for (std::size_t index = 0; index < outcome.passed.size(); ++index) {
    // A star never goes away: a later sloppy win must not erase an earlier
    // clean one.
    record.goals[index] = record.goals[index] || outcome.passed[index];
  }
  int stars = 0;
  for (const bool hit : record.goals) {
    if (hit) {
      ++stars;
    }
  }
  record.stars = stars;
  record.attempts += 1;
  if (attempt.won) {
    record.cleared = true;
    if (record.bestTick == 0 || attempt.tick < record.bestTick) {
      record.bestTick = attempt.tick;
    }
    if (levelId == "frontyard_1") ensureOpeningWorldKey(progress);
  }
}

}  // namespace

Progress recordAttempt(Progress progress, const std::string& levelId,
                       const std::vector<StarGoal>& goals, const engine::World& world) {
  const auto attempt = outcomeOf(world);
  foldAttempt(progress, levelId, evaluateStars(goals, attempt), attempt);
  return progress;
}

void recordBattle(Progress& progress, const std::string& levelId, const BattleOutcome& outcome,
                  const StarTable& table) {
  // A level the star table does not know still records its attempt: dropping it would make a
  // played level look unplayed. Its goal list is simply empty, so it can earn no stars.
  static const std::vector<StarGoal> noGoals;
  const auto* goals = table.find(levelId);
  foldAttempt(progress, levelId, evaluateStars(goals != nullptr ? *goals : noGoals, outcome),
              outcome);
}

Json progressReport(const Progress& progress, const StarTable& table) {
  Json levels = Json::object();
  for (const auto& [levelId, record] : progress.levels) {
    Json entry = Json::object();
    entry["cleared"] = record.cleared;
    entry["stars"] = record.stars;
    entry["attempts"] = record.attempts;
    entry["bestTick"] = record.bestTick;
    const auto* goals = table.find(levelId);
    entry["target"] = goals != nullptr ? static_cast<int>(goals->size()) : 0;
    Json flags = Json::array();
    for (const bool hit : record.goals) {
      flags.push_back(hit);
    }
    entry["goals"] = std::move(flags);
    levels[levelId] = std::move(entry);
  }
  Json report = Json::object();
  report["totalStars"] = progress.totalStars();
  report["cleared"] = progress.clearedLevels();
  report["levels"] = std::move(levels);
  return report;
}

}  // namespace pvz
