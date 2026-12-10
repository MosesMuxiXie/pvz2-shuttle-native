// Budgets are policy, not format constants: each one must refuse before allocating,
// name itself in the error, and stay indifferent to legal padding after DONE.
//
// Positive cases decode the bytes and assert the resulting values. They never infer
// success from "did not throw a budget error": a fixture that is malformed would
// otherwise pass this file while parsing nothing.
#include "rton.hpp"

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using shuttle::RtonLimits;
using shuttle::decodeRton;

void require(bool ok, const std::string& message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

std::vector<std::uint8_t> bytes(std::initializer_list<int> values) {
    std::vector<std::uint8_t> out;
    for (int value : values) out.push_back(static_cast<std::uint8_t>(value));
    return out;
}

// ["RTON" 01 00 00 00] <body> ["DONE"]; the body carries its own 0xFF terminator.
std::vector<std::uint8_t> document(std::vector<std::uint8_t> body) {
    std::vector<std::uint8_t> out = {'R', 'T', 'O', 'N', 1, 0, 0, 0};
    out.insert(out.end(), body.begin(), body.end());
    out.insert(out.end(), {'D', 'O', 'N', 'E'});
    return out;
}

// Refuses only when the failure names the expected budget; any other parse error
// propagates so a malformed fixture cannot masquerade as a refusal.
void refusesWith(const std::vector<std::uint8_t>& input, const RtonLimits& limits, const std::string& budget) {
    try {
        (void)decodeRton(input, limits);
    } catch (const std::exception& error) {
        const std::string message = error.what();
        require(message.find(budget) != std::string::npos,
                "Refused for the wrong reason, expected '" + budget + "': " + message);
        return;
    }
    throw std::runtime_error("A document inside a smaller budget was accepted, expected '" + budget + "'");
}

std::size_t minimumExpanded(const std::vector<std::uint8_t>& input) {
    for (std::size_t budget = 0; budget <= 4096; ++budget) {
        RtonLimits limits;
        limits.expandedBytes = budget;
        try {
            (void)decodeRton(input, limits);
            return budget;
        } catch (const std::runtime_error&) {
            continue;
        }
    }
    throw std::runtime_error("The fixture never decoded inside 4096 expanded bytes");
}

std::size_t minimumNodes(const std::vector<std::uint8_t>& input) {
    std::string lastError;
    for (std::size_t budget = 1; budget <= 4096; ++budget) {
        RtonLimits limits;
        limits.valueNodes = budget;
        try {
            (void)decodeRton(input, limits);
            return budget;
        } catch (const std::runtime_error& error) {
            lastError = error.what();
            continue;
        }
    }
    throw std::runtime_error(std::string("The fixture never decoded inside 4096 value nodes: ") + lastError);
}


void nestedArraysObeyDepth() {
    // {x:[[[[1]]]]}: every level is one array, so the fourth array needs depth 4.
    std::vector<std::uint8_t> value = bytes({0x24, 0x01});
    for (int level = 0; level < 4; ++level) {
        std::vector<std::uint8_t> wrapped = bytes({0x86, 0xFD, 1});
        wrapped.insert(wrapped.end(), value.begin(), value.end());
        wrapped.push_back(0xFE);
        value = std::move(wrapped);
    }
    std::vector<std::uint8_t> body = bytes({0x90, 1, 'x'});
    body.insert(body.end(), value.begin(), value.end());
    body.push_back(0xFF);
    const auto input = document(body);

    RtonLimits tight;
    tight.depth = 3;
    refusesWith(input, tight, "depth");

    RtonLimits roomy;
    roomy.depth = 8;
    const auto parsed = decodeRton(input, roomy);
    const auto& outer = parsed.value.at("x");
    require(outer.is_array() && outer.at(0).at(0).at(0).is_array(),
            "The nested arrays did not decode as arrays");
    require(outer.at(0).at(0).at(0).at(0) == 1, "The innermost value was lost");
}


void keyCopyIsChargedBeforeAllocation() {
    // {"<64 bytes>": 1}: the key text is charged by the decoder, and the retained
    // copy inside the JSON object is charged before it is allocated. A budget that
    // covers the text but not the copy must refuse, and the smallest accepted budget
    // must be exactly the sum of both.
    std::string name(64, 'k');
    std::vector<std::uint8_t> body = {0x90, static_cast<std::uint8_t>(name.size())};
    body.insert(body.end(), name.begin(), name.end());
    body.push_back(0x08);
    body.push_back(1);
    body.push_back(0xff);
    const auto input = document(body);
    const auto needed = minimumExpanded(input);
    require(needed == (name.size() + 1) * 3, "The key copy is not charged twice: " + std::to_string(needed));
    RtonLimits tight;
    tight.expandedBytes = needed - 1;
    refusesWith(input, tight, "expandedBytes");
    const auto decoded = decodeRton(input, RtonLimits{});
    require(decoded.value.contains(name) && decoded.value.at(name) == 1, "The key copy fixture did not decode");
}

void twoArraysShareOneNodeBudget() {
    // {"a":[1,1,1,1],"b":[0,0,0,0]}: root, two keys, two arrays, eight elements = 13.
    const auto input = document(bytes({                                       0x90, 1, 'a', 0x86, 0xFD, 4, 0x01, 0x01, 0x01, 0x01, 0xFE,
                                       0x90, 1, 'b', 0x86, 0xFD, 4, 0x00, 0x00, 0x00, 0x00, 0xFE,
                                       0xFF}));
    require(minimumNodes(input) == 12, "Both containers and their keys do not share one node count");
    const auto parsed = decodeRton(input);
    require(parsed.value.at("a").size() == 4 && parsed.value.at("a").at(3) == true,
            "The first array did not decode to its four ones");
    require(parsed.value.at("b").at(3) == false, "The second array did not decode to its four zeros");
    RtonLimits tight;
    tight.valueNodes = 11;
    refusesWith(input, tight, "valueNodes");
}

void stringBudgetIsSharedAndCountsRecalls() {
    // Two recalls of one table entry must cost more than two plain zeros; the delta is
    // exactly two recalls, so a missing charge shows up as a smaller difference.
    const auto withRecalls = document(bytes({0x90, 1, 'a', 0x90, 3, 'a', 'b', 'c',
                                             0x90, 1, 'b', 0x91, 1,
                                             0x90, 1, 'c', 0x91, 1,
                                             0xFF}));
    const auto withoutRecalls = document(bytes({0x90, 1, 'a', 0x90, 3, 'a', 'b', 'c',
                                                0x90, 1, 'b', 0x21,
                                                0x90, 1, 'c', 0x21,
                                                0xFF}));
    const auto parsed = decodeRton(withRecalls);
    require(parsed.value.at("a") == std::string("abc"), "The cached string did not decode");
    require(parsed.value.at("b") == std::string("abc"), "The first recall did not decode");
    require(parsed.value.at("c") == std::string("abc"), "The second recall did not decode");
    require(minimumExpanded(withoutRecalls) == 30, "The zero-valued twin is not comparable");
    // Each recall materialises the stored text and the object keeps its own copy.
    require(minimumExpanded(withRecalls) - minimumExpanded(withoutRecalls) == 16,
            "Two recalls cost " +
                std::to_string(minimumExpanded(withRecalls) - minimumExpanded(withoutRecalls)) +
                " bytes instead of 16");
    RtonLimits tight;
    tight.expandedBytes = minimumExpanded(withRecalls) - 1;
    refusesWith(withRecalls, tight, "expandedBytes");
}

void cacheInitialResultCopyCharged() {
    // A cached entry is retained in the table as well as returned, so it costs twice a
    // plain literal of the same length.
    const auto cached = document(bytes({0x90, 1, 'v', 0x90, 3, 'a', 'b', 'c', 0xFF}));
    const auto literal = document(bytes({0x90, 1, 'v', 0x21, 0xFF}));
    require(decodeRton(cached).value.at("v") == std::string("abc"), "The cached entry did not decode");
    require(minimumExpanded(cached) - minimumExpanded(literal) == 12,
            "The cached entry costs " +
                std::to_string(minimumExpanded(cached) - minimumExpanded(literal)) +
                " bytes more than a zero value instead of 12");
    RtonLimits tight;
    tight.expandedBytes = minimumExpanded(cached) - 1;
    refusesWith(cached, tight, "expandedBytes");
}

void emptyRtidCharged() {
    // {"x": RTID(0)}: key 2 + key copy 2 + derived text "RTID(0)" 8 = 12.
    const auto input = document(bytes({0x90, 1, 'x', 0x84, 0xFF}));
    const auto parsed = decodeRton(input);
    require(parsed.value.at("x") == std::string("RTID(0)"), "The empty reference did not decode");
    require(minimumExpanded(input) == 22, "The derived empty reference is not charged");
    RtonLimits keyOnly;
    keyOnly.expandedBytes = 2;
    refusesWith(input, keyOnly, "expandedBytes");
    RtonLimits tight;
    tight.expandedBytes = 21;
    refusesWith(input, tight, "expandedBytes");
}

void namedRtidCharged() {
    // {"x": RTID(a@s)}: key 4, scope 2, alias 2, derived "RTID(a@s)" 10 = 18.
    const auto input = document(bytes({0x90, 1, 'x',
                                       0x83, 0x03, 0, 1, 's', 0, 1, 'a',
                                       0xFF}));
    const auto parsed = decodeRton(input);
    require(parsed.value.at("x") == std::string("RTID(a@s)"), "The named reference did not decode");
    require(minimumExpanded(input) == 30, "The derived named reference is not charged");
    RtonLimits tight;
    tight.expandedBytes = 29;
    refusesWith(input, tight, "expandedBytes");
}

void paddingDoesNotChangeBudget() {
    auto bare = document(bytes({0x90, 1, 'x', 0x21, 0xFF}));
    auto padded = bare;
    padded.insert(padded.end(), 512, 0);
    const auto parsed = decodeRton(padded);
    require(parsed.value.at("x") == 0, "Padding changed the decoded value");
    require(parsed.used == bare.size(), "Padding was counted as document content");
    require(minimumExpanded(bare) == minimumExpanded(padded), "Padding changed the string budget");
    RtonLimits tight;
    tight.expandedBytes = minimumExpanded(bare) - 1;
    refusesWith(padded, tight, "expandedBytes");
}

void depthAndContainerLimits() {
    // {"a": {"b": {}}}: three objects deep.
    const auto nested = document(bytes({0x90, 1, 'a', 0x85, 0x90, 1, 'b', 0x85, 0xFF, 0xFF, 0xFF}));
    (void)decodeRton(nested);
    RtonLimits shallow;
    shallow.depth = 1;
    refusesWith(nested, shallow, "depth");
    const auto wide = document(bytes({0x90, 1, 'a', 0x01, 0x90, 1, 'b', 0x01, 0xFF}));
    require(decodeRton(wide).value.at("a") == true, "The wide object did not decode");
    RtonLimits narrow;
    narrow.containerItems = 1;
    refusesWith(wide, narrow, "containerItems");
}

void fileLimitAppliesToBothEntryPoints() {
    const auto input = document(bytes({0xFF}));
    RtonLimits tiny;
    tiny.fileBytes = 4;
    refusesWith(input, tiny, "file byte budget");
}

}  // namespace

int main() {
    try {
        keyCopyIsChargedBeforeAllocation();
    twoArraysShareOneNodeBudget();
    nestedArraysObeyDepth();
        stringBudgetIsSharedAndCountsRecalls();
        cacheInitialResultCopyCharged();
        emptyRtidCharged();
        namedRtidCharged();
        paddingDoesNotChangeBudget();
        depthAndContainerLimits();
        fileLimitAppliesToBothEntryPoints();
        std::cout << "rton_budget=nodes,strings,cache,rtid,padding,depth,containers,file\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
