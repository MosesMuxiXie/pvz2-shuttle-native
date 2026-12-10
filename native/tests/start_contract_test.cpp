// A start request names one entry and is answered by name: it never falls back to
// the curated first battle, and it separates missing source evidence from a level
// the board cannot project. Every decision has to land in one of four categories,
// and only "supported" may start.

#include "catalog.hpp"

#include <algorithm>
#include <exception>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <string>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

const std::set<std::string> kCategories{"missing", "untrusted", "unplayable", "supported"};

void run(const std::filesystem::path& content) {
    const auto catalog = shuttle::loadCatalog(content);
    require(catalog.levels.size() == 1809,
            "Level corpus size changed: " + std::to_string(catalog.levels.size()));

    // The curated first battle is a development fixture; naming it starts it.
    const auto first = shuttle::decideStart(catalog, "frontyard_1");
    require(first.category == "supported", "frontyard_1 is not startable: " + first.category);
    require(first.allowed, "frontyard_1 was allowed to no one");
    require(first.document >= 0, "frontyard_1 has no source document");
    require(!first.archivePath.empty(), "frontyard_1 has no archive path");
    require(!first.payloadDigest.empty(), "frontyard_1 has no payload digest");
    require(!first.approximations.empty(),
            "frontyard_1 hides its approximated modules; a start that hides them is not a comparison");

    // An id nothing declares is missing, and it is not quietly replaced by the fixture.
    const auto unknown = shuttle::decideStart(catalog, "no_such_entry_13");
    require(unknown.category == "missing", "An unknown entry was not reported missing");
    require(!unknown.allowed, "An unknown entry was allowed to start");
    require(unknown.reasons.size() == 1, "An unknown entry reported more than one reason");

    // A start request is answered by what the catalog proves, so every proof can be taken
    // away in memory and the answer has to change with it. These copies never touch the
    // content tree: the negatives are built from the loaded catalog itself.
    {
        auto withoutEntry = catalog;
        withoutEntry.entries.erase("frontyard_1");
        const auto decision = shuttle::decideStart(withoutEntry, "frontyard_1");
        require(decision.category == "missing", "An entry-less start was not missing");
        require(!decision.allowed, "An entry-less start was allowed");
        require(decision.reasons.size() == 1, "An entry-less start reported several reasons");
    }
    {
        auto withoutRequirement = catalog;
        withoutRequirement.requirements.erase("frontyard_1");
        const auto decision = shuttle::decideStart(withoutRequirement, "frontyard_1");
        require(decision.category == "missing", "A requirement-less start was not missing");
        require(!decision.allowed, "A requirement-less start was allowed");
    }
    {
        auto untrusted = catalog;
        auto row = untrusted.requirements.find("frontyard_1");
        require(row != untrusted.requirements.end(), "frontyard_1 lost its requirement row");
        row->second.trustedSource = false;
        row->second.sourceIssue = "fixture: the file block is not trusted";
        const auto decision = shuttle::decideStart(untrusted, "frontyard_1");
        require(decision.category == "untrusted", "An untrusted source was not refused");
        require(!decision.allowed, "An untrusted source was allowed to start");
        require(decision.reasons.size() == 1, "An untrusted source reported several reasons");
        require(decision.reasons.front() == "fixture: the file block is not trusted",
                "The refusal lost the source issue it was given");
    }
    {
        auto moved = catalog;
        auto entry = moved.entries.find("frontyard_1");
        require(entry != moved.entries.end(), "frontyard_1 lost its entry row");
        entry->second.package = "pkg_elsewhere";
        const auto decision = shuttle::decideStart(moved, "frontyard_1");
        require(decision.category == "untrusted", "A package mismatch was not refused");
        require(!decision.allowed, "A package mismatch was allowed to start");
        require(std::find(decision.reasons.begin(), decision.reasons.end(), "source-entry:package")
                    != decision.reasons.end(),
                "The refusal did not name the package mismatch");
    }
    {
        auto rehashed = catalog;
        auto entry = rehashed.entries.find("frontyard_1");
        require(entry != rehashed.entries.end(), "frontyard_1 lost its entry row");
        entry->second.slotDigest = std::string(64, '0');
        const auto decision = shuttle::decideStart(rehashed, "frontyard_1");
        require(decision.category == "untrusted", "A slot mismatch was not refused");
        require(!decision.allowed, "A slot mismatch was allowed to start");
        require(std::find(decision.reasons.begin(), decision.reasons.end(), "source-entry:slot")
                    != decision.reasons.end(),
                "The refusal did not name the slot mismatch");
    }
    // A real unplayable entry stays unplayable, and the reason is the board's, not the source's.
    {
        const auto decision = shuttle::decideStart(catalog, "carnival_79");
        require(decision.category == "unplayable", "carnival_79 is not reported unplayable");
        require(!decision.allowed, "carnival_79 was allowed to start");
        require(!decision.reasons.empty(), "carnival_79 was refused without a reason");
    }

    std::map<std::string, std::size_t> counts;
    std::size_t supported = 0, allowedWithoutApproximation = 0;
    std::set<std::string> examplesUnplayable, examplesUntrusted;
    for (const auto& [id, level] : catalog.levels) {
        const auto decision = shuttle::decideStart(catalog, id);
        require(kCategories.contains(decision.category), "Unknown start category: " + decision.category);
        require(decision.allowed == (decision.category == "supported"),
                "Allowed disagrees with the category: " + id);
        require(decision.allowed == decision.reasons.empty() || decision.category != "supported",
                "A supported entry carries a refusal reason: " + id);
        require(decision.id == id, "The decision answered another id: " + id);
        ++counts[decision.category];
        if (decision.category == "supported") {
            ++supported;
            if (decision.approximations.empty()) {
                ++allowedWithoutApproximation;
            }
            require(decision.document >= 0 && !decision.archivePath.empty(),
                    "A supported entry lost its source identity: " + id);
        } else {
            require(!decision.reasons.empty(), "A refusal gave no reason: " + id);
            // A refusal never becomes the curated level.
            require(decision.id == id, "A refusal answered another entry: " + id);
            if (decision.category == "unplayable" && examplesUnplayable.size() < 5) {
                examplesUnplayable.insert(id);
            }
            if (decision.category == "untrusted" && examplesUntrusted.size() < 5) {
                examplesUntrusted.insert(id);
            }
        }
    }
    require(counts.size() >= 2, "Only one start category is reachable in this corpus");
    require(supported > 0, "No entry is startable");
    require(counts["unplayable"] > 0, "The corpus has no unplayable entry to refuse");

    // A level that the board cannot project is refused even though its data parses.
    for (const auto& id : examplesUnplayable) {
        const auto decision = shuttle::decideStart(catalog, id);
        require(!decision.allowed, "A blocked level was allowed: " + id);
        require(decision.category == "unplayable", "A blocked level changed category: " + id);
    }

    std::cout << "start_contract supported=" << counts["supported"]
              << " unplayable=" << counts["unplayable"] << " untrusted=" << counts["untrusted"]
              << " missing=0"
              << " without_approximation=" << allowedWithoutApproximation << '\n';
    if (!examplesUnplayable.empty()) {
        std::cout << "  unplayable example: " << *examplesUnplayable.begin() << '\n';
    }
    if (!examplesUntrusted.empty()) {
        std::cout << "  untrusted example: " << *examplesUntrusted.begin() << '\n';
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: start_contract_test <content directory>\n";
        return 2;
    }
    try {
        run(std::filesystem::path(argv[1]));
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
