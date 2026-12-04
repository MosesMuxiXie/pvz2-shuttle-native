#include "boss.hpp"
#include "plantfood.hpp" // generatedDir(): the same walk-up resolution the other tables use
#include "world.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace pvz::engine {
namespace {

std::string stringOr(const Json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string()) return {};
    return it->get<std::string>();
}

std::optional<double> numberOr(const Json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number()) return std::nullopt;
    return it->get<double>();
}

std::optional<int> intOr(const Json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number()) return std::nullopt;
    return static_cast<int>(it->get<double>());
}

double numericField(const Json& fields, const char* key, double fallback = 0.0) {
    const auto value = fields.find(key);
    if (value == fields.end()) return fallback;
    if (value->is_number()) return value->get<double>();
    if (!value->is_string()) return fallback;
    const auto& text = value->get_ref<const std::string&>();
    try {
        std::size_t end = 0;
        const double parsed = std::stod(text, &end);
        if (end == text.size() && std::isfinite(parsed)) return parsed;
    } catch (const std::exception&) {
    }
    return fallback;
}

int summonCount(const Json& fields, const char* key, int fallback = 1) {
    return static_cast<int>(std::clamp(numericField(fields, key, fallback), 0.0, 32.0));
}

void readRegion(BossStageAction& action, const Json& fields, const char* key) {
    const auto region = fields.find(key);
    if (region == fields.end() || !region->is_object()) return;
    action.minColumn = intOr(*region, "mX").value_or(-1);
    action.maxColumn = action.minColumn + std::max(1, intOr(*region, "mWidth").value_or(1)) - 1;
    action.minRow = intOr(*region, "mY").value_or(-1);
    action.maxRow = action.minRow + std::max(1, intOr(*region, "mHeight").value_or(1)) - 1;
}

void readSummonBudget(BossStageAction& action, const Json& fields) {
    const auto range = fields.find("SpawnZombieWavePointRange");
    if (range != fields.end() && range->is_object()) {
        action.summonPointsMin = intOr(*range, "Min").value_or(0);
        action.summonPointsMax = intOr(*range, "Max").value_or(action.summonPointsMin);
    }
}

std::string referenceName(std::string name) {
    if (name.starts_with("RTID(")) return name.substr(5, name.find_first_of("@)", 5) - 5);
    return name;
}

void readBoardSkill(BossStageAction& action, const Json& fields) {
    static const std::pair<std::string_view, BossSkill> classes[] = {
        {"ZombieDropActionDefinition", BossSkill::supply},
        {"ZombieGridItemSpawnActionDefinition", BossSkill::gridDrop},
        {"ZombossDropSandbagActionDefinition", BossSkill::sandbag},
        {"ZombossEightiesDropSpeakerActionDefinition", BossSkill::resonator},
        {"ZombossEightiesFireSpeakerRayActionDefinition", BossSkill::ray},
        {"ZombossMausoleumJadeSealActionDefinition", BossSkill::seal},
        {"ZombossSpawnGlacierColumnActionDefinition", BossSkill::glacier},
        {"ZombossWalkActionDefinition", BossSkill::walk},
        {"ZombossDarkWalkActionDefinition", BossSkill::walk},
        {"ZombossDinoWalkActionDefinition", BossSkill::walk},
        {"ZombossGoonWalkActionDefinition", BossSkill::walk},
        {"ZombossBeachDiveActionDefinition", BossSkill::dive},
        {"ZombossGoonJumpActionDefinition", BossSkill::leap},
        {"ZombossDarkLobFireballsActionDefinition", BossSkill::flare},
        {"ZombossFanPullActionDefinition", BossSkill::fan},
        {"ZombossGoonBlowActionDefinition", BossSkill::gust},
        {"ZombossGoonShootActionDefinition", BossSkill::burst},
        {"ZombossMausoleumHowlingActionDefinition", BossSkill::rally},
        {"ZombossMausoleumOrbActionDefinition", BossSkill::orb},
        {"ZombossSharkMinionAttackActionDefinition", BossSkill::undertow},
        {"ZombossSpawnDinoActionDefinition", BossSkill::dinosaur},
    };
    const auto found = std::find_if(std::begin(classes), std::end(classes),
                                    [&](const auto& entry) { return action.type == entry.first; });
    if (found == std::end(classes)) return;
    action.skill = found->second;
    // Local telegraph times keep board changes readable where the sheet supplies no wind-up.
    action.castSeconds = 0.75;
    auto& board = action.board;
    switch (action.skill) {
        case BossSkill::supply:
            board.sourceId = referenceName(stringOr(fields, "AwardDrop"));
            if (stringOr(fields, "Invulnerable") == "true" || fields.value("Invulnerable", Json{}) == true)
                board.castDamageScale = 0.0;
            break;
        case BossSkill::gridDrop:
            action.minColumn = intOr(fields, "ColumnStart").value_or(0);
            action.maxColumn = intOr(fields, "ColumnEnd").value_or(-1);
            action.castSeconds = std::max(0.75, numericField(fields, "TimeUntilSpawn"));
            board.displacePlants = fields.value("DisplacePlants", false);
            board.targetPlantChance = fields.value("OnlyTargetPlants", false) || fields.value("TargetPlants", false)
                                          ? 1.0 : 0.0;
            for (const auto& item : fields.value("SpawnGridItemPool", Json::array())) {
                const auto type = referenceName(stringOr(item, "Type"));
                const int count = summonCount(item, "Count", 0);
                if (!type.empty() && count > 0) board.gridDrops.push_back({type, count});
            }
            if (const auto type = referenceName(stringOr(fields, "SpawnGridItemType")); !type.empty()) {
                const int count = summonCount(fields, "SpawnGridItemCount", 0);
                if (count > 0) board.gridDrops.push_back({type, count});
            }
            break;
        case BossSkill::sandbag:
            readRegion(action, fields, "ValidDroppingRegion");
            board.sourceId = referenceName(stringOr(fields, "ProjectileTypeToSpawn"));
            action.castSeconds = 90.0 / std::max(40.0, numericField(fields, "MovementSpeed", 120));
            break;
        case BossSkill::resonator:
            action.minColumn = intOr(fields, "FireMinColumn").value_or(1);
            action.maxColumn = intOr(fields, "FireMaxColumn").value_or(-1);
            action.castSeconds = numericField(fields, "DropDelay", 2.0);
            board.targetPlantChance = numericField(fields, "FireTargetPlantWeight") /
                std::max(1.0, numericField(fields, "FireTargetPlantWeight") +
                              numericField(fields, "FireTargetEmptyWithDmgWeight") +
                              numericField(fields, "FireTargetEmptyWithNoDmgWeight"));
            break;
        case BossSkill::ray:
            action.castSeconds = numericField(fields, "ClearDelay", 2.0);
            break;
        case BossSkill::seal:
            board.sourceId = stringOr(fields, "GridItemType");
            for (const auto& cell : fields.value("SpawnPositions", Json::array())) {
                board.fixedCells.emplace_back(intOr(cell, "GridY").value_or(-1), intOr(cell, "GridX").value_or(-1));
            }
            break;
        case BossSkill::glacier:
            action.castSeconds = 1.25;
            board.seconds = 3.0;
            break;
        case BossSkill::walk:
            board.verticalChance = numericField(fields, "WalkVerticalChance");
            board.targetPlantChance = numericField(fields, "WalkPreferSquashChance");
            break;
        case BossSkill::dive:
            action.castSeconds = numericField(fields, "SubmergedDuration", 1.0);
            board.targetPlantChance = numericField(fields, "PreferSquashChance");
            board.castDamageScale = 0.0;
            break;
        case BossSkill::leap:
            action.castSeconds = numericField(fields, "JumpHangTime", 1.5);
            board.strength = numericField(fields, "JumpHeight", 200.0);
            board.castDamageScale = 0.5;
            break;
        case BossSkill::flare:
            if (const auto count = fields.find("LobbedFlameCount"); count != fields.end() && count->is_object()) {
                board.countMin = summonCount(*count, "Min");
                board.countMax = summonCount(*count, "Max", board.countMin);
            }
            action.minColumn = intOr(fields, "MinColumn").value_or(0);
            action.castSeconds = 1.25;
            action.interruptDamage = numericField(fields, "PlantfoodDamageToInterrupt");
            board.seconds = numericField(fields, "LobbedFlameDuration", 5.0);
            board.targetPlantChance = numericField(fields, "TargetMagnetshroomChance");
            if (const auto count = fields.find("DragonImpCount"); count != fields.end() && count->is_object()) {
                action.summonMin = summonCount(*count, "Min", 0);
                action.summonMax = summonCount(*count, "Max", action.summonMin);
            }
            break;
        case BossSkill::fan:
            action.castSeconds = 1.0;
            action.interruptDamage = numericField(fields, "PlantfoodDamageToInterrupt");
            board.seconds = numericField(fields, "FanDuration", 4.0);
            board.strength = numericField(fields, "BasePullTimePerGridSquare", 0.05);
            break;
        case BossSkill::gust:
            action.castSeconds = numericField(fields, "BlowDuration", 2.0);
            action.minColumn = static_cast<int>(std::ceil(numericField(fields, "BlowMinColumn", 0.0)));
            action.maxColumn = static_cast<int>(std::floor(numericField(fields, "BlowMaxColumn", 8.0)));
            board.strength = numericField(fields, "BlowSpeed", 0.75);
            break;
        case BossSkill::burst:
            action.castSeconds = numericField(fields, "ShootDuration", 2.0);
            board.countMax = std::clamp(static_cast<int>(numericField(fields, "AngleVarianceDeg", 15.0) / 8.0), 1, 4);
            board.strength = numericField(fields, "BulletCount", 70.0);
            board.excludedRows = fields.value("CannotUseInRows", std::vector<int>{});
            if (const auto angle = numericField(fields, "ShotAngleDeg", 180.0); angle < 165.0 || angle > 195.0) {
                board.rowOffset = angle < 165.0 ? -1 : 1;
            }
            break;
        case BossSkill::rally:
            board.seconds = numericField(fields, "BuffDuration", 20.0);
            board.sourceId = stringOr(fields, "ConditionToApply");
            break;
        case BossSkill::orb:
            action.minColumn = intOr(fields, "CheckTunnelColumn").value_or(-1);
            action.maxColumn = intOr(fields, "SpawnColumn").value_or(-1);
            board.countMax = summonCount(fields, "SpawnCount");
            for (const auto& type : fields.value("SpawnZombieTypes", Json::array())) {
                const auto name = stringOr(type, "TypeName");
                if (name.empty()) continue;
                action.zombieTypes.push_back(name);
                action.zombieWeights.push_back(numericField(type, "Weight", 1));
            }
            break;
        case BossSkill::undertow:
            board.countMin = board.countMax = summonCount(fields, "SharksToLaunch", 3);
            action.castSeconds = 1.5;
            break;
        case BossSkill::dinosaur:
            action.castSeconds = numericField(fields, "SpawnStartTime", 1.0);
            action.columnOffset = intOr(fields, "SpawnColumnOffset").value_or(0);
            action.zombieTypes = fields.value("SpawnZombieTypes", std::vector<std::string>{});
            action.intervalSeconds = 0.35;
            readSummonBudget(action, fields);
            board.sourceId = stringOr(fields, "SpawnDinoType");
            break;
        default: break;
    }
}

void readBossSkill(BossStageAction& action, const Json& fields) {
    const auto& type = action.type;
    if (type == "ZombossFreezingWindRowActionDefinition") {
        action.skill = BossSkill::freezeRow;
        action.castSeconds = 0.65;
        return;
    }
    if (type == "ZombossDarkFireBreathActionDefinition" || type == "ZombossDinoLaserActionDefinition") {
        action.skill = BossSkill::laneAttack;
        action.castSeconds = numericField(fields, "FlameFillRowTime");
        action.interruptDamage = numericField(fields, "PlantfoodDamageToInterrupt");
        return;
    }
    if (type == "ZombossRushActionDefinition" || type == "ZombossGoonRushActionDefinition") {
        action.skill = BossSkill::laneAttack;
        action.castSeconds = numericField(fields, "RushLeadupTime") + numericField(fields, "RushTime");
        action.interruptDamage = numericField(fields, "RushDamageToInterrupt");
        return;
    }
    if (type == "ZombieDropZombiesOnBoardActionDefinition") {
        action.zombieTypes = fields.value("ZombieNames", std::vector<std::string>{});
        action.zombieWeights = fields.value("ZombieWeights", std::vector<double>{});
        action.summonMin = summonCount(fields, "MinSpawn");
        action.summonMax = summonCount(fields, "MaxSpawn", action.summonMin);
        action.minColumn = static_cast<int>(numericField(fields, "ColumnStart", -1));
        action.maxColumn = static_cast<int>(numericField(fields, "ColumnEnd", -1));
        action.castSeconds = numericField(fields, "TimeBeforeSpawn");
        action.fallSeconds = numericField(fields, "ZombieFallTime");
    } else if (type == "ZombossImpCannonActionDefinition" || type == "ZombossCarpImpActionDefinition") {
        const auto zombie = stringOr(fields, "ImpType");
        if (!zombie.empty()) action.zombieTypes.push_back(zombie);
        if (const auto count = fields.find("ImpLaunchCount"); count != fields.end() && count->is_object()) {
            action.summonMin = summonCount(*count, "Min");
            action.summonMax = summonCount(*count, "Max", action.summonMin);
        } else {
            action.summonMin = action.summonMax = summonCount(fields, "ImpLaunchCount");
        }
        action.minColumn = static_cast<int>(numericField(fields, "ImpLaunchMinColumn", -1));
        action.maxColumn = static_cast<int>(numericField(fields, "ImpLaunchMaxColumn", -1));
        action.intervalSeconds = numericField(fields, "ImpLaunchDelay");
        action.fallSeconds = numericField(fields, "ImpLaunchTime");
        action.interruptDamage = numericField(fields, "ImpLaunchInterruptDamageAmount");
        action.castSeconds = action.intervalSeconds;
    } else if (type == "ZombossSummonActionDefinition" || type == "ZombossSpawnActionDefinition" ||
               type == "ZombossDropZombieActionDefinition" || type == "ZombossWallSummonActionDefinition") {
        action.zombieTypes = fields.value("SpawnZombieTypes", std::vector<std::string>{});
        const auto zombie = stringOr(fields, "SpawnZombieType");
        if (!zombie.empty()) action.zombieTypes.push_back(zombie);
        action.summonMin = action.summonMax = summonCount(fields, "NumberOfRowsToSpawnDown", 1);
        action.castSeconds = numericField(fields, "SpawnStartTime", numericField(fields, "SpawnChargeTime"));
        action.intervalSeconds = numericField(fields, "SpawnCooldownTime");
        action.columnOffset = static_cast<int>(numericField(fields, "SpawnColumnOffset"));
        if (type == "ZombossSpawnActionDefinition" || type == "ZombossSummonActionDefinition") {
            readSummonBudget(action, fields);
        }
        readRegion(action, fields, "ValidSpawningRegion");
    }
    if (!action.zombieTypes.empty() && action.summonMax > 0) {
        action.skill = BossSkill::summon;
        action.castSeconds = std::max(0.35, action.castSeconds);
    }
    if (action.skill == BossSkill::none) readBoardSkill(action, fields);
}

Json readTable(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("boss table: " + pathUtf8(file) + ": cannot open");
    Json doc;
    try {
        in >> doc;
    } catch (const std::exception& error) {
        throw std::runtime_error("boss table: " + pathUtf8(file) + ": " + error.what());
    }
    return doc;
}

BossStageAction parseAction(const Json& json) {
    BossStageAction action;
    action.type = stringOr(json, "type");
    action.alias = stringOr(json, "alias");
    action.rtid = stringOr(json, "rtid");
    const auto fields = json.find("fields");
    if (fields == json.end() || !fields->is_object()) return action;
    action.fields = *fields;
    action.selectionWeight = std::max(0.0, numericField(*fields, "Weight", 1));
    action.repeatMin = summonCount(*fields, "RepeatMin", 0);
    action.repeatMax = std::max(action.repeatMin, summonCount(*fields, "RepeatMax", action.repeatMin));
    readBossSkill(action, *fields);
    if (action.type != "ZombossFireActionDefinition") return action;
    const auto minColumn = fields->find("FireMinColumn");
    const auto maxColumn = fields->find("FireMaxColumn");
    if (minColumn == fields->end() || !minColumn->is_number() || maxColumn == fields->end() ||
        !maxColumn->is_number()) {
        return action;
    }
    action.fire = true;
    action.fireMinColumn = static_cast<int>(minColumn->get<double>());
    action.fireMaxColumn = static_cast<int>(maxColumn->get<double>());
    action.fireRowRange = intOr(*fields, "FireRowRange").value_or(1);
    if (action.fireRowRange < 0) action.fireRowRange = 0;
    action.fireSpeed = numberOr(*fields, "FireRocketSpeed").value_or(0.0);
    action.fireHitTime = numberOr(*fields, "FireRocketHitTime").value_or(0.0);
    if (const auto count = fields->find("FireRocketCount"); count != fields->end() && count->is_object()) {
        action.fireRocketMin = summonCount(*count, "Min", 1);
        action.fireRocketMax = std::max(action.fireRocketMin, summonCount(*count, "Max", action.fireRocketMin));
    }
    action.firePlantWeight = std::max(0.0, numericField(*fields, "FireTargetPlantWeight", 1));
    action.fireTileWeight = std::max(0.0, numericField(*fields, "FireTargetTileWeight", 1));
    action.fireRailWeight = std::max(0.0, numericField(*fields, "FireTargetRailsWeight", 1));
    action.fireEmptyWeight = std::max(0.0, numericField(*fields, "FireTargetEmptyWeight", 1));
    action.castSeconds = std::max(0.5, action.fireHitTime);
    return action;
}

BossStage parseStage(const Json& json) {
    BossStage stage;
    stage.index = intOr(json, "index").value_or(0);
    stage.hitPoints = numberOr(json, "hitPoints").value_or(0.0);
    stage.stunSeconds = numberOr(json, "stunSeconds").value_or(0.0);
    stage.animRate = numberOr(json, "animRate").value_or(1.0);
    const auto idle = json.find("idleSeconds");
    if (idle != json.end() && idle->is_object()) {
        stage.idleMinSeconds = numberOr(*idle, "min").value_or(0.0);
        stage.idleMaxSeconds = numberOr(*idle, "max").value_or(stage.idleMinSeconds);
        if (stage.idleMaxSeconds < stage.idleMinSeconds) stage.idleMaxSeconds = stage.idleMinSeconds;
    }
    const auto actions = json.find("actions");
    if (actions != json.end() && actions->is_array()) {
        for (const auto& entry : *actions) {
            if (entry.is_object()) stage.actions.push_back(parseAction(entry));
        }
    }
    return stage;
}

const BossDefinition& riftEncounterDefinition() {
    static const BossDefinition definition = [] {
        BossDefinition boss;
        boss.id = kRiftBoss;
        boss.className = "ZombieReimaginedRiftEngine";
        boss.world = "mausoleum";
        boss.worlds = {boss.world};
        // pkg_0576 names a Rift module but gives no boss action or HP sheet. The default
        // MutatorPropsRiftZomboss_Egypt row upgrades its three phases to five.
        const auto action = [](const char* type, const char* alias, Json fields) {
            return parseAction(Json{{"type", type}, {"alias", alias}, {"fields", std::move(fields)}});
        };
        const auto scan = action("ZombossWalkActionDefinition", "RiftScan",
            {{"WalkVerticalChance", 0.8}, {"WalkPreferSquashChance", 0.2}, {"Weight", 5}});
        const auto escort = action("ZombossSummonActionDefinition", "RiftEscort",
            {{"SpawnZombieTypes", {"mummy", "mummy_armor1"}}, {"NumberOfRowsToSpawnDown", 2},
             {"SpawnStartTime", 1.0}, {"SpawnCooldownTime", 0.4}, {"Weight", 6}});
        const auto barricade = action("ZombossDropSandbagActionDefinition", "RiftCircuitBarrier",
            {{"ValidDroppingRegion", {{"mX", 3}, {"mY", 1}, {"mWidth", 3}, {"mHeight", 3}}},
             {"MovementSpeed", 90}, {"Weight", 7}});
        const auto downdraft = action("ZombossGoonBlowActionDefinition", "RiftDowndraft",
            {{"BlowMinColumn", 2}, {"BlowMaxColumn", 5}, {"BlowDuration", 1.4}, {"BlowSpeed", 0.75},
             {"Weight", 7}});
        const auto orb = action("ZombossMausoleumOrbActionDefinition", "RiftLoadPulse",
            {{"CheckTunnelColumn", 3}, {"SpawnColumn", 5}, {"SpawnCount", 2},
             {"SpawnZombieTypes", {{{"TypeName", "mummy"}, {"Weight", 1}}}}, {"Weight", 8}});
        const auto chill = action("ZombossSpawnGlacierColumnActionDefinition", "RiftCoolantLeak",
            {{"Weight", 6}});
        const auto surge = action("ZombossRushActionDefinition", "RiftOverload",
            {{"RushLeadupTime", 1.4}, {"RushTime", .7}, {"RushDamageToInterrupt", 120}, {"Weight", 5}});
        const auto arc = action("ZombossDinoLaserActionDefinition", "RiftFinalArc",
            {{"FlameFillRowTime", 1.6}, {"PlantfoodDamageToInterrupt", 155}, {"Weight", 7}});
        const auto supply = action("ZombieDropActionDefinition", "RiftVentedCharge",
            {{"AwardDrop", "PlantFood"}, {"Weight", 4}});
        const auto phase = [&](double hp, double idleMin, double idleMax, std::vector<BossStageAction> actions) {
            BossStage stage;
            stage.index = static_cast<int>(boss.stages.size());
            stage.hitPoints = hp;
            stage.idleMinSeconds = idleMin;
            stage.idleMaxSeconds = idleMax;
            stage.stunSeconds = stage.index == 0 ? .8 : 1.15;
            stage.actions = std::move(actions);
            boss.stages.push_back(std::move(stage));
        };
        phase(2200, 2.4, 3.1, {scan, escort, barricade});
        phase(2850, 2.2, 2.9, {downdraft, escort, barricade});
        phase(3400, 2.1, 2.8, {scan, orb, chill});
        phase(4100, 1.9, 2.7, {surge, downdraft, chill});
        phase(5100, 1.7, 2.6, {arc, surge, orb, supply});
        boss.stageCount = static_cast<int>(boss.stages.size());
        return boss;
    }();
    return definition;
}

BossSpawnPoint parseSpawn(const Json& json) {
    BossSpawnPoint spawn;
    if (!json.is_object()) return spawn;
    spawn.gridX = intOr(json, "gridX").value_or(0);
    spawn.gridY = intOr(json, "gridY").value_or(0);
    spawn.reservedColumns = intOr(json, "reservedColumns").value_or(0);
    spawn.deathRow = intOr(json, "deathRow").value_or(0);
    spawn.deathColumn = intOr(json, "deathColumn").value_or(0);
    return spawn;
}

BossDefinition parseBoss(const Json& json) {
    BossDefinition boss;
    boss.id = stringOr(json, "id");
    boss.className = stringOr(json, "className");
    boss.propsName = stringOr(json, "propsName");
    boss.popAnim = stringOr(json, "popAnim");
    boss.animRig = stringOr(json, "animRig");
    boss.world = stringOr(json, "world");
    boss.stageCount = intOr(json, "stageCount").value_or(0);
    const auto worlds = json.find("worlds");
    if (worlds != json.end() && worlds->is_array()) {
        for (const auto& entry : *worlds) {
            if (entry.is_string()) boss.worlds.push_back(entry.get<std::string>());
        }
    }
    if (boss.worlds.empty() && !boss.world.empty()) boss.worlds.push_back(boss.world);
    const auto placements = json.find("placements");
    if (placements != json.end() && placements->is_array()) {
        for (const auto& entry : *placements) {
            if (!entry.is_object()) continue;
            auto package = stringOr(entry, "module");
            constexpr std::string_view suffix = "_LevelDefinition";
            if (package.ends_with(suffix)) package.resize(package.size() - suffix.size());
            if (!package.empty()) boss.placements.push_back(BossPlacement{std::move(package), parseSpawn(entry)});
            const std::string world = stringOr(entry, "world");
            if (world.empty()) continue;
            if (std::find(boss.worlds.begin(), boss.worlds.end(), world) == boss.worlds.end()) {
                boss.worlds.push_back(world);
            }
        }
    }
    const auto spawn = json.find("spawn");
    if (spawn != json.end()) boss.spawn = parseSpawn(*spawn);
    const auto stages = json.find("stages");
    if (stages != json.end() && stages->is_array()) {
        for (const auto& entry : *stages) {
            if (entry.is_object()) boss.stages.push_back(parseStage(entry));
        }
    }
    if (boss.stageCount <= 0) boss.stageCount = static_cast<int>(boss.stages.size());
    return boss;
}

} // namespace

std::string_view bossPhaseName(BossPhase phase) {
    switch (phase) {
        case BossPhase::arrival: return "arrival";
        case BossPhase::transition: return "transition";
        case BossPhase::windup: return "windup";
        case BossPhase::impact: return "impact";
        case BossPhase::recovery: return "recovery";
        case BossPhase::interrupted: return "interrupted";
        default: return "idle";
    }
}

BossActionTiming BossStageAction::playbackTiming() const {
    if (fire) return {14, 26};
    switch (skill) {
        case BossSkill::walk: return {9, 20};
        case BossSkill::dive:
        case BossSkill::leap: return {14, 26};
        case BossSkill::ray:
        case BossSkill::flare:
        case BossSkill::laneAttack: return {14, 24};
        case BossSkill::fan:
        case BossSkill::gust:
        case BossSkill::undertow:
        case BossSkill::freezeRow: return {12, 22};
        case BossSkill::seal:
        case BossSkill::glacier:
        case BossSkill::dinosaur: return {12, 20};
        default: return {};
    }
}

std::size_t BossStage::fireActions() const {
    std::size_t count = 0;
    for (const auto& action : actions) {
        if (action.fire) ++count;
    }
    return count;
}

std::size_t BossStage::unwiredActions() const {
    return static_cast<std::size_t>(std::count_if(actions.begin(), actions.end(),
                                                [](const auto& action) { return !action.wired(); }));
}

double BossDefinition::totalHitPoints() const {
    double total = 0;
    for (const auto& stage : stages) total += stage.hitPoints;
    return total;
}

bool BossDefinition::claimsWorld(const std::string& name) const {
    return !name.empty() && std::find(worlds.begin(), worlds.end(), name) != worlds.end();
}

BossTable BossTable::load(const std::filesystem::path& file) {
    const Json doc = readTable(file);
    const auto bosses = doc.find("bosses");
    if (bosses == doc.end() || !bosses->is_array()) {
        throw std::runtime_error("boss table: " + pathUtf8(file) + ": no 'bosses' array");
    }
    BossTable table;
    for (const auto& entry : *bosses) {
        if (!entry.is_object()) {
            throw std::runtime_error("boss table: " + pathUtf8(file) + ": an entry is not an object");
        }
        BossDefinition boss = parseBoss(entry);
        if (boss.id.empty()) {
            throw std::runtime_error("boss table: " + pathUtf8(file) + ": an entry has no id");
        }
        table.bosses_.push_back(std::move(boss));
    }
    if (table.bosses_.empty()) throw std::runtime_error("boss table: " + pathUtf8(file) + ": table is empty");
    return table;
}

const BossTable& BossTable::shared() {
    static const BossTable table = [] {
        const std::filesystem::path dir = generatedDir();
        if (dir.empty()) {
            throw std::runtime_error("boss table: the generated directory is unknown; build with "
                                     "PVZ_GENERATED_DIR or set it in the environment");
        }
        return BossTable::load(dir / kFileName);
    }();
    return table;
}

std::size_t BossTable::usable() const {
    std::size_t count = 0;
    for (const auto& boss : bosses_) {
        if (boss.usable()) ++count;
    }
    return count;
}

std::size_t BossTable::stageTotal() const {
    std::size_t total = 0;
    for (const auto& boss : bosses_) total += boss.stages.size();
    return total;
}

std::size_t BossTable::fireActionTotal() const {
    std::size_t total = 0;
    for (const auto& boss : bosses_) {
        for (const auto& stage : boss.stages) total += stage.fireActions();
    }
    return total;
}

const BossDefinition* BossTable::find(const std::string& id) const {
    if (id.empty()) return nullptr;
    for (const auto& boss : bosses_) {
        if (boss.id == id) return &boss;
    }
    return nullptr;
}

std::size_t BossTable::candidatesForWorld(const std::string& world) const {
    std::size_t count = 0;
    for (const auto& boss : bosses_) {
        if (boss.usable() && boss.claimsWorld(world)) ++count;
    }
    return count;
}

const BossDefinition* BossTable::forWorld(const std::string& world) const {
    if (world.empty()) return nullptr;
    std::vector<const BossDefinition*> candidates;
    for (const auto& boss : bosses_) {
        if (boss.usable() && boss.claimsWorld(world)) candidates.push_back(&boss);
    }
    if (candidates.empty()) return nullptr;
    // A world can be claimed by several sheets (eight variants claim `chinesegarden`); the
    // pick has to be stable across builds. Primary world first, then the shortest stage
    // list - the simplest boss that the world's data backs - then the id as the tie-break.
    std::sort(candidates.begin(), candidates.end(), [&world](const BossDefinition* left, const BossDefinition* right) {
        const bool leftPrimary = left->world == world;
        const bool rightPrimary = right->world == world;
        if (leftPrimary != rightPrimary) return leftPrimary;
        if (left->stages.size() != right->stages.size()) return left->stages.size() < right->stages.size();
        return left->id < right->id;
    });
    return candidates.front();
}

BossSelection selectBoss(const Catalog& catalog, const LevelDefinition& level, const BossTable& table) {
    BossSelection selection;
    const Json& extra = level.extra;
    if (extra.is_object()) {
        const auto marker = extra.find("boss_zombie");
        if (marker != extra.end() && marker->is_string()) selection.marker = marker->get<std::string>();
        if (selection.marker.empty()) {
            // `extra.boss` is a boolean on the 71 boss levels, but a future sheet may put the
            // name there; only a string is a marker.
            const auto alt = extra.find("boss");
            if (alt != extra.end() && alt->is_string()) selection.marker = alt->get<std::string>();
        }
    }
    if (selection.marker.empty()) return selection;
    if (level.id == "mausoleum_40" && stringOr(extra, "package") == "pkg_0576") {
        if (const auto* source = table.find(std::string(kRiftBoss)); source != nullptr) {
            selection.kind = BossSelection::Kind::mechanic;
            selection.boss = source->usable() ? source : &riftEncounterDefinition();
            selection.placement = &source->spawn;
            selection.candidates = 1;
            return selection;
        }
    }
    if (selection.marker != "zomboss") {
        if (const auto* boss = table.find(selection.marker); boss != nullptr) {
            if (!boss->usable()) return selection;
            selection.kind = BossSelection::Kind::mechanic;
            selection.boss = boss;
            selection.candidates = 1;
            return selection;
        }
        // A non-`zomboss` marker names a zombie type (`gargantuar` on 3 levels). Refusing an
        // unknown type here is what turns a level into `boss_unavailable` instead of a crash.
        const bool known = catalog.zombies.count(selection.marker) > 0 ||
                           (catalog.rules != nullptr && catalog.rules->findZombie(selection.marker) != nullptr);
        if (!known) return selection;
        selection.kind = BossSelection::Kind::gargantuar;
        selection.zombieType = selection.marker;
        return selection;
    }
    if (const auto package = stringOr(extra, "package"); !package.empty()) {
        for (const auto& boss : table.bosses()) {
            if (!boss.usable()) continue;
            for (const auto& placement : boss.placements) {
                if (placement.package != package) continue;
                ++selection.candidates;
                // Multi-part encounters include auxiliary heads from the same package. The
                // staged body owns the encounter in this runtime and outranks single-stage parts.
                if (selection.boss == nullptr || boss.stages.size() > selection.boss->stages.size() ||
                    (boss.stages.size() == selection.boss->stages.size() && boss.id < selection.boss->id)) {
                    selection.boss = &boss;
                    selection.placement = &placement.spawn;
                }
                break;
            }
        }
        if (selection.boss != nullptr) {
            selection.kind = BossSelection::Kind::mechanic;
            return selection;
        }
    }
    selection.candidates = table.candidatesForWorld(level.world);
    const BossDefinition* boss = table.forWorld(level.world);
    if (boss == nullptr) return selection;
    selection.kind = BossSelection::Kind::mechanic;
    selection.boss = boss;
    return selection;
}

std::string_view bossSelectionKindName(BossSelection::Kind kind) {
    switch (kind) {
    case BossSelection::Kind::mechanic:
        return "mechanic";
    case BossSelection::Kind::gargantuar:
        return "gargantuar";
    case BossSelection::Kind::none:
        break;
    }
    return "none";
}

namespace {
constexpr const char* resonatorType = "boss_resonator";
constexpr double boardHit = 125.0;
constexpr double pulseHit = 85.0;

std::uint64_t effectTicks(double seconds) {
    return static_cast<std::uint64_t>(std::max(0.0, seconds) / World::stepSeconds + 0.5);
}

struct RiftChargeRule {
    const char* drop;
    int earliestSeconds;
    int latestSeconds;
    int RiftBatteryState::* counter;
};

// pkg_0236, ZombossBatterySystem_Easy, the Level 0 profile selected by pkg_0237.
constexpr RiftChargeRule riftCharges[] = {
    {"Gem", 18, 22, &RiftBatteryState::gems},
    {"GoldCoin", 8, 13, &RiftBatteryState::goldCoins},
    {"SilverCoin", 3, 5, &RiftBatteryState::silverCoins},
    {"Sprout", 50, 60, &RiftBatteryState::sprouts},
};

std::uint64_t nextRiftCharge(std::minstd_rand& rng, std::uint64_t tick, const RiftChargeRule& rule) {
    return tick + std::uniform_int_distribution<std::uint64_t>(
        effectTicks(rule.earliestSeconds), effectTicks(rule.latestSeconds))(rng);
}
} // namespace

void World::startRiftBattery() {
    riftBattery_ = {};
    riftBattery_.active = true;
    riftBatteryRng_.seed(seed_ ^ 0xa61c49e7u);
    for (std::size_t channel = 0; channel < riftChargeTicks_.size(); ++channel) {
        riftChargeTicks_[channel] = nextRiftCharge(riftBatteryRng_, tick_, riftCharges[channel]);
    }
    event("rift_battery_started", Json{{"difficulty", 0}, {"phases", bossStageCount()}});
}

void World::tickRiftBattery() {
    if (!riftBattery_.active) return;
    for (std::size_t channel = 0; channel < riftChargeTicks_.size(); ++channel) {
        if (tick_ < riftChargeTicks_[channel]) continue;
        const auto& rule = riftCharges[channel];
        const int count = ++(riftBattery_.*rule.counter);
        riftChargeTicks_[channel] = nextRiftCharge(riftBatteryRng_, tick_, rule);
        event("rift_battery_charge", Json{{"drop", rule.drop}, {"count", count},
                                          {"nextTick", riftChargeTicks_[channel]}});
    }
}

void World::prepareBossTargets(ZombieEntity& boss, const BossStageAction& action) {
    boss.bossTargets.clear();
    const int origin = std::clamp(static_cast<int>(boss.x), 0, cols_ - 1);
    const auto& profile = action.board;
    const auto chance = [this](double probability) {
        return std::generate_canonical<double, 32>(bossRng_) < probability;
    };
    const auto mark = [&](int row, int col) { boss.bossTargets.emplace_back(row, col); };
    const auto lane = [&] { mark(boss.row, origin); };
    if (action.fire) {
        const int low = std::clamp(action.fireMinColumn, 0, cols_ - 1);
        const int high = std::clamp(action.fireMaxColumn < 0 ? cols_ - 1 : action.fireMaxColumn, low, cols_ - 1);
        const int lastRow = std::min(rows_ - 1, boss.row + std::max(1, action.fireRowRange) - 1);
        for (int row = boss.row; row <= lastRow; ++row)
            for (int col = low; col <= high; ++col) mark(row, col);
        if (boss.type == kArtilleryBoss) {
            auto cells = std::move(boss.bossTargets);
            boss.bossTargets.clear();
            std::vector<double> weights;
            weights.reserve(cells.size());
            for (const auto& [row, col] : cells) {
                const auto* item = gridItemAt(row, col);
                const double weight = plantAt(row, col) != nullptr ? action.firePlantWeight :
                    cartAt(row, col) != nullptr ? action.fireRailWeight :
                    item != nullptr && item->type.starts_with("powertile") ? action.fireTileWeight : action.fireEmptyWeight;
                weights.push_back(weight);
            }
            const auto count = std::uniform_int_distribution<int>(action.fireRocketMin, action.fireRocketMax)(bossRng_);
            for (int shot = 0; shot < count && !cells.empty(); ++shot) {
                const bool weighted = std::any_of(weights.begin(), weights.end(), [](double weight) { return weight > 0; });
                const auto index = weighted ?
                    std::discrete_distribution<std::size_t>(weights.begin(), weights.end())(bossRng_) :
                    std::uniform_int_distribution<std::size_t>(0, cells.size() - 1)(bossRng_);
                boss.bossTargets.push_back(cells[index]);
                cells.erase(cells.begin() + static_cast<std::ptrdiff_t>(index));
                weights.erase(weights.begin() + static_cast<std::ptrdiff_t>(index));
            }
        }
        return;
    }
    switch (action.skill) {
        case BossSkill::summon:
            return;
        case BossSkill::walk:
        case BossSkill::dive:
        case BossSkill::leap: {
            const bool vertical = action.skill != BossSkill::walk || chance(profile.verticalChance);
            std::vector<std::pair<int, int>> cells;
            const int forward = std::max(0, origin - (action.skill == BossSkill::leap ? 1 : 0));
            if (vertical) {
                for (const int row : {boss.row - 1, boss.row + 1}) {
                    if (inBounds(row, forward)) cells.emplace_back(row, forward);
                }
            }
            if (cells.empty()) {
                const auto& placement = bossPick_.placement != nullptr ? *bossPick_.placement : bossDefinition_->spawn;
                const int anchor = std::clamp(placement.gridX, 0, cols_ - 1);
                if (origin > std::max(0, anchor - 2)) cells.emplace_back(boss.row, origin - 1);
                if (origin < std::min(cols_ - 1, anchor + 1)) cells.emplace_back(boss.row, origin + 1);
            }
            if (cells.empty()) { lane(); return; }
            std::shuffle(cells.begin(), cells.end(), bossRng_);
            if (chance(profile.targetPlantChance)) {
                std::stable_partition(cells.begin(), cells.end(), [&](const auto& cell) {
                    return plantAt(cell.first, cell.second) != nullptr;
                });
            }
            mark(cells.front().first, cells.front().second);
            return;
        }
        case BossSkill::ray:
            for (const auto& item : gridItems_) {
                if (item.alive && item.type == resonatorType) mark(item.row, item.col);
            }
            return;
        case BossSkill::seal:
            for (const auto& [row, col] : profile.fixedCells) {
                if (inBounds(row, col)) mark(row, col);
            }
            return;
        case BossSkill::glacier: {
            const int column = std::max(0, origin - 2);
            for (int row = 0; row < rows_; ++row) mark(row, column);
            return;
        }
        case BossSkill::supply:
            mark(boss.row, std::max(0, origin - 2));
            return;
        case BossSkill::orb: {
            const int tunnel = action.minColumn < 0 ? origin : std::min(cols_ - 1, action.minColumn);
            const int spawn = action.maxColumn < 0 ? origin : std::min(cols_ - 1, action.maxColumn);
            for (int step = 0; step < rows_ && static_cast<int>(boss.bossTargets.size()) < profile.countMax; ++step) {
                const int row = (boss.row + step) % rows_;
                if (gridItemAt(row, tunnel) == nullptr) mark(row, spawn);
            }
            return;
        }
        case BossSkill::dinosaur: {
            std::vector<int> allies(static_cast<std::size_t>(rows_), 0);
            for (const auto& entity : zombies_) {
                if (entity.alive && !entity.isBoss && inBounds(entity.row, 0)) {
                    ++allies[static_cast<std::size_t>(entity.row)];
                }
            }
            int row = boss.row;
            for (int index = 0; index < rows_; ++index) {
                if (allies[static_cast<std::size_t>(index)] > allies[static_cast<std::size_t>(row)]) row = index;
            }
            mark(row, std::clamp(origin + action.columnOffset, 0, cols_ - 1));
            return;
        }
        case BossSkill::fan:
            for (int row = std::max(0, boss.row - 1); row <= std::min(rows_ - 1, boss.row + 1); ++row)
                mark(row, origin);
            return;
        case BossSkill::gust:
        case BossSkill::freezeRow:
        case BossSkill::laneAttack:
        case BossSkill::rally:
            lane();
            return;
        default:
            break;
    }

    const int firstColumn = std::clamp(action.minColumn < 0 ? 0 : action.minColumn, 0, cols_ - 1);
    const int lastColumn = std::clamp(action.maxColumn < 0 ? cols_ - 1 : action.maxColumn, firstColumn, cols_ - 1);
    const int firstRow = std::clamp(action.minRow < 0 ? 0 : action.minRow, 0, rows_ - 1);
    const int lastRow = std::clamp(action.maxRow < 0 ? rows_ - 1 : action.maxRow, firstRow, rows_ - 1);
    const bool placesObject = action.skill == BossSkill::sandbag || action.skill == BossSkill::gridDrop ||
                              action.skill == BossSkill::resonator;
    const bool mustTargetPlant = action.skill == BossSkill::gridDrop && profile.targetPlantChance >= 1.0;
    std::vector<std::pair<int, int>> cells;
    for (int row = firstRow; row <= lastRow; ++row) {
        if (action.skill == BossSkill::burst && row != std::clamp(boss.row + profile.rowOffset, 0, rows_ - 1)) continue;
        for (int col = firstColumn; col <= lastColumn; ++col) {
            if (placesObject && (cartAt(row, col) != nullptr || gridItemAt(row, col) != nullptr)) continue;
            const auto* plant = plantAt(row, col);
            if (mustTargetPlant && plant == nullptr) continue;
            if (action.skill == BossSkill::gridDrop && plant != nullptr && !profile.displacePlants) continue;
            if (action.skill == BossSkill::burst && col > origin) continue;
            cells.emplace_back(row, col);
        }
    }
    std::shuffle(cells.begin(), cells.end(), bossRng_);
    if (action.skill == BossSkill::flare && chance(profile.targetPlantChance)) {
        std::stable_partition(cells.begin(), cells.end(), [&](const auto& cell) {
            const auto* plant = plantAt(cell.first, cell.second);
            return plant != nullptr && plant->type == "magnetshroom";
        });
    } else if (action.skill == BossSkill::burst || action.skill == BossSkill::undertow ||
               (action.skill == BossSkill::resonator && chance(profile.targetPlantChance))) {
        std::stable_partition(cells.begin(), cells.end(), [&](const auto& cell) {
            return plantAt(cell.first, cell.second) != nullptr;
        });
    }
    if (action.skill == BossSkill::undertow) {
        // Each wake hits a different lane before a lane is selected a second time.
        std::vector<bool> markedRows(static_cast<std::size_t>(rows_));
        for (const auto& cell : cells) {
            if (markedRows[static_cast<std::size_t>(cell.first)]) continue;
            boss.bossTargets.push_back(cell);
            markedRows[static_cast<std::size_t>(cell.first)] = true;
            if (static_cast<int>(boss.bossTargets.size()) >= profile.countMax) break;
        }
        return;
    }
    int count = std::uniform_int_distribution<int>(profile.countMin, std::max(profile.countMin, profile.countMax))(bossRng_);
    if (action.skill == BossSkill::gridDrop) {
        count = 0;
        for (const auto& item : profile.gridDrops) count += item.count;
    }
    const auto size = std::min(cells.size(), static_cast<std::size_t>(count));
    boss.bossTargets.assign(cells.begin(), cells.begin() + static_cast<std::ptrdiff_t>(size));
}

int World::resolveBossBoardSkill(ZombieEntity& boss, const BossStageAction& action) {
    const auto& profile = action.board;
    int affected = 0;
    const auto freeze = [&](PlantEntity& plant, double seconds) {
        plant.frozenUntil = std::max(plant.frozenUntil, tick_ + effectTicks(seconds));
    };
    const auto hitCell = [&](int row, int col, double damage) {
        auto* plant = plantAt(row, col);
        if (plant == nullptr) return 0;
        damagePlant(plant->id, damage);
        return 1;
    };
    const auto place = [&](const std::string& type, int row, int col) {
        return !type.empty() && cartAt(row, col) == nullptr && addGridItem(type, row, col) != 0;
    };
    switch (action.skill) {
        case BossSkill::supply:
            for (const auto& [row, col] : boss.bossTargets) {
                const double x = centerOf(col);
                if (plantFoodCapacity() > 0 && plantFoodPickups_.size() < 8) {
                    dropPlantFood(row, x);
                    ++affected;
                } else if (spawnSun(x, row, 75) != 0) {
                    ++affected;
                }
            }
            break;
        case BossSkill::gridDrop: {
            std::size_t index = 0;
            for (const auto& item : profile.gridDrops) {
                for (int count = 0; count < item.count && index < boss.bossTargets.size(); ++count) {
                    const auto [row, col] = boss.bossTargets[index++];
                    if (profile.displacePlants) affected += hitCell(row, col, tuning::kBossFireDamage);
                    if (place(item.type, row, col)) ++affected;
                }
            }
            break;
        }
        case BossSkill::sandbag:
            for (const auto& [row, col] : boss.bossTargets) {
                affected += hitCell(row, col, boardHit);
                if (place("boss_sandbag", row, col)) ++affected;
            }
            break;
        case BossSkill::resonator:
            for (const auto& [row, col] : boss.bossTargets) {
                affected += hitCell(row, col, tuning::kBossFireDamage);
                if (place(resonatorType, row, col)) ++affected;
            }
            break;
        case BossSkill::ray:
            for (const auto& [row, col] : boss.bossTargets) {
                auto* speaker = gridItemAt(row, col);
                if (speaker == nullptr || speaker->type != resonatorType) continue;
                for (auto& plant : plants_) {
                    if (!plant.alive || plant.row != row || plant.col >= col) continue;
                    damagePlant(plant.id, boardHit * 2.0);
                    ++affected;
                }
                damageGridItem(*speaker, speaker->hp);
                ++affected;
            }
            break;
        case BossSkill::seal:
            for (const auto& [row, col] : boss.bossTargets) {
                if (place(profile.sourceId, row, col)) ++affected;
                for (auto& plant : plants_) {
                    if (!plant.alive || std::abs(plant.row - row) > 1 || std::abs(plant.col - col) > 1) continue;
                    freeze(plant, 2.0);
                    ++affected;
                }
            }
            break;
        case BossSkill::glacier:
            for (const auto& [row, col] : boss.bossTargets) {
                if (auto* plant = plantAt(row, col); plant != nullptr) {
                    freeze(*plant, profile.seconds);
                    ++affected;
                } else if (place("boss_ice_shard", row, col)) {
                    ++affected;
                }
            }
            break;
        case BossSkill::walk:
        case BossSkill::dive:
        case BossSkill::leap:
            for (const auto& [row, col] : boss.bossTargets) {
                if (row != boss.row || col != static_cast<int>(boss.x)) ++affected;
                boss.row = row;
                boss.x = centerOf(col);
                const double damage = action.skill == BossSkill::walk ? pulseHit :
                                      action.skill == BossSkill::dive ? boardHit * 2.0 :
                                      std::clamp(profile.strength, 75.0, 300.0);
                affected += hitCell(row, col, damage);
            }
            break;
        case BossSkill::flare: {
            for (const auto& [row, col] : boss.bossTargets)
                affected += hitCell(row, col, 15.0 * std::max(1.0, profile.seconds));
            const auto* imp = catalog_.rules ? catalog_.rules->findZombie("dark_imp_dragon") : nullptr;
            if (imp != nullptr && !boss.bossTargets.empty()) {
                const int count = std::uniform_int_distribution<int>(action.summonMin,
                    std::max(action.summonMin, action.summonMax))(bossRng_);
                for (int i = 0; i < count; ++i) {
                    const auto [row, col] = boss.bossTargets[static_cast<std::size_t>(i) % boss.bossTargets.size()];
                    queueSpawnerZombie("boss", imp->id, row, centerOf(col), 0.15 * i, 0.65);
                    ++affected;
                }
            }
            break;
        }
        case BossSkill::fan:
        case BossSkill::gust: {
            const int direction = action.skill == BossSkill::fan ? 1 : -1;
            const int distance = action.skill == BossSkill::fan
                                     ? (profile.seconds >= 4.0 && profile.strength <= 0.1 ? 2 : 1)
                                     : std::clamp(static_cast<int>(action.castSeconds * profile.strength), 1, 3);
            const int low = std::max(0, action.minColumn);
            const int high = action.maxColumn < 0 ? cols_ - 1 : std::min(cols_ - 1, action.maxColumn);
            for (const auto& [row, origin] : boss.bossTargets) {
                for (int index = 0; index <= high - low; ++index) {
                    const int col = direction > 0 ? high - index : low + index;
                    if (direction > 0 && col >= origin) continue;
                    auto* plant = plantAt(row, col);
                    if (plant == nullptr || cartAt(row, col) != nullptr || plant->stackDepth > 0) continue;
                    int destination = col;
                    for (int step = 0; step < distance; ++step) {
                        const int next = destination + direction;
                        if (!inBounds(row, next) || plantAt(row, next) != nullptr ||
                            gridItemAt(row, next) != nullptr || cartAt(row, next) != nullptr) break;
                        if (direction > 0 && next >= origin) break;
                        destination = next;
                    }
                    if (destination == col) continue;
                    plant->col = destination;
                    ++affected;
                }
            }
            break;
        }
        case BossSkill::burst: {
            const double damage = profile.strength * 2.0 /
                                  std::max(1.0, static_cast<double>(boss.bossTargets.size()));
            for (const auto& [row, col] : boss.bossTargets) affected += hitCell(row, col, damage);
            break;
        }
        case BossSkill::rally:
            for (auto& zombie : zombies_) {
                if (!zombie.alive || zombie.isBoss) continue;
                zombie.bossRallyUntil = std::max(zombie.bossRallyUntil, tick_ + effectTicks(profile.seconds));
                ++affected;
            }
            break;
        case BossSkill::orb: {
            if (action.zombieTypes.empty()) break;
            std::discrete_distribution<std::size_t> choice(action.zombieWeights.begin(), action.zombieWeights.end());
            for (const auto& [row, col] : boss.bossTargets) {
                const auto& type = action.zombieTypes[choice(bossRng_)];
                for (auto& plant : plants_) {
                    if (!plant.alive || plant.row != row || plant.col > col) continue;
                    if (type.find("ice") != std::string::npos) freeze(plant, 2.5);
                    else damagePlant(plant.id, pulseHit);
                    ++affected;
                }
                event("boss_orb_pulse", Json{{"type", type}, {"row", row}, {"column", col}});
            }
            break;
        }
        case BossSkill::undertow:
            for (const auto& [row, col] : boss.bossTargets) {
                for (auto& plant : plants_) {
                    if (!plant.alive || plant.row != row || std::abs(plant.col - col) > 1) continue;
                    freeze(plant, 0.9);
                    damagePlant(plant.id, pulseHit);
                    ++affected;
                }
            }
            break;
        case BossSkill::dinosaur:
            for (const auto& [row, col] : boss.bossTargets) {
                for (auto& zombie : zombies_) {
                    if (!zombie.alive || zombie.isBoss || zombie.airborne(tick_) || zombie.row != row) continue;
                    zombie.x = std::max(0.0, zombie.x - 0.75);
                    ++affected;
                }
                event("boss_dino_support", Json{{"creature", profile.sourceId}, {"row", row}, {"column", col}});
            }
            break;
        default:
            break;
    }
    return affected;
}

} // namespace pvz::engine
