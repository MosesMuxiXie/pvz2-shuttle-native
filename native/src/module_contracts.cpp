// The authoritative list of module tags this client knows about. A capability
// declaration may describe what a tag does, but it can never promote itself:
// the handler, the activation and the consumed fields all come from here, and
// an unknown tag or a stronger status than the ceiling is a load error.

#include "module_contracts.hpp"

#include <array>

namespace shuttle {
namespace {

constexpr ContractRule unimplementedRule() {
    return ContractRule{std::string{}, {}, {}, ContractStatus::unimplemented};
}

const std::map<std::string, ContractRule>& rules() {
    static const std::map<std::string, ContractRule> table = [] {
        std::map<std::string, ContractRule> result;
        result.emplace("apply_zombie_conditions_challenge_props", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("beghouled_arcade", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("beghouled_intro", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("beghouled_preset", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("beghouled_seed_bank", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("beghouled_zombie_spawner", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("big_trouble_little_zombie_minigame", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("bonus_challenge", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("boosterama", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("boss_icon", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("bowling_minigame", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("branch_battle_seed_bank", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("camel_minigame", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("cannon_minigame", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("capitalist", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("chinese_garden_bridge", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("column_minigame", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("conveyor_seed_bank", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("cowboy_minigame", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("crazy_olaf_test", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("danger_room", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("danger_room_level_intro", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("death_explosion_mini_game", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("destroy_grid_items_challenge_props", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("disable_fusion_level", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("disable_skip_level", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("egypt_stage", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("eighties_stage", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("element_reaction", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("general_zombie", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("glacier", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("gravestone", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("happiness_syntax_wave_action_props", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("heian_wind", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("initial_grid_item", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("initial_plant", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("initial_zombie", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("intro_cinema", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("invisighoul_minigame", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("jam_zombies", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("joust_game", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("joust_point_of_loss", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("last_stand_minigame", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("lawn_mower", ContractRule{"Battle::updateMowers", {"a zombie reaches column zero with a ready mower"}, {}, ContractStatus::implemented});
        result.emplace("level_difficulty_scaling", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("level_escalation", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("level_mutator_max_sun_props", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("level_of_the_day", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("level_of_the_day_intro", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("level_scoring", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("level_song_override", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("loot_override", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("magnifying_grass_tutorial_intro", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("mausoleum_tunnel", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("minigame_whack_a_zombie", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("mold_colony_challenge_props", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("ocean_filter", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("p_v_z1_passage", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("padded_room", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("perk_handler", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("pickup_collectable_tutorial", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("pirate_cannon_tutorial", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("pirate_plank", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("plant_cooldown_modifier", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("plantfood_purchase_tutorial_intro", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("plantfood_tutorial_intro", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("power_tile", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("power_tile_intro", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("protect_the_plant", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("railcart", ContractRule{"Battle::updateMinecarts", {"rail levels"}, {"Railcarts", "Rails", "RailcarType"}, ContractStatus::partial});
        result.emplace("raining_seeds", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("random_bridge", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("security_gourd", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("seed_bank", ContractRule{"Battle::makeCard/plant", {"always, during choosing and planting"}, {"SeedPackets", "StartingSun", "SeedBankSlots"}, ContractStatus::implemented});
        result.emplace("seeing_stars", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("simple_zombie_spawner", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("six_lane", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("spawn_gravestone_zombies_on_flag_waves", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("spawn_zombies_from_grid_item_spawner_props", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("sprout_override", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("sprout_planting_minigame", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("standard_level_intro", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("star_challenge", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("star_challenge_beat_the_level_props", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("star_challenge_kill_zombies_in_time_props", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("star_challenge_level_timer", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("star_challenge_save_mowers_props", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("star_challenge_simultaneous_plants_props", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("star_challenge_zombie_distance_props", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("sun_bomb", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("sun_dropper", ContractRule{"Battle::step (sky sun)", {"declared dropper module; night levels keep the sky disabled"}, {"InitialSunDropDelay", "SunCountdownBase", "SunCountdownRange", "SunCountdownIncreasePerSun", "SunCountdownMax"}, ContractStatus::implemented});
        result.emplace("symmetry_bond", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("tide", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("tutorial_level1", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("tutorial_level2", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("tutorial_level4", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("tutorial_level_mines", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("tutorial_peashooter_death", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("unrestricted_fusion_level", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("vase_breaker_arcade", ContractRule{"Battle (vasebreaker mode)", {"arcade vasebreaker"}, {"LevelPack", "EndlessLevel"}, ContractStatus::partial});
        result.emplace("vase_breaker_endless", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("vase_breaker_preset", ContractRule{"Battle::breakVase", {"vasebreaker levels with a layout overlay"}, {"Vases", "MinColumnIndex", "MaxColumnIndex", "GridSquareExcludelist"}, ContractStatus::partial});
        result.emplace("wave_distributor", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("wave_duplicator", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("wave_manager", ContractRule{"", {"always while playing"}, {"Waves", "WaveCount", "FlagWaveInterval", "WaveSpendingPoints", "WaveSpendingPointIncrement"}, ContractStatus::data_only});
        result.emplace("zombie_death_seed_drop", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("zombie_modifier", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("zombie_potion", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("zombie_resistances", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("zombies_ate_your_brains", ContractRule{"Battle::updateZombies/finish", {"loss condition"}, {}, ContractStatus::implemented});
        result.emplace("zombies_dead_win_con", ContractRule{"Battle::step (objective gate)", {"win condition, now gated by boss and hidden vases"}, {}, ContractStatus::implemented});
        result.emplace("zomboss_battle", ContractRule{"Battle::updateBoss/summonBossZombies", {"boss levels"}, {"ZombossMechType", "ZombossSpawnGridPosition", "ReservedColumnCount", "Stages", "Actions"}, ContractStatus::partial});
        result.emplace("zomboss_battle_intro", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("zomboss_rift_battle", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        result.emplace("zomboss_rift_point_of_loss", ContractRule{"", {}, {}, ContractStatus::unimplemented});
        return result;
    }();
    return table;
}

}  // namespace

const std::map<std::string, ContractRule>& contractRules() { return rules(); }

ContractStatus parseContractStatus(const std::string& value) {
    if (value == "implemented") return ContractStatus::implemented;
    if (value == "partial") return ContractStatus::partial;
    if (value == "data_only") return ContractStatus::data_only;
    if (value == "unimplemented") return ContractStatus::unimplemented;
    throw std::runtime_error("unknown contract status '" + value + "'");
}

bool statusWithin(ContractStatus value, ContractStatus ceiling) {
    return static_cast<int>(value) <= static_cast<int>(ceiling);
}

}  // namespace shuttle
