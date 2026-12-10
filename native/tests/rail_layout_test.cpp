#include "battle.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>

void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    try {
        require(argc == 2, "Expected content directory");
        auto catalog = shuttle::loadCatalog(std::filesystem::path(argv[1]));
        auto level = catalog.levels.at("frontyard_1");
        level.id = "authored-cart-probe";
        level.extra = nlohmann::json::object();
        catalog.railcarts[level.id] = catalog.railcarts.at("cowboy_12");
        shuttle::Battle authored(catalog, level, 1);
        require(authored.minecarts().size() == 7, "Authored layout was ignored without legacy minecart flag");
        require(authored.minecarts().at(0).col == 0, "Column zero cart was lost");
        level.extra["minecarts"] = nlohmann::json::array({0});
        catalog.railcarts[level.id] = {};
        shuttle::Battle empty(catalog, level, 1);
        require(empty.minecarts().empty(), "An authored empty layout invented fallback carts");
        std::cout << "authored layouts load without legacy flags; empty stays empty\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
