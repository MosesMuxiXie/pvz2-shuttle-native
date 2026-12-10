#pragma once

#include "catalog.hpp"
#include "progress.hpp"

#include <iosfwd>
#include <string>

namespace pvz {

// A step-driven local session. The supplied progress stays read-only.
void runPlaytest(const Catalog& catalog, const std::string& levelId, const Progress& progress,
                 std::istream& input, std::ostream& output);

} // namespace pvz
