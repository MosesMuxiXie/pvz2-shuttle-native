#pragma once

#include "catalog.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string_view>
#include <utility>

namespace shuttle {

// SunProducer50 Amount in the shipped packages: every sky sun pays this much.
inline constexpr int shippedSkySunValue = 50;

class Battle {
public:
    static constexpr int rows = kEngineBoardRows;
    static constexpr int columns = kEngineBoardColumns;
    static constexpr int ticksPerSecond = 60;

    enum class Phase { choosing, playing, won, lost };
    enum class PlantKind { producer, shooter, blocker, mine, lobber, spike, boomerang, instant, chomper, fumer, support };

    struct PlantfoodAbility {
        int sunCount{}, sunValue{}, projectiles{}, duration{}, duplicates{}, duplicateFlight{};
        // Frames the shooter waits before its first plant-food pea (PF_on). Zero keeps
        // the burst starting on the same frame as the ability.
        int delayTicks{};
        int duplicateStart{}, duplicateArm{}, foodDuration{};
        std::vector<int> sunTicks;
        double projectileDamage{}, shieldHealth{}, blastRadius{};
        std::vector<std::pair<int, int>> plantingRanges;
    };

    struct Card {
        std::string id;
        std::string name;
        PlantKind kind;
        int cost;
        double hp;
        double damage;
        int recharge;
        int interval;
        int sunValue;
        int availableAt{};
        bool selected{};
        std::optional<PlantfoodAbility> plantfood;
        double splash{};
        std::vector<int> lanes{0};   // Row offsets this shooter covers.
        int shots{1};                // Peas per volley.
        int burstInterval{12};       // Frames between the peas of one volley.
        bool pierce{};               // Keeps flying after a hit.
        double slowFactor{1.0};      // Below one chills what it hits.
        double fireMultiplier{};     // Support plants: 0 means not a torch.
        bool blocksLob{};            // Support plants that stop lobbed shots.
        int intervalMax{};           // Upper bound when production has a range.
    };
    struct Plant {
        int card, row, col;
        double hp;
        int actionAt;
        double armor{};
        int foodShots{}, foodSuns{}, foodWarmup{}, foodStartedAt{}, foodEndsAt{};
        int burstLeft{}, burstAt{};
        int duplicateAt{}, landingAt{}, flightFromRow{}, flightFromCol{};
    int cart{-1};  // Index of the minecart carrying this plant, -1 when rooted.
        std::uint64_t instanceId{};
    };
    struct Zombie {
        int row;
        double x, hp, speed, eat;
        bool armored;
        std::string type;
        int id{};
        std::size_t wave{};
        bool carriesPlantfood{};
        // Chill state: a snow pea sets the factor and the frame it ends on.
        double slowFactor{1.0};
        int slowUntil{};
    };
    struct Shot {
        int row;
        double x;
        double damage;
        bool plantfood{};
        bool lob{};
        int landingAt{};
        int targetId{};
        bool boomerang{};
        bool returning{};
        bool fire{};
        double startX{};
        std::vector<int> struck;
        int dir{1};
        bool pierce{};
        double slow{1.0};
        // True for anything a plant threw. Umbrellas only stop enemy lobs.
        bool friendly{};
    };
    struct Sun { int row; int col; int value; int expiresAt; };
    struct Plantfood { int row; int col; };
    struct Mower { enum State { ready, rolling, spent } state = ready; double x{}; };
    // A minecart runs laps on one rail row: it rolls right when a zombie gets
    // close, crushes what it passes, then waits back at the start of the rail.
    struct Minecart {
        int row;                 // Row the cart currently covers, for drawing and hits.
        double x{};              // Column centre.
        bool rolling{};
        int readyAt{};
        int col{};               // Rail column the cart rides.
        double y{};              // Position along the rail, in rows.
        int railStart{}, railEnd{};
        int dir{1};
    };
    // A Zomboss standing on its reserved columns: phases come from the shipped
    // ZombossMech props, summons from the drop/wave actions of each phase.
    struct Boss {
        int id{};  // Shares the zombie id space so targeting stays unambiguous.
        int row{};
        double x{};
        double hp{};
        std::size_t stage{};
        bool active{};
        bool defeated{};
        int nextActionAt{};
    };
    // Vasebreaker hides either a seed or a zombie under each vase. The layout
    // comes from the level's extra.vases, so no counts are invented here.
    struct Vase {
        int row{}, col{};
        std::string plant;
        std::string zombie;
        std::string collect;   // plantfood or sun, for a collectable vase
        std::string origin;    // ship name when the engine had to stand in
        bool broken{};
        double hp{}, speed{}, eat{};
        bool armored{};
    };

    using EventSink = std::function<void(const nlohmann::json&)>;
    explicit Battle(const Catalog& catalog, const LevelDefinition& level, std::uint32_t seed = 1,
                    EventSink sink = {});
    // Answers whether the board admits a plant on this square: bounds, existing
    // plants, unopened vases and the Zomboss's reserved columns. Sun, deck and
    // recharge are deliberately excluded so clones and seeds share one rule.
    [[nodiscard]] bool isPlantCellAvailable(int row, int col) const;
    // Answers whether the player may pick this card up right now: an already
    // selected card, or a card the board handed out for free. Picking does not
    // spend the free copy; only a successful planting does.
    [[nodiscard]] bool canSelectCard(int card) const;
    bool toggleCard(int card);
    bool start();
    bool plant(int card, int row, int col);
    bool shovel(int row, int col);
    bool collectSun(int row, int col);
    bool collectPlantfood(int row, int col);
    bool usePlantfood(int row, int col);
    bool breakVase(int row, int col);

    // Moves a waiting cart one rail row up or down, carrying whatever it holds.
    // Returns false for an out-of-range, rolling, or out-of-rail request.
    bool moveMinecart(int index, int direction);
    void step();

    [[nodiscard]] Phase phase() const { return phase_; }
    [[nodiscard]] int sun() const { return sun_; }
    [[nodiscard]] int tick() const { return tick_; }
    [[nodiscard]] std::size_t wavesStarted() const { return wavesStarted_; }
    [[nodiscard]] std::size_t waveCount() const { return waves_.size(); }
    [[nodiscard]] bool flagWarning() const { return flagWarning_; }
    [[nodiscard]] int plantfood() const { return plantfood_; }
    [[nodiscard]] const auto& cards() const { return cards_; }
    [[nodiscard]] const auto& plants() const { return plants_; }
    [[nodiscard]] const auto& zombies() const { return zombies_; }
    [[nodiscard]] const auto& shots() const { return shots_; }
    [[nodiscard]] const auto& suns() const { return suns_; }
    [[nodiscard]] const auto& plantfoodDrops() const { return plantfoodDrops_; }
    [[nodiscard]] const auto& mowers() const { return mowers_; }
    [[nodiscard]] const auto& minecarts() const { return minecarts_; }
    [[nodiscard]] const auto& vases() const { return vases_; }
    [[nodiscard]] const Boss& boss() const { return boss_; }
    [[nodiscard]] bool hasBoss() const { return bossDefinition_ != nullptr; }

private:
    struct Wave { int delay; bool flag; std::vector<Zombie> zombies; };
    struct WaveTiming { double jitter{}, healthMin{}, healthMax{}; int minimumGap{}, warning{}; };

    template <typename Describe>
    void emit(std::string_view name, Describe describe) const {
        if (sink_) {
            auto event = describe();
            event["event"] = std::string(name);
            event["tick"] = tick_;
            sink_(event);
        }
    }

    double sample(double minimum, double maximum);
    void addSun(int row, int col, int value, const char* source);
    void updateWaves();
    void finish(Phase phase);
    void damageZombie(Zombie& zombie, double amount, const char* source);
    void updatePlantfood(Plant& plant, const Card& card, std::vector<Plant>& spawned);
    void spawnMineClones(const Plant& source, const PlantfoodAbility& ability, std::vector<Plant>& spawned);
    void updatePlants();
    void updateShots();
    void updateZombies();
    void updateMowers();
    void updateMinecarts();
    void updateBoss();
    void flushPendingShots();
    void summonBossZombies(const BossSummon& summon);
    void flushPendingSummons();
    void damageBoss(double amount, const char* source);
    // True when the standing Zomboss occupies `row` and its hit box overlaps
    // [low, high]. Every damage path funnels through this so a projectile cannot
    // silently miss the only target a boss level has.
    [[nodiscard]] bool bossWithin(int row, double low, double high, double rowSlack = 0.0) const;
    [[nodiscard]] static std::string resolveZombieType(const Catalog& catalog, const std::string& shipped,
                                                       const std::string& levelId);

    std::mt19937 random_;
    EventSink sink_;
    WaveTiming waveTiming_;
    std::vector<Wave> waves_;
    std::vector<Card> cards_;
    std::vector<Plant> plants_;
    std::vector<Zombie> zombies_;
    std::vector<Shot> shots_;
    // A volley is scheduled, not teleported: every pea leaves the muzzle on its
    // own tick so a gatling's spacing is observable.
    struct PendingShot {
        int at{};
        Shot shot;
        std::uint64_t sourceId{};
    };
    std::vector<PendingShot> pendingShots_;
    std::vector<Sun> suns_;
    std::vector<Plantfood> plantfoodDrops_;
    std::array<Mower, rows> mowers_{};
    std::vector<Minecart> minecarts_;
    struct PendingSummon { int at{}; std::string type; int row{}; double x{}; };
    std::vector<PendingSummon> pendingSummons_;
    std::vector<Vase> vases_;
    std::shared_ptr<const BossDefinition> bossDefinition_;
    Boss boss_;
    std::string levelId_;
    std::map<std::string, Zombie> bossTemplates_;
    std::map<std::string, std::string> bossZombieAlias_;
    std::map<std::string, int> freeSeeds_;
    // Borrowed for the battle's lifetime: a vase can hand out a seed whose plant
    // is not in the level's deck, and that card can only be built from the
    // catalog. Every caller keeps its catalog alive for the whole battle.
    const Catalog* catalog_{};
    Phase phase_ = Phase::choosing;
    int seedBank_;
    int sun_;
    int tick_{};
    int nextSkySun_, scheduledSkySuns_{};
    double skySunBase_, skySunRange_, skySunIncrease_, skySunCap_;
    int skySunValue_{shippedSkySunValue};
    int nextWaveAt_{}, lastWaveAt_{}, plantfood_{};
    // Entities are numbered from one so a zero id always means "no target".
    int nextZombieId_{1};
    std::uint64_t nextPlantId_{1};
    double waveHealthThreshold_{};
    bool flagWarning_{};
    bool adaptiveTiming_{};
    bool vasebreaker_{};
    std::size_t wavesStarted_{};
};

}
