#include "elements.hpp"
#include "plantfood.hpp"
#include <fstream>
#include <stdexcept>

namespace pvz::engine {

const ElementRules& ElementRules::shared() {
    static const ElementRules rules = [] {
        const auto path = generatedDir() / "elements.json";
        std::ifstream input(path);
        if (!input) throw std::runtime_error("element rules: " + pathUtf8(path) + ": cannot open");
        try {
            Json document;
            input >> document;
            if (document.value("marker", std::string{}) != "elements-authored-v1") {
                throw std::runtime_error("unknown element table format");
            }
            ElementRules loaded;
            for (const auto& row : document.at("elements")) {
                loaded.durations_.emplace(row.at("id").get<std::string>(), row.at("attachSeconds").get<double>());
            }
            for (const auto& row : document.at("reactions")) {
                loaded.reactions_.push_back(ElementReaction{
                    row.at("a").get<std::string>(), row.at("b").get<std::string>(), row.at("name_zh").get<std::string>(),
                    row.at("mult").get<double>(), row.at("clear").get<std::vector<std::string>>(),
                    row.value("directional", Json::object()), row.at("effects")});
            }
            return loaded;
        } catch (const std::exception& error) {
            throw std::runtime_error("element rules: " + pathUtf8(path) + ": " + error.what());
        }
    }();
    return rules;
}

double ElementRules::attachmentSeconds(std::string_view element) const {
    const auto found = durations_.find(element);
    return found == durations_.end() ? 0.0 : found->second;
}

const ElementReaction* ElementRules::reaction(std::string_view attack, std::string_view attached) const {
    for (const auto& reaction : reactions_) {
        if ((attack == reaction.first && attached == reaction.second) ||
            (attack == reaction.second && attached == reaction.first)) return &reaction;
    }
    return nullptr;
}

std::string ElementRules::plantElement(std::string_view type, const PlantDefinition* definition) const {
    if (definition != nullptr && definition->raw.is_object()) {
        const auto entry = definition->raw.find("element");
        if (entry != definition->raw.end() && entry->is_string()) {
            const auto element = entry->get<std::string>();
            if (!element.empty()) return attachmentSeconds(element) > 0 ? element : std::string{};
        }
    }
    // Defaults follow DEFAULT_PLANT_ELEMENT in the authored Python runtime.
    static const std::map<std::string_view, std::string_view> defaults{
        {"snowpea", "ice"}, {"wintermelon", "ice"}, {"winter_melon", "ice"}, {"iceshroom", "ice"},
        {"ice_shroom", "ice"}, {"iceberg_lettuce", "ice"}, {"iceburg", "ice"},
        {"jalapeno", "fire"}, {"cherry_bomb", "fire"}, {"cherrybomb", "fire"}, {"torchwood", "fire"},
        {"cattail", "water"}, {"bloomerang", "wind"}, {"blover", "wind"},
        {"magnifyinggrass", "thunder"}, {"magnifying_grass", "thunder"}
    };
    const auto found = defaults.find(type);
    return found == defaults.end() ? std::string{} : std::string(found->second);
}

} // namespace pvz::engine
