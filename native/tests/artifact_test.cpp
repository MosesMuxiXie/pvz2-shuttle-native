// The artifact inventory is a claim about bytes on disk. This test re-hashes
// every row instead of trusting the table it just read: a manifest that copies
// its own digests (or lists a file it never hashed) is exactly the failure the
// seventh review named, so each rejection path below must throw.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

constexpr std::array<std::uint32_t, 64> kRound = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

std::uint32_t rotr(std::uint32_t value, int bits) { return (value >> bits) | (value << (32 - bits)); }

std::string sha256(const std::vector<unsigned char>& bytes) {
    std::array<std::uint32_t, 8> state = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                          0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::vector<unsigned char> block(bytes);
    const std::uint64_t bits = static_cast<std::uint64_t>(bytes.size()) * 8U;
    block.push_back(0x80);
    while (block.size() % 64 != 56) block.push_back(0x00);
    for (int shift = 56; shift >= 0; shift -= 8) block.push_back(static_cast<unsigned char>(bits >> shift));

    for (std::size_t offset = 0; offset < block.size(); offset += 64) {
        std::array<std::uint32_t, 64> w{};
        for (std::size_t i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(block[offset + i * 4]) << 24) |
                   (static_cast<std::uint32_t>(block[offset + i * 4 + 1]) << 16) |
                   (static_cast<std::uint32_t>(block[offset + i * 4 + 2]) << 8) |
                   static_cast<std::uint32_t>(block[offset + i * 4 + 3]);
        }
        for (std::size_t i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        std::uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (std::size_t i = 0; i < 64; ++i) {
            const std::uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const std::uint32_t ch = (e & f) ^ (~e & g);
            const std::uint32_t t1 = h + s1 + ch + kRound[i] + w[i];
            const std::uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t t2 = s0 + maj;
            h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }

    static const char* hex = "0123456789abcdef";
    std::string text;
    text.reserve(64);
    for (const auto word : state) {
        for (int shift = 28; shift >= 0; shift -= 4) text.push_back(hex[(word >> shift) & 0xfU]);
    }
    return text;
}

std::string sha256OfFile(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("cannot open " + path.string());
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    return sha256(bytes);
}

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

struct Row {
    std::string path;
    std::string role;
    std::uint64_t size{};
    std::string sha;
};

struct Inventory {
    std::vector<Row> rows;
    std::map<std::string, std::size_t> roles;
};

// Every rejection the review asked for lives here: a table is only an inventory
// when its rows are relative, present, the recorded size, and the recorded bytes.
Inventory loadInventory(const fs::path& content) {
    const auto manifest = content / "native" / "artifacts.json";
    if (!fs::exists(manifest)) throw std::runtime_error("no artifact inventory: " + manifest.string());
    json document;
    {
        std::ifstream stream(manifest);
        if (!stream) throw std::runtime_error("cannot open " + manifest.string());
        stream >> document;
    }
    if (!document.is_object() || document.value("schema", 0) != 1) {
        throw std::runtime_error("artifact inventory needs schema 1");
    }
    if (document.value("hash_scope", std::string{}) != "whole-file") {
        throw std::runtime_error("artifact inventory must hash whole files");
    }
    const auto files = document.find("files");
    if (files == document.end() || !files->is_array() || files->empty()) {
        throw std::runtime_error("artifact inventory has no rows");
    }
    if (document.value("count", -1) != static_cast<int>(files->size())) {
        throw std::runtime_error("artifact inventory count disagrees with its rows");
    }

    const fs::path root = content.parent_path();
    Inventory inventory;
    for (const auto& entry : *files) {
        Row row;
        row.path = entry.value("path", std::string{});
        row.role = entry.value("role", std::string{});
        row.size = entry.value("size", std::uint64_t{0});
        row.sha = entry.value("sha256", std::string{});
        if (row.path.empty() || row.role.empty()) {
            throw std::runtime_error("artifact row without a path or role");
        }
        const fs::path relative(row.path);
        if (relative.is_absolute() || row.path.find("..") != std::string::npos) {
            throw std::runtime_error("artifact row escapes the repository: " + row.path);
        }
        if (row.sha.size() != 64) {
            throw std::runtime_error("artifact row is not pinned: " + row.path);
        }
        if (!inventory.rows.empty() && std::ranges::any_of(inventory.rows, [&](const Row& other) {
                return other.path == row.path;
            })) {
            // Two rows for one path keep `count` and `levels` intact while a real
            // level loses its coverage. The table is a set of files, so a repeat is
            // a hole somewhere else.
            throw std::runtime_error("artifact row repeats another path: " + row.path);
        }
        const auto file = root / relative;
        if (!fs::exists(file)) throw std::runtime_error("artifact row names a missing file: " + row.path);
        if (fs::file_size(file) != row.size) {
            throw std::runtime_error("artifact row records another size: " + row.path);
        }
        if (sha256OfFile(file) != row.sha) {
            throw std::runtime_error("artifact row records another digest: " + row.path);
        }
        ++inventory.roles[row.role];
        inventory.rows.push_back(std::move(row));
    }
    return inventory;
}

void checkRealInventory(const fs::path& content) {
    const Inventory inventory = loadInventory(content);
    for (const char* role : {"plants", "zombies", "levels", "vases", "bosses", "railcarts", "waves",
                             "sun_droppers", "source_manifest", "level_requirements", "entrypoints",
                             "capabilities", "decoder"}) {
        require(inventory.roles.contains(role), std::string("inventory has no role: ") + role);
    }
    require(inventory.roles.at("levels") == 1809, "inventory does not cover every level");
    const auto decoder = std::ranges::find_if(inventory.rows, [](const Row& row) { return row.role == "decoder"; });
    require(decoder != inventory.rows.end() && decoder->path == "docs/evidence/obb/rton_decode.py",
            "the inventory pins another decoder");
    // Counts alone cannot prove coverage either: compare the level rows with the
    // level files that are actually on disk.
    std::set<std::string> listed;
    for (const Row& row : inventory.rows) {
        if (row.role == "levels") listed.insert(row.path);
    }
    std::set<std::string> present;
    const fs::path levels = content.parent_path() / "content" / "levels";
    for (const auto& entry : fs::recursive_directory_iterator(levels)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        present.insert(fs::relative(entry.path(), content.parent_path()).generic_string());
    }
    require(listed == present, "the inventory does not list exactly the level files on disk");
    std::cout << "artifacts=" << inventory.rows.size() << " roles=" << inventory.roles.size() << "\n";
}

// A small world: one content file and the inventory that claims it. Each
// mutation below has to be refused, so the negative cases cannot pass by
// accident when the reader stops hashing.
fs::path makeFixture(const fs::path& base, const std::string& sha, std::uint64_t size,
                     const std::string& path, const std::string& role, int count) {
    const auto content = base / "content";
    fs::create_directories(content / "native");
    std::ofstream(content / "plants.json", std::ios::binary) << R"({"id":"sunflower"})";
    json document = {{"schema", 1}, {"hash_scope", "whole-file"}, {"count", count},
                     {"files", json::array({{{"path", path}, {"role", role}, {"size", size}, {"sha256", sha}}})}};
    std::ofstream(content / "native" / "artifacts.json") << document.dump();
    return content;
}

void checkFixtures(const fs::path& fixtures) {
    fs::remove_all(fixtures);
    fs::create_directories(fixtures);
    const auto probe = fixtures / "probe";
    fs::create_directories(probe);
    std::ofstream(probe / "plants.json") << R"({"id":"sunflower"})";
    const std::string digest = sha256OfFile(probe / "plants.json");
    const std::uint64_t size = fs::file_size(probe / "plants.json");

    const auto good = makeFixture(fixtures / "good", digest, size, "content/plants.json", "plants", 1);
    require(loadInventory(good).rows.size() == 1, "a correct inventory was refused");

    const auto wrong = makeFixture(fixtures / "wrong", std::string(64, 'a'), size, "content/plants.json", "plants", 1);
    bool rejected = false;
    try { loadInventory(wrong); } catch (const std::runtime_error&) { rejected = true; }
    require(rejected, "an inventory with another digest was accepted");

    const auto escape = makeFixture(fixtures / "escape", digest, size, "../outside.json", "plants", 1);
    rejected = false;
    try { loadInventory(escape); } catch (const std::runtime_error&) { rejected = true; }
    require(rejected, "an inventory that leaves the repository was accepted");

    const auto missing = makeFixture(fixtures / "missing", digest, size, "content/absent.json", "plants", 1);
    rejected = false;
    try { loadInventory(missing); } catch (const std::runtime_error&) { rejected = true; }
    require(rejected, "an inventory naming a missing file was accepted");

    const auto wrongSize = makeFixture(fixtures / "size", digest, size + 1, "content/plants.json", "plants", 1);
    rejected = false;
    try { loadInventory(wrongSize); } catch (const std::runtime_error&) { rejected = true; }
    require(rejected, "an inventory with another size was accepted");

    const auto wrongCount = makeFixture(fixtures / "count", digest, size, "content/plants.json", "plants", 2);
    rejected = false;
    try { loadInventory(wrongCount); } catch (const std::runtime_error&) { rejected = true; }
    require(rejected, "an inventory whose count disagrees was accepted");

    // Same row twice, same count: the table still looks complete while one file has
    // no coverage at all.
    const auto duplicate = fixtures / "duplicate";
    fs::create_directories(duplicate / "content" / "native");
    std::ofstream(duplicate / "content" / "plants.json", std::ios::binary) << R"({"id":"sunflower"})";
    {
        json document = {{"schema", 1}, {"hash_scope", "whole-file"}, {"count", 2},
                         {"files", json::array({{{"path", "content/plants.json"}, {"role", "plants"},
                                                 {"size", size}, {"sha256", digest}},
                                                {{"path", "content/plants.json"}, {"role", "plants"},
                                                 {"size", size}, {"sha256", digest}}})}};
        std::ofstream(duplicate / "content" / "native" / "artifacts.json") << document.dump();
    }
    rejected = false;
    try { loadInventory(duplicate / "content"); } catch (const std::runtime_error&) { rejected = true; }
    require(rejected, "an inventory that lists one file twice was accepted");
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 2) throw std::runtime_error("usage: artifact_test <content dir> [fixtures dir]");
        checkRealInventory(fs::path(argv[1]));
        if (argc > 2) checkFixtures(fs::path(argv[2]));
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\n";
        return 1;
    }
    return 0;
}
