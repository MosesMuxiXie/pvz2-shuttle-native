#include <cstdint>
#include <fstream>
#include <string_view>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::vector<std::uint8_t> bytes{'R','T','O','N',1,0,0,0};
    const auto word = [&](std::string_view text) {
        bytes.push_back(0x81); bytes.push_back(static_cast<std::uint8_t>(text.size()));
        bytes.insert(bytes.end(), text.begin(), text.end());
    };
    word("version"); bytes.insert(bytes.end(), {0x24,1});
    word("objects"); bytes.insert(bytes.end(), {0x86,0xfd,1,0x85});
    word("objclass"); word("PlayerInfo");
    word("objdata"); bytes.push_back(0x85);
    word("n"); word("PRIVATE_SENTINEL");
    bytes.insert(bytes.end(), {0xff,0xff,0xfe,0xff,'D','O','N','E'});
    std::ofstream output(argv[1], std::ios::binary);
    output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return output ? 0 : 1;
}
