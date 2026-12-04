#pragma once
#include "../catalog.hpp"
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace pvz::engine {

struct ElementReaction {
    std::string first, second, name;
    double multiplier = 1.0;
    std::vector<std::string> clear;
    Json directional, effects;
};

/// Authored reactions and attachment durations from the optional elements table.
class ElementRules {
  public:
    static const ElementRules& shared();
    double attachmentSeconds(std::string_view element) const;
    const ElementReaction* reaction(std::string_view attack, std::string_view attached) const;
    std::string plantElement(std::string_view type, const PlantDefinition* definition) const;

  private:
    std::map<std::string, double, std::less<>> durations_;
    std::vector<ElementReaction> reactions_;
};

} // namespace pvz::engine
