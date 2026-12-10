#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <nlohmann/json.hpp>

namespace shuttle {
struct RtonDocument {
    std::uint32_t version{};
    nlohmann::json value;
    std::size_t used{}, fileBytes{};
};

// Limits are project policy, not a property of the format: the shipped archive fits
// well inside them, and a caller may inject smaller ones to prove the refusal path.
struct RtonLimits {
    std::size_t fileBytes = 64u * 1024u * 1024u;
    std::size_t depth = 256;
    std::size_t containerItems = 1'000'000;
    std::size_t valueNodes = 1'000'000;
    // Total bytes charged for strings, keys and derived text (a recall charges the
    // entry it points at, so a small table cannot expand without bound).
    std::size_t expandedBytes = 64u * 1024u * 1024u;
};

// Reads one RTON v1 document; used excludes optional padding after DONE.
[[nodiscard]] RtonDocument decodeRton(std::span<const std::uint8_t> bytes, const RtonLimits& limits = {});
[[nodiscard]] RtonDocument readRtonFile(const std::filesystem::path& path, const RtonLimits& limits = {});
}
