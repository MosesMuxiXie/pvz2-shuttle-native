#include "rton.hpp"
#include <bit>
#include <functional>
#include <cmath>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace shuttle {
namespace {
using nlohmann::json;
// Even a dense string table cannot make the decoded document grow beyond a small
// multiple of its own bytes; anything above that is a decompression bomb.

class Reader {
public:
    Reader(std::span<const std::uint8_t> bytes, const RtonLimits& limits)
        : bytes_(bytes), limits_(limits) {}

    RtonDocument document() {
        if (text(4) != "RTON") fail("bad magic");
        const auto version = static_cast<std::uint32_t>(integer(4));
        if (version != 1) fail("unsupported RTON version");
        auto root = object(0);
        if (text(4) != "DONE") fail("missing DONE");
        return {version, std::move(root), position_, bytes_.size()};
    }

private:
    // Every string costs its own length; a recall costs the entry it points at, and
    // a value kept in the string table is charged again for the retained copy.
    void charge(const std::string& value) {
        const std::size_t cost = value.size() + 1;
        chargeRaw(cost, "expandedBytes");
    }
    // Charge before the bytes are copied, so a refusal costs no allocation. The UTF-8
    // of every literal is validated here, which also covers 0x82/0x92 unicode strings.
    std::string chargedText(std::uint64_t size) {
        if (size > remaining()) fail("truncated string");
        chargeRaw(static_cast<std::size_t>(size) + 1, "expandedBytes");
        const auto start = position_;
        position_ += static_cast<std::size_t>(size);
        std::string result(reinterpret_cast<const char*>(bytes_.data() + start),
                           static_cast<std::size_t>(size));
        validateUtf8(result);
        return result;
    }
    // The textual RTID is a derived string: its length is known before it is built.
    std::string chargedReference(std::size_t length, const std::function<void(std::string&)>& fill) {
        chargeRaw(length + 1, "expandedBytes");
        std::string result;
        result.reserve(length);
        fill(result);
        return result;
    }
    static std::size_t digits(std::uint64_t value) {
        std::size_t count = 1;
        while (value >= 10) { value /= 10; ++count; }
        return count;
    }
    void chargeRaw(std::size_t cost, const char* budget) {
        if (cost > limits_.expandedBytes || expandedBytes_ > limits_.expandedBytes - cost) {
            fail((std::string("budget exceeded: ") + budget).c_str());
        }
        expandedBytes_ += cost;
    }
    [[noreturn]] void fail(const char* message) const {
        throw std::runtime_error(std::string("RTON at byte ") + std::to_string(position_) + ": " + message);
    }
    std::size_t remaining() const { return bytes_.size() - position_; }
    std::uint8_t byte() {
        if (!remaining()) fail("truncated input");
        return bytes_[position_++];
    }
    std::uint64_t integer(unsigned size) {
        if (remaining() < size) fail("truncated integer");
        std::uint64_t result = 0;
        for (unsigned n = 0; n < size; ++n) result |= static_cast<std::uint64_t>(byte()) << (8*n);
        return result;
    }
    std::uint64_t varint() {
        std::uint64_t result = 0;
        for (unsigned shift = 0; shift < 64; shift += 7) {
            const auto next = byte();
            if (shift == 63 && (next & 0xfe)) fail("varint exceeds 64 bits");
            result |= static_cast<std::uint64_t>(next & 0x7f) << shift;
            if (!(next & 0x80)) {
                if (shift && next == 0) fail("noncanonical varint");
                return result;
            }
        }
        fail("overlong varint");
    }
    std::string text(std::uint64_t size) {
        if (size > remaining()) fail("truncated string");
        const auto start = position_;
        position_ += static_cast<std::size_t>(size);
        return std::string(reinterpret_cast<const char*>(bytes_.data() + start), static_cast<std::size_t>(size));
    }
    static void validateUtf8(const std::string& text) {
        std::size_t index = 0;
        while (index < text.size()) {
            const auto lead = static_cast<unsigned char>(text[index++]);
            if (lead < 0x80) continue;
            unsigned continuation;
            std::uint32_t codepoint, minimum;
            if (lead >= 0xc2 && lead <= 0xdf) {
                continuation = 1; codepoint = lead & 0x1f; minimum = 0x80;
            } else if (lead >= 0xe0 && lead <= 0xef) {
                continuation = 2; codepoint = lead & 0x0f; minimum = 0x800;
            } else if (lead >= 0xf0 && lead <= 0xf4) {
                continuation = 3; codepoint = lead & 0x07; minimum = 0x10000;
            } else {
                throw std::runtime_error("invalid UTF-8 lead byte");
            }
            if (continuation > text.size() - index) {
                throw std::runtime_error("truncated UTF-8 sequence");
            }
            for (unsigned n = 0; n < continuation; ++n) {
                const auto next = static_cast<unsigned char>(text[index++]);
                if ((next & 0xc0) != 0x80) throw std::runtime_error("invalid UTF-8 continuation byte");
                codepoint = (codepoint << 6) | (next & 0x3f);
            }
            if (codepoint < minimum || codepoint > 0x10ffff ||
                (codepoint >= 0xd800 && codepoint <= 0xdfff)) {
                throw std::runtime_error("invalid UTF-8 codepoint");
            }
        }
    }
    std::string rawText() { return chargedText(varint()); }

    std::string unicodeText() {
        (void)varint(); // Character count is redundant; byte length delimits the UTF-8 payload.
        return chargedText(varint());
    }
    json recalled(const std::vector<std::string>& pool) {
        const auto index = varint();
        if (index >= pool.size()) fail("string table index outside pool");
        const auto& stored = pool[static_cast<std::size_t>(index)];
        charge(stored);
        return stored;
    }
    json reference() {
        const auto marker = byte();
        if (marker == 0) {
            // "RTID(0)" is derived text like any other and pays for itself.
            return chargedReference(7, [](std::string& out) { out = "RTID(0)"; });
        }
        if (marker != 2 && marker != 3) fail("unknown reference kind");
        const auto scope = unicodeText();
        if (marker == 3) {
            const auto alias = unicodeText();
            const auto length = 5 + alias.size() + 1 + scope.size() + 1;
            return chargedReference(length, [&](std::string& out) {
                out = "RTID(";
                out += alias;
                out += '@';
                out += scope;
                out += ')';
            });
        }
        const auto second = varint();
        const auto first = varint();
        // A numeric reference stores four binary bytes, not text. Charging the
        // retained copy is still required, but UTF-8 validation would reject
        // perfectly legal UIDs such as ff 00 00 00.
        if (remaining() < 4) fail("truncated numeric reference uid");
        chargeRaw(4 + 1, "expandedBytes");
        const std::string uid(reinterpret_cast<const char*>(bytes_.data() + position_), 4);
        position_ += 4;
        constexpr char hexDigits[] = "0123456789abcdef";
        std::string hex;
        for (auto it = uid.rbegin(); it != uid.rend(); ++it) {
            const auto value = static_cast<unsigned char>(*it);
            hex += hexDigits[value >> 4];
            hex += hexDigits[value & 15];
        }
        const auto length = 5 + digits(first) + 1 + digits(second) + 1 + 8 + 1 + scope.size() + 1;
        return chargedReference(length, [&](std::string& out) {
            out = "RTID(";
            out += std::to_string(first);
            out += '.';
            out += std::to_string(second);
            out += '.';
            out += hex;
            out += '@';
            out += scope;
            out += ')';
        });
    }
    json floating(unsigned size) {
        const auto bits = integer(size);
        const double number = size == 4 ? static_cast<double>(std::bit_cast<float>(static_cast<std::uint32_t>(bits)))
                                       : std::bit_cast<double>(bits);
        if (!std::isfinite(number)) fail("non-finite float cannot be represented losslessly in JSON");
        return number;
    }
    json object(unsigned depth) {
        if (depth > limits_.depth) fail("budget exceeded: depth");
        auto result = json::object();
        std::size_t count = 0;
        while (true) {
            if (!remaining()) fail("unterminated object");
            if (bytes_[position_] == 0xff) { ++position_; return result; }
            if (++count > limits_.containerItems) fail("budget exceeded: containerItems");
            const auto key = value(depth);
            if (!key.is_string()) fail("object key is not a string");
            // The key and any string value are retained a second time inside the JSON
            // object. The budget is checked from the already-decoded text, before the
            // retained copy is allocated: charging afterwards would allocate first and
            // refuse later, which is the allocation the budget exists to prevent.
            const auto& decodedKey = key.get_ref<const std::string&>();
            chargeRaw(decodedKey.size() + 1, "expandedBytes");
            auto keyText = key.get<std::string>();
            auto member = value(depth);
            if (member.is_string()) {
                chargeRaw(member.get_ref<const std::string&>().size() + 1, "expandedBytes");
            }
            result[std::move(keyText)] = std::move(member);
        }
    }
    json value(unsigned depth) {
        if (++nodes_ > limits_.valueNodes) fail("budget exceeded: valueNodes");
        const auto tag = byte();
        switch (tag) {
        case 0x00: return false;
        case 0x01: return true;
        case 0x08: return std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(integer(1)));
        case 0x0a: return integer(1);
        case 0x10: return std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(integer(2)));
        case 0x12: return integer(2);
        case 0x20: return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(integer(4)));
        case 0x26: return integer(4);
        case 0x40: return std::bit_cast<std::int64_t>(integer(8));
        case 0x46: return integer(8);
        case 0x09: case 0x0b: case 0x11: case 0x13: case 0x21: case 0x27: case 0x41: case 0x47: return 0;
        case 0x23: case 0x43: return 0.0;
        case 0x22: return floating(4);
        case 0x42: return floating(8);
        case 0x24: case 0x28: case 0x44: case 0x48: return varint();
        case 0x25: case 0x29: case 0x45: case 0x49: {
            const auto bits = varint();
            const auto magnitude = static_cast<std::int64_t>(bits >> 1);
            return bits & 1 ? -magnitude - 1 : magnitude;
        }
        case 0x81: return rawText();
        case 0x82: return unicodeText();
        case 0x83: return reference();
        case 0x84:
            // The zero reference is derived text, like a named one.
            chargeRaw(8, "expandedBytes");
            return "RTID(0)";
        case 0x85: return object(depth + 1);
        case 0x86: {
            // An array is a container like an object: it adds one level, so its
            // elements are evaluated at depth + 1.
            if (depth + 1 > limits_.depth) fail("budget exceeded: depth");
            if (byte() != 0xfd) fail("array missing size marker");
            const auto count = varint();
            if (count > limits_.containerItems || count > remaining()) fail("budget exceeded: containerItems");
            // Every element will consume a node; refuse before reserving the array.
            if (count > limits_.valueNodes || nodes_ > limits_.valueNodes - count) {
                fail("budget exceeded: valueNodes");
            }
            auto result = json::array();
            result.get_ref<json::array_t&>().reserve(static_cast<std::size_t>(count));
            for (std::uint64_t n = 0; n < count; ++n) {
                auto element = value(depth + 1);
                if (element.is_string()) {
                    chargeRaw(element.get_ref<const std::string&>().size() + 1, "expandedBytes");
                }
                result.push_back(std::move(element));
            }
            if (byte() != 0xfe) fail("array missing end marker");
            return result;
        }
        case 0x90: {
            auto entry = rawText();
            charge(entry);  // the table keeps its own copy of the first result
            ascii_.push_back(std::move(entry));
            return ascii_.back();
        }
        case 0x91: return recalled(ascii_);
        case 0x92: {
            auto entry = unicodeText();
            charge(entry);
            unicode_.push_back(std::move(entry));
            return unicode_.back();
        }
        case 0x93: return recalled(unicode_);
        default: fail("unknown value tag");
        }
    }

    std::span<const std::uint8_t> bytes_;
    std::size_t position_{};
    RtonLimits limits_{};
    std::size_t expandedBytes_{};
    std::size_t nodes_{};
    std::vector<std::string> ascii_, unicode_;
};
}

RtonDocument decodeRton(std::span<const std::uint8_t> bytes, const RtonLimits& limits) {
    if (bytes.size() > limits.fileBytes) {
        throw std::runtime_error("RTON input exceeds the file byte budget");
    }
    return Reader(bytes, limits).document();
}

RtonDocument readRtonFile(const std::filesystem::path& path, const RtonLimits& limits) {
    try {
        const auto length = std::filesystem::file_size(path);
        if (length > limits.fileBytes) throw std::runtime_error("RTON file exceeds the file byte budget");
        std::ifstream input(path, std::ios::binary);
        if (!input) throw std::runtime_error("cannot open RTON file");
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
        if (length) input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(length));
        if (!input || input.peek() != std::char_traits<char>::eof()) {
            throw std::runtime_error("RTON file changed during bounded read");
        }
        return decodeRton(bytes, limits);
    } catch (const std::exception& error) {
        const auto name = path.u8string();
        throw std::runtime_error(std::string(name.begin(), name.end()) + ": " + error.what());
    }
}
}
