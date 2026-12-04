#include "battle_view.hpp"
#include "actor_view.hpp"
#include "actor_motion.hpp"
#include "dedicated_art.hpp"
#include "portrait_atlas.hpp"
#include "projectile_art.hpp"
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
namespace fs = std::filesystem;

static void checkActorMotionProfiles() {
    using namespace pvz;
    using enum ActorMotionStyle;
    const auto inspect = [](bool plant, std::string_view id, std::string_view family = {}) {
        return actorMotionProfile(plant, id, family);
    };
    if (inspect(true, "peashooter").style != snap || inspect(true, "applemortar").style != lob ||
        inspect(true, "aloes").style != bloom || inspect(true, "wallnut").style != brace ||
        inspect(true, "chomper").style != biter || inspect(false, "atlantis").style != stride ||
        inspect(false, "future_gargantuar").style != heavy ||
        inspect(false, "zombotany_lotusshooter").style != ranged)
        throw std::runtime_error("motion profiles lost distinct actor roles");
    const auto pea = inspect(true, "peashooter");
    const auto apple = inspect(true, "applemortar");
    const auto peaIdle = ActorMotion(pea, .45f, 0, false).offset(.6f, .24f, .53f);
    const auto peaShot = ActorMotion(pea, .45f, .9f, false).offset(.6f, .24f, .53f);
    const auto appleIdle = ActorMotion(apple, .45f, 0, false).offset(.6f, .24f, .53f);
    const auto appleShot = ActorMotion(apple, .45f, .9f, false).offset(.6f, .24f, .53f);
    if (peaShot.x >= peaIdle.x - .045f || appleShot.y >= appleIdle.y - .035f)
        throw std::runtime_error("straight shot recoil and lob release lost their directions");
    const auto gait = ActorMotion(inspect(false, "atlantis"), .42f, .9f, true, .7f);
    const auto foot = gait.offset(.53f, 1.f, .53f);
    if (foot.x != 0 || foot.y != 0)
        throw std::runtime_error("actor motion moved the planted anchor");
    if (inspect(false, "atlantis").phase == inspect(false, "egypt_basic").phase)
        throw std::runtime_error("fallback actors are locked to the same gait phase");
    const auto dropped = equipmentFall(0, false);
    const auto metal = equipmentFall(.6f, true);
    const auto light = equipmentFall(.6f, false);
    if (dropped.x != 0 || dropped.y != 0 || dropped.angle != 0 || metal.x >= light.x ||
        metal.y <= light.y || metal.angle >= light.angle)
        throw std::runtime_error("equipment needs a stable release point and material-specific fall");
}

static void checkProjectileArtRoles() {
    using namespace pvz;
    using enum ProjectileArtStyle;
    if (projectileArtStyle("Pea", "", false) != seed ||
        projectileArtStyle("WinterMelon", "ice", true) != pelt ||
        projectileArtStyle("IcePea", "ice", false) != crystal ||
        projectileArtStyle("LotusProjectile", "water", false) != drop ||
        projectileArtStyle("Lightning", "thunder", false) != spark ||
        projectileArtStyle("FirePea", "fire", false) != ember ||
        projectileArtStyle("Breath", "wind", false) != gust)
        throw std::runtime_error("projectiles with distinct payloads lost their visual silhouettes");
}

static void checkIllustrationMotion(const fs::path& content) {
    pvz::sdl::Display display(true, "portrait motion");
    auto* renderer = display.renderer.get();
    pvz::PortraitAtlas atlas(renderer, content);
    const auto frame = [&](float seconds) {
        pvz::sdl::require(SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) && SDL_RenderClear(renderer),
                          "clear illustration fixture");
        pvz::ActorPose pose;
        pose.x = 130;
        pose.y = 180;
        pose.seconds = seconds;
        pvz::sdl::require(atlas.drawActor(true, "peashooter", pose, 140, 150), "draw atlas plant");
        return pvz::sdl::Surface(SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface);
    };
    const auto a = frame(0.3f);
    const auto b = frame(1.4f);
    pvz::sdl::require(bool(a) && bool(b), "read animated illustration frames");
    int movingPixels = 0;
    for (int y = 44; y < 185; ++y) {
        for (int x = 50; x < 210; ++x) {
            std::array<Uint8, 4> first{}, second{};
            pvz::sdl::require(SDL_ReadSurfacePixel(a.get(), x, y, &first[0], &first[1], &first[2], &first[3]) &&
                              SDL_ReadSurfacePixel(b.get(), x, y, &second[0], &second[1], &second[2], &second[3]),
                              "read illustration fixture");
            if (first == second) continue;
            if (y >= 175) throw std::runtime_error("plant contact pixels must stay planted during idle");
            ++movingPixels;
        }
    }
    if (movingPixels < 100) throw std::runtime_error("the atlas actor drew a rigid picture across two phases");

    const auto head = [&](float effort, bool flip) {
        pvz::ActorPose pose;
        pose.x = 130;
        pose.y = 180;
        pose.seconds = .43f;
        pose.flip = flip;
        pvz::ActorArtAnchors anchors{};
        pvz::sdl::require(atlas.drawActor(false, "atlantis_armor1", pose, 140, 150, 0, effort, false,
                                         0, {}, &anchors), "draw armored atlas fixture");
        return anchors.head;
    };
    const auto rest = head(0, false);
    const auto bite = head(.9f, false);
    const auto mirror = head(.9f, true);
    if (bite.x > rest.x - 3.f || std::abs(bite.x + mirror.x - 260.f) > .001f ||
        std::abs(bite.y - mirror.y) > .001f)
        throw std::runtime_error("the atlas head pin should follow attack deformation and mirroring");

    const auto dedicated = pvz::loadDedicatedArt(renderer, content);
    const std::array standalone{std::pair{true, "akee"}, std::pair{true, "aloes"},
                                std::pair{true, "applemortar"}, std::pair{false, "atlantis"},
                                std::pair{false, "modern_superfanimp"}};
    for (const auto& [plant, id] : standalone) {
        pvz::ActorPose pose;
        pose.x = 130;
        pose.y = 180;
        pose.seconds = .43f;
        pvz::sdl::require(pvz::drawDedicatedUnit(renderer, dedicated, plant, id, false, pose,
                                               140, 0, 150, 0, !plant, 0, true), "draw dedicated idle pose");
        pvz::sdl::require(pvz::drawDedicatedUnit(renderer, dedicated, plant, id, true, pose,
                                               140, 0, 150, .9f, false, 0, true), "draw dedicated action pose");
    }
}

static void checkTransparentAtlas(const fs::path& root) {
    pvz::sdl::Display display(true, "transparent actor atlas");
    const auto model = root / "fixture";
    fs::create_directories(model);
    std::ofstream(model / "skeleton.json") << R"({
        "armature":[{"name":"fixture","bone":[{"name":"root"}],
        "slot":[{"name":"body","parent":"root"}],
        "skin":[{"slot":[{"name":"body","display":[{"name":"tile"}]}]}]}]
    })";
    std::ofstream(model / "atlas.json") << R"({
        "imagePath":"texture.png","width":8,"height":8,
        "SubTexture":[{"name":"tile","x":0,"y":0,"width":8,"height":8}]
    })";
    pvz::sdl::Surface page(SDL_CreateSurface(8, 8, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    pvz::sdl::require(bool(page), "create atlas fixture");
    const auto atlas = pvz::pathUtf8(model / "texture.png");
    pvz::sdl::require(SDL_FillSurfaceRect(page.get(), nullptr, SDL_MapSurfaceRGBA(page.get(), 99, 43, 12, 0)),
                      "fill transparent atlas");
    pvz::sdl::require(IMG_SavePNG(page.get(), atlas.c_str()), "write transparent atlas");
    pvz::ActorPose pose;
    pose.model = "fixture";
    pose.x = 32;
    pose.y = 32;
    auto* renderer = display.renderer.get();
    pvz::AssetCache transparent(renderer, root);
    if (pvz::drawActor(renderer, transparent, pose) != 0)
        throw std::runtime_error("fully transparent atlas suppressed the actor fallback");

    const SDL_Rect visiblePatch{2, 2, 4, 4};
    pvz::sdl::require(SDL_FillSurfaceRect(page.get(), &visiblePatch,
                                         SDL_MapSurfaceRGBA(page.get(), 99, 43, 12, 128)),
                      "fill visible atlas patch");
    pvz::sdl::require(IMG_SavePNG(page.get(), atlas.c_str()), "write visible atlas");
    pvz::AssetCache visible(renderer, root);
    if (pvz::drawActor(renderer, visible, pose) != 1)
        throw std::runtime_error("partially transparent atlas lost its visible actor");
    pvz::sdl::Surface frame(SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface);
    pvz::sdl::require(bool(frame), "draw synthetic pivot fixture");
    Uint8 red = 0, green = 0, blue = 0, alpha = 0;
    pvz::sdl::require(SDL_ReadSurfacePixel(frame.get(), 32, 32, &red, &green, &blue, &alpha),
                      "read synthetic pivot pixel");
    if (red < 20)
        throw std::runtime_error("the center of a sprite without an explicit pivot missed its bone");
}

static void checkWideDeck(pvz::Catalog& catalog, const fs::path& root, const fs::path& assets) {
    pvz::PlayScriptOptions play;
    play.assetRoot = assets;
    play.seconds = 1;
    const auto normalPath = root / "hud-normal.png";
    play.snapshot = normalPath;
    const pvz::engine::Script script;
    pvz::runPlayScript(catalog, "frontyard_1", script, play);

    auto& deck = catalog.levels.at("frontyard_1").deck;
    if (deck.empty())
        throw std::runtime_error("wide-deck comparison needs a starting card");
    const auto first = deck.front();
    deck.resize(11, first);
    play.snapshot = root / "hud-wide-deck.png";
    pvz::runPlayScript(catalog, "frontyard_1", script, play);
    // Each scripted run calls SDL_Quit. Load both images afterwards so neither surface
    // can outlive the SDL pixel format cache it refers to.
    const pvz::sdl::Context comparison(true);
    pvz::sdl::Surface normal(IMG_Load(pvz::pathUtf8(normalPath).c_str()), SDL_DestroySurface);
    pvz::sdl::require(bool(normal), "read standard battle HUD");
    pvz::sdl::Surface wide(IMG_Load(pvz::pathUtf8(play.snapshot).c_str()), SDL_DestroySurface);
    pvz::sdl::require(bool(wide), "read wide-deck battle HUD");
    for (int y = 12; y < 96; y += 4) {
        for (int x = 748; x < 1246; x += 4) {
            std::array<Uint8, 4> a{}, b{};
            pvz::sdl::require(SDL_ReadSurfacePixel(normal.get(), x, y, &a[0], &a[1], &a[2], &a[3]) &&
                              SDL_ReadSurfacePixel(wide.get(), x, y, &b[0], &b[1], &b[2], &b[3]),
                              "sample battle HUD");
            if (a != b)
                throw std::runtime_error("11-card deck draws over wave text or battle controls");
        }
    }
}

static void checkSkySunDescent(const pvz::Catalog& catalog, const fs::path& root,
                               const fs::path& assets) {
    pvz::engine::World world(catalog, catalog.levels.at("frontyard_1"), 1);
    while (world.suns().empty() && world.tick() < 600 && !world.finished()) world.step();
    if (world.suns().empty() || world.suns().front().row != -1)
        throw std::runtime_error("the sky sun fixture did not spawn a sun");

    pvz::PlayScriptOptions play;
    play.assetRoot = assets;
    const pvz::engine::Script script;
    std::array<fs::path, 4> frames;
    constexpr std::array ages{0, 35, 125, 175};
    for (std::size_t i = 0; i < frames.size(); ++i) {
        frames[i] = root / ("sky-sun-" + std::to_string(ages[i]) + ".png");
        play.seconds = static_cast<double>(world.tick() + ages[i]) * pvz::engine::World::stepSeconds;
        play.snapshot = frames[i];
        const auto stats = pvz::runPlayScript(catalog, "frontyard_1", script, play);
        if (stats.value("suns", 0) != 1)
            throw std::runtime_error("each descent frame must contain one live sky sun");
    }

    const pvz::sdl::Context context(true);
    std::array<float, 4> centerY{};
    for (std::size_t i = 0; i < frames.size(); ++i) {
        pvz::sdl::Surface frame(IMG_Load(pvz::pathUtf8(frames[i]).c_str()), SDL_DestroySurface);
        pvz::sdl::require(bool(frame), "read sky sun frame");
        int pixels = 0;
        int totalY = 0;
        for (int y = 111; y < 655; y += 2)
            for (int x = 175; x < 1210; x += 2) {
                Uint8 r = 0, g = 0, b = 0, a = 0;
                pvz::sdl::require(SDL_ReadSurfacePixel(frame.get(), x, y, &r, &g, &b, &a), "sample sky sun frame");
                if (r != 255 || g != 211 || b != 66) continue;
                totalY += y;
                ++pixels;
            }
        if (pixels < 60) throw std::runtime_error("the fallback sky sun is not visible");
        centerY[i] = static_cast<float>(totalY) / static_cast<float>(pixels);
    }
    if (centerY[1] <= centerY[0] + 20 || centerY[2] <= centerY[1] + 20 ||
        std::abs(centerY[3] - centerY[2]) >= 3)
        throw std::runtime_error("sky sun must fall over battle ticks and settle on the lawn");
}

static void checkRiftBattleFrame(pvz::Catalog& catalog, const fs::path& root, const fs::path& assets) {
    auto& level = catalog.levels.at("mausoleum_40");
    level.waves.clear();
    pvz::BattleRunOptions run;
    run.assetRoot = assets;
    run.headless = true;
    run.world.mechanics = false;
    run.world.laneVariants = true;
    const auto earlySnapshot = root / "rift-battery-empty.png";
    run.autoPlaySeconds = 2;
    run.snapshot = earlySnapshot;
    pvz::runBattleLevel(catalog, level.id, run);
    run.autoPlaySeconds = 7;
    run.snapshot = root / "rift-battle.png";
    const auto battle = pvz::runBattleLevel(catalog, level.id, run);
    if (battle.status != "playing" || battle.attempt.tick < 360)
        throw std::runtime_error("Rift render fixture did not reach the active encounter");

    const pvz::sdl::Context context(true);
    pvz::sdl::Surface frame(IMG_Load(pvz::pathUtf8(run.snapshot).c_str()), SDL_DestroySurface);
    pvz::sdl::Surface early(IMG_Load(pvz::pathUtf8(earlySnapshot).c_str()), SDL_DestroySurface);
    pvz::sdl::require(bool(frame) && bool(early), "read Rift battle frames");
    const auto rgbAt = [](SDL_Surface* surface, int x, int y) {
        std::array<Uint8, 3> result{};
        Uint8 alpha = 0;
        pvz::sdl::require(SDL_ReadSurfacePixel(surface, x, y, &result[0], &result[1], &result[2], &alpha),
                          "sample Rift frame");
        return result;
    };
    if (rgbAt(frame.get(), 757, 106) != std::array<Uint8, 3>{247, 183, 100})
        throw std::runtime_error("the first segment of the Rift phase rail was missing");
    const std::array<Uint8, 3> gold{241, 193, 88};
    const std::array<Uint8, 3> sprout{148, 223, 133};
    int goldRow = -1;
    for (int y = 150; y < 350; ++y) {
        if (rgbAt(frame.get(), 29, y) == gold && rgbAt(frame.get(), 29, y + 40) == sprout) {
            goldRow = y;
            break;
        }
    }
    if (goldRow < 0)
        throw std::runtime_error("the Rift battery widget did not render the currency legend");
    bool charged = false;
    for (int y = goldRow + 15; y < goldRow + 35; ++y)
        for (int x = 87; x < 162; ++x)
            charged |= rgbAt(frame.get(), x, y) != rgbAt(early.get(), x, y);
    if (!charged)
        throw std::runtime_error("the Rift battery count did not change after the silver interval elapsed");
    const std::array<Uint8, 3> relay{125, 237, 207};
    int relayPixels = 0;
    for (int y = 200; y < 650; y += 2)
        for (int x = 380; x < 1180; x += 2)
            if (rgbAt(frame.get(), x, y) == relay) ++relayPixels;
    if (relayPixels < 20)
        throw std::runtime_error("the Rift boss did not paint its dedicated relay and joints");
}

int main(int argc, char** argv) {
    try {
        if (argc != 4)
            throw std::runtime_error("expected content directory, assets directory and temp root");
        const auto catalog = pvz::loadCatalog(fs::path(argv[1]));
        const fs::path assets = argv[2];
        const auto root = fs::path(argv[3]) / fs::path(u8"战斗 渲染") /
                          std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        fs::create_directories(root);
        checkActorMotionProfiles();
        checkProjectileArtRoles();
        checkIllustrationMotion(fs::path(argv[1]));
        checkTransparentAtlas(root);
        pvz::runBattlePreview(catalog, assets, true, root / "battle.bmp");
        auto* frame = SDL_LoadBMP(pvz::pathUtf8(root / "battle.bmp").c_str());
        if (frame == nullptr)
            throw std::runtime_error(SDL_GetError());
        const bool size = frame->w == 1280 && frame->h == 720;
        std::set<Uint32> colors;
        for (int y = 0; y < frame->h; y += 4)
            for (int x = 0; x < frame->w; x += 4) {
                Uint8 r = 0, g = 0, b = 0, a = 0;
                if (SDL_ReadSurfacePixel(frame, x, y, &r, &g, &b, &a))
                    colors.insert((static_cast<Uint32>(r) << 16) | (static_cast<Uint32>(g) << 8) | b);
            }
        SDL_DestroySurface(frame);
        if (!size)
            throw std::runtime_error("battle snapshot is not 1280x720");
        if (colors.size() < 400)
            throw std::runtime_error("battle snapshot looks blank: only " + std::to_string(colors.size()) +
                                     " sampled colours");
        bool rejected = false;
        try {
            pvz::runBattlePreview(catalog, assets / "missing", true);
        } catch (const std::exception& error) {
            rejected = std::string(error.what()).find("frontyard.png") != std::string::npos;
        }
        if (!rejected)
            throw std::runtime_error("missing lawn was not reported");

        const auto interfaceAssets = root / "interface-assets";
        fs::create_directories(interfaceAssets / "ui");
        fs::copy_file(assets / "ui/font_zh.ttc", interfaceAssets / "ui/font_zh.ttc",
                      fs::copy_options::overwrite_existing);
        const auto proceduralFrame = root / "procedural-battle.bmp";
        pvz::runBattlePreview(catalog, interfaceAssets, true, proceduralFrame);
        if (fs::file_size(proceduralFrame) <= 1000)
            throw std::runtime_error("the interface-only battle did not render a frame");
        checkSkySunDescent(catalog, root, interfaceAssets);

        // ---- S4.0: `--play-script` drives the same kernel end to end and captures a frame. ----
        const auto repo = fs::path(argv[1]).parent_path();
        pvz::CatalogOptions options;
        const auto packPath = repo / "native" / "generated" / "content.pack";
        if (fs::is_regular_file(packPath))
            options.contentPack = packPath;
        else
            std::cerr << "warning: " << pvz::pathUtf8(packPath) << " missing; the script run uses JSON "
                      << "parameters only\n";
        auto scriptCatalog = pvz::loadCatalog(fs::path(argv[1]), options);
        const auto script = pvz::engine::loadScript(repo / "native" / "tests" / "scripts" / "play_frontyard.json");
        pvz::PlayScriptOptions play;
        play.assetRoot = assets;
        play.snapshot = root / "play.png";
        play.seconds = 15;
        const auto stats = pvz::runPlayScript(scriptCatalog, "frontyard_1", script, play);
        pvz::BattleRunOptions prepared;
        prepared.assetRoot = assets;
        prepared.headless = true;
        prepared.chooseDeck = true;
        prepared.ownedPlants = {"cabbagepult"};
        prepared.snapshot = root / "battle-loadout.png";
        const auto pending = pvz::runBattleLevel(scriptCatalog, "frontyard_1", prepared);
        if (pending.status != "playing" || pending.attempt.tick != 0 ||
            !std::filesystem::is_regular_file(prepared.snapshot)) {
            throw std::runtime_error("prepared battle must show the loadout without advancing the world");
        }
        const auto number = [&stats](const char* key) {
            const auto it = stats.find(key);
            return it == stats.end() || !it->is_number() ? -1LL : it->get<long long>();
        };
        const std::string status = stats.value("status", std::string{});
        if (number("planted") < 3)
            throw std::runtime_error("play-script planted " + std::to_string(number("planted")) +
                                     ", expected at least 3");
        if (number("collected") < 1)
            throw std::runtime_error("play-script collected " + std::to_string(number("collected")) +
                                     " suns, expected at least 1");
        if (status != "playing" && status != "won" && status != "lost")
            throw std::runtime_error("play-script reported an unknown status: " + status);
        if (number("tick") < 600)
            throw std::runtime_error("play-script stopped at tick " + std::to_string(number("tick")) +
                                     ", expected at least 600");
        if (number("snapshotBytes") <= 0)
            throw std::runtime_error("play-script wrote no snapshot");
        // The script asks for a second sunflower 2 ticks after the first (card still cooling
        // down) and a wallnut with 0 sun: both must be reported as refused, not dropped.
        if (number("rejectedInputs") < 2)
            throw std::runtime_error("play-script silently dropped refusals: rejectedInputs=" +
                                     std::to_string(number("rejectedInputs")));
        auto* playFrame = IMG_Load(pvz::pathUtf8(root / "play.png").c_str());
        if (playFrame == nullptr)
            throw std::runtime_error(std::string("play-script snapshot: ") + SDL_GetError());
        const bool playSize = playFrame->w == 1280 && playFrame->h == 720;
        SDL_DestroySurface(playFrame);
        if (!playSize)
            throw std::runtime_error("play-script snapshot is not 1280x720");
        std::cout << "PASS battle render 1280x720 after 1800 ticks, sampledColours=" << colors.size()
                  << ", missing lawn diagnosed\n";
        std::cout << "PASS play-script frontyard_1 tick=" << number("tick") << " planted=" << number("planted")
                  << " collected=" << number("collected") << " status=" << status
                  << " hash=" << stats.value("hash", std::string{})
                  << " snapshotBytes=" << number("snapshotBytes") << "\n";
        checkWideDeck(scriptCatalog, root, assets);
        checkRiftBattleFrame(scriptCatalog, root, assets);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
