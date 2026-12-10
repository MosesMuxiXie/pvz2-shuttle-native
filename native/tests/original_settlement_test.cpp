// §4 settlement contract: a win on the original level lands in the save, a repeat
// submission is one key, a refused write changes nothing, and a retry starts over.

#include "battle.hpp"
#include "catalog.hpp"
#include "save.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
using shuttle::Battle;
using shuttle::Catalog;
using nlohmann::json;

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

json read(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    require(stream.good(), "cannot read " + path.string());
    return json::parse(stream);
}

const json* keys(const json& save) {
    if (!save.contains("completed") || !save.at("completed").is_array()) {
        return nullptr;
    }
    return &save.at("completed");
}

std::size_t count(const json& save, const std::string& key) {
    const json* list = keys(save);
    if (list == nullptr) {
        return 0;
    }
    std::size_t total = 0;
    for (const auto& item : *list) {
        if (item.is_string() && item.get<std::string>() == key) {
            ++total;
        }
    }
    return total;
}

fs::path fixture(const fs::path& root) {
    const auto dir = root / u8"settlement";
    std::error_code cleanup;
    fs::remove_all(dir, cleanup);
    fs::create_directories(dir);
    return dir;
}

// The level the build designs itself must settle like any other: the key is the
// level's own identity, and the same result submitted twice stays one record.
void checkSettlement(const Catalog& catalog, const fs::path& root) {
    const auto* level = catalog.findLevel("original_yard_1");
    require(level != nullptr, "the original sample level is missing from the catalog");
    require(level->original, "the sample level is not marked as first-party content");

    const auto dir = fixture(root);
    const auto save = dir / "native.json";
    const std::string key = level->world + ":" + std::to_string(level->index - 1);
    shuttle::recordBattleWin(save, level->world, level->index);
    require(count(read(save), key) == 1, "the win did not land under the level's own key");

    const auto before = read(save);
    shuttle::recordBattleWin(save, level->world, level->index);
    const auto after = read(save);
    require(before == after, "submitting the same win twice wrote a second record");

    // A retry starts from the level's initial state, not from the state that lost.
    Battle first(catalog, *level, 7);
    require(first.tick() == 0, "a battle does not begin at tick zero");
    const int openingSun = first.sun();
    for (int i = 0; i < 600; ++i) {
        first.step();
    }
    require(first.toggleCard(0), "the first card cannot be picked");
    require(first.start(), "the battle cannot be started");
    require(first.plant(0, 2, 0), "the sunflower cannot be planted");
    first.step();
    require(first.plants().size() == 1, "the retry fixture never planted anything");

    Battle retry(catalog, *level, 7);
    require(retry.tick() == 0 && retry.sun() == openingSun, "a retry did not restore the opening state");
    require(retry.plants().empty(), "a retry inherited plants from the previous attempt");
    require(retry.phase() == Battle::Phase::choosing, "a retry did not return to card selection");
}

// A save the process may not write must not pretend the win landed: the record stays
// byte-identical and the caller learns about it.
void checkRefusal(const Catalog& catalog, const fs::path& root) {
    const auto* level = catalog.findLevel("original_yard_1");
    require(level != nullptr, "the original sample level is missing from the catalog");
    const auto dir = fixture(root);
    const auto save = dir / "locked.json";
    std::ofstream(save) << json{{"version", 3}, {"completed", json::array()}, {"coins", 5}}.dump();
    const auto before = read(save);

    std::error_code ignored;
    fs::permissions(save, fs::perms::owner_read, fs::perm_options::replace, ignored);
    bool refused = false;
    try {
        shuttle::recordBattleWin(save, level->world, level->index);
    } catch (const std::exception&) {
        refused = true;
    }
    fs::permissions(save, fs::perms::owner_read | fs::perms::owner_write,
                    fs::perm_options::replace, ignored);
    require(refused, "a read-only save accepted a win");
    require(read(save) == before, "a refused write changed the save");
}


// §4 box 1: the sample level has to be winnable by ordinary play, and the win has to
// settle through the same save transaction an imported level uses.
void checkWin(const Catalog& catalog, const fs::path& root) {
    const auto* level = catalog.findLevel("original_yard_1");
    require(level != nullptr, "the original sample level is missing from the catalog");
    Battle battle(catalog, *level, 11);
    for (int card = 0; card < static_cast<int>(battle.cards().size()); ++card) {
        battle.toggleCard(card);
    }
    require(battle.start(), "the sample battle cannot be started");
    require(battle.plant(0, 0, 0), "the opening sunflower cannot be planted");

    int sunflowers = 1;
    int peashooters = 0;
    for (int tick = 0; tick < 240 * Battle::ticksPerSecond && battle.phase() == Battle::Phase::playing;
         ++tick) {
        // Shooters first: the opening bank covers them, and a lane without one is the
        // only way this sample can go wrong.
        if (peashooters < 3 && battle.sun() >= 100 && battle.plant(1, peashooters, 2)) {
            ++peashooters;
        } else if (sunflowers < 3 && battle.sun() >= 50 && battle.plant(0, sunflowers, 0)) {
            ++sunflowers;
        }
        battle.step();
    }
    if (battle.phase() != Battle::Phase::won) {
        std::cerr << "phase=" << static_cast<int>(battle.phase()) << " tick=" << battle.tick()
                  << " wave=" << battle.wavesStarted() << " sun=" << battle.sun()
                  << " plants=" << battle.plants().size() << " zombies=" << battle.zombies().size()
                  << "\n";
    }
    require(battle.phase() == Battle::Phase::won,
            "a three-peashooter script did not clear the sample level");

    const auto dir = fixture(root);
    const auto save = dir / "winner.json";
    shuttle::recordBattleWin(save, level->world, level->index);
    const std::string key = level->world + ":" + std::to_string(level->index - 1);
    require(count(read(save), key) == 1, "the sample win did not reach the save");
}

}  // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        require(argc == 3, "usage: original_settlement_test <content directory> <fixture root>");
        const Catalog catalog = shuttle::loadCatalog(fs::path(argv[1]));
        const fs::path root(argv[2]);
        checkSettlement(catalog, root);
        checkWin(catalog, root);
        checkRefusal(catalog, root);
        std::cout << "original_settlement ok\n";
    } catch (const std::exception& failure) {
        std::cerr << "original_settlement failed: " << failure.what() << '\n';
        return 1;
    }
    return 0;
}
