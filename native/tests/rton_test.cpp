#include "rton.hpp"
#include <bit>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

using Bytes = std::vector<std::uint8_t>;
void require(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
Bytes doc(Bytes value) {
    Bytes bytes{'R','T','O','N',1,0,0,0,0x90,1,'x'};
    bytes.insert(bytes.end(), value.begin(), value.end());
    bytes.insert(bytes.end(), {0xff,'D','O','N','E'});
    return bytes;
}
auto value(Bytes bytes) { return shuttle::decodeRton(doc(std::move(bytes))).value.at("x"); }
void reject(Bytes bytes) {
    try { (void)shuttle::decodeRton(bytes); }
    catch (const std::exception&) { return; }
    throw std::runtime_error("Invalid RTON accepted");
}
void malformedTextAndVarints() {
    std::size_t accepted = 0;
    const auto rejected = [&](const char* name, const Bytes& bytes) {
        try { (void)shuttle::decodeRton(doc(bytes)); }
        catch (const std::exception&) { return; }
        std::cerr << "Accepted malformed " << name << " tag=" << std::hex << int(bytes[0]) << " len=" << std::dec << int(bytes[1]) << "\n"; ++accepted;
    };
    rejected("varint zero", {0x24,0x80,0});
    rejected("varint one", {0x44,0x81,0});
    rejected("string length", {0x81,0x81,0,'a'});
    for (const auto tag : {0x81,0x82,0x90,0x92}) {
        for (const Bytes& text : {Bytes{0xff}, Bytes{0x80}, Bytes{0xc2}, Bytes{0xc2,'a'},
                                 Bytes{0xc0,0xaf}, Bytes{0xe0,0x80,0x80}, Bytes{0xed,0xa0,0x80},
                                 Bytes{0xf4,0x90,0x80,0x80}, Bytes{0xf5,0x80,0x80,0x80}}) {
            Bytes bytes{static_cast<std::uint8_t>(tag)};
            if (tag == 0x82 || tag == 0x92) bytes.push_back(1);
            bytes.push_back(static_cast<std::uint8_t>(text.size()));
            bytes.insert(bytes.end(), text.begin(), text.end());
            rejected("UTF-8 text", bytes);
        }
    }
    require(accepted == 0, "Malformed text/varint rejection is incomplete");
}
void fixtures() {
    malformedTextAndVarints();
    Bytes nested{0x21};
    for (int n = 0; n < 256; ++n) {
        Bytes next{0x85,0x81,1,'a'};
        next.insert(next.end(), nested.begin(), nested.end()); next.push_back(0xff);
        nested = std::move(next);
    }
    require(value(nested).is_object(), "256 container levels were rejected");
    nested.insert(nested.begin(), {0x85,0x81,1,'a'}); nested.push_back(0xff);
    reject(doc(nested));
    require(value({0x21}) == 0 && value({0x21}).is_number_integer(), "Integer zero lost");
    require(value({0x23}).is_number_float(), "Float zero lost");
    require(value({0x00}) == false && value({0x01}) == true, "Boolean type lost");
    require(value({0x20,0xfe,0xff,0xff,0xff}) == -2, "Signed int32 lost");
    require(value({0x08,0x80}) == -128 && value({0x0a,0xff}) == 255, "8-bit integers lost");
    require(value({0x10,0xd4,0xfe}) == -300 && value({0x12,0xff,0xff}) == 65535, "16-bit integers lost");
    require(value({0x25,3}) == -2 && value({0x45,4}) == 2, "ZigZag lost");
    require(value({0x24,0}) == 0 && value({0x24,0x7f}) == 127 && value({0x24,0x80,1}) == 128,
            "Canonical varints lost");
    require(value({0x44,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,1}) ==
            nlohmann::json(std::uint64_t{0xffffffffffffffff}), "Maximum uint64 lost");
    require(value({0x22,0,0,0xc0,0x3f}) == 1.5, "Float32 lost");
    require(value({0x84}) == "RTID(0)", "Empty reference lost");
    require(value({0x83,3,1,1,'S',1,1,'A'}) == "RTID(A@S)", "Named reference lost");
    require(value({0x83,2,1,1,'S',2,1,1,0x23,0x45,0x67}) == "RTID(1.2.67452301@S)", "Numeric reference order lost");
    // A UID is binary: ff 00 00 00 is not text and must not be UTF-8 validated.
    require(value({0x83,2,1,1,'S',2,1,0xff,0,0,0}) == "RTID(1.2.000000ff@S)",
            "Binary UID was rejected or mangled");
    require(value({0x83,2,1,1,'S',2,1,0x00,0x80,0xff,0x01}) == "RTID(1.2.01ff8000@S)",
            "High-byte UID was rejected");
    {
        bool rejected = false;
        try { (void)value({0x83,2,1,1,'S',2,1,0xff,0,0}); }
        catch (const std::exception&) { rejected = true; }
        require(rejected, "A truncated UID was accepted");
    }
    require(value({0x81,1,'a'}) == "a", "Uncached string lost");
    require(value({0x82,1,4,0xf0,0x9f,0x8c,0xbb}) == "\xf0\x9f\x8c\xbb", "Four-byte UTF-8 lost");
    require(value({0x81,3,'a',0,'b'}) == std::string("a\0b",3), "Embedded NUL lost");
    require(value({0x86,0xfd,2,0x92,1,3,0xe4,0xb8,0xad,0x93,0,0xfe}) ==
            nlohmann::json::array({"\xe4\xb8\xad","\xe4\xb8\xad"}), "Unicode cache lost");
    require(value({0x86,0xfd,2,0x81,1,'a',0x91,0,0xfe}) == nlohmann::json::array({"a","x"}),
            "Bare string changed ASCII cache");
    require(value({0x86,0xfd,2,0x92,1,3,0xe4,0xb8,0xad,0x91,0,0xfe}) ==
            nlohmann::json::array({"\xe4\xb8\xad","x"}), "Unicode changed ASCII cache");
    auto good = doc({0x21}); good.insert(good.end(), {0,0,0});
    require(shuttle::decodeRton(good).used == good.size()-3, "Padding consumed as payload");
    reject({}); reject({'R','T','O','N'});
    auto broken = doc({0x20,1}); reject(broken);
    broken = doc({0x21}); broken.pop_back(); reject(broken);
    broken = doc({0x21}); broken[4] = 2; reject(broken);
    reject(doc({0x91,0x7f})); reject(doc({0x93,0})); reject(doc({0x87}));
    reject(doc({0x24,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0x80,0}));
    reject(doc({0x86,0xfd,0xff,0x7f}));
    reject(doc({0x22,0,0,0x80,0x7f}));
    std::cout << "RTON values, caches, references, padding and malformed input passed\n";
}

int main(int argc, char** argv) {
    try {
        if (argc == 1) { fixtures(); return 0; }
        require(argc == 4, "Use --corpus input output or --document input output");
        require(std::string_view(argv[1]) == "--corpus" || std::string_view(argv[1]) == "--document", "Unknown export mode");
        std::ifstream input(argv[2], std::ios::binary);
        require(static_cast<bool>(input), "Cannot read input");
        Bytes bytes{std::istreambuf_iterator<char>(input), {}};
        std::ofstream output(argv[3]);
        require(static_cast<bool>(output), "Cannot write output");
        std::size_t count = 0;
        for (std::size_t offset = 0; offset + 4 <= bytes.size(); offset += 4096) {
            if (std::string_view(argv[1]) == "--document" && offset != 0) break;
            if (bytes[offset]!='R' || bytes[offset+1]!='T' || bytes[offset+2]!='O' || bytes[offset+3]!='N') continue;
            const auto decoded = shuttle::decodeRton(std::span(bytes).subspan(offset));
            output << decoded.value.dump() << '\n'; ++count;
        }
        require(count != 0, "No RTON documents decoded");
        std::cout << "documents=" << count << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
