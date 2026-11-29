// ``native/src/news.{hpp,cpp}`` 的回归测试（S8-local 公告 + 版本）。
//
// 两类断言：
//
// * **产物测试**：对仓库里已生成的 ``native/generated/announcements.json`` 直接断言条目数、
//   首条是 ``build`` 且版本来自 ``native/CMakeLists.txt``（0.1.0 / 460.9）、每条 changelog
//   都带日期、备注不超过编译期的 120 字上限。这是「表真的在那儿」的唯一硬证据。
// * **夹具测试**：在临时目录里造表，钉住「缺表 / 坏表都返回 available:false 而不是抛异常」、
//   ``newsJson`` 的键集与计数、以及桌面半边的「两次渲染逐字节相同」。
//
// 跑法（cmake 会把它编两遍，同一份源码）::
//
//   news_test <generated dir> <temp dir>              # AuditOnly：纯逻辑半边
//   news_test <generated dir> <temp dir> <assets dir> # 桌面：多跑一次真实渲染
//
// 这个文件里没有任何网络调用：S8 的「版本查询 / 公告拉取」已经改成编译期常量与本地编译表，
// 报告 ``docs/reviews/2026-11-27-local-news.md`` 里有 `grep` 证据。

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "news.hpp"

#ifdef PVZ_ENABLE_DESKTOP
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>

#include "sdl_support.hpp"
#include "text.hpp"
#endif

namespace fs = std::filesystem;
using namespace pvz::news;

namespace {

void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error("news test failed: " + message);
}

fs::path gGenerated;
fs::path gTemp;

std::string readAll(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    check(bool(in), "cannot read " + file.string());
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void writeAll(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary);
    check(bool(out), "cannot write " + file.string());
    out << text;
}

/// UTF-8 glyphs, not bytes: `news.py --clip` slices Python strings, so a Chinese note is longer in
/// bytes than in characters and only the character count is a contract.
std::size_t newsGlyphs(const std::string& text) {
    std::size_t glyphs = 0;
    for (const char raw : text) {
        if ((static_cast<unsigned char>(raw) & 0xC0U) != 0x80U) ++glyphs;
    }
    return glyphs;
}

const NewsEntry* pick(const NewsModel& model, const std::string& id) {
    for (const NewsEntry& entry : model.entries) {
        if (entry.id == id) return &entry;
    }
    return nullptr;
}

/// The shipped table, loaded through the same `loadNews()` the CLI will call.
NewsModel shipped() {
    const NewsModel model = loadNews(gGenerated);
    check(model.available, "the shipped table must load, reason: " + model.reason);
    return model;
}

// ① 产物本身：5 条（1 build + 4 changelog），首条是 build，版本来自 CMakeLists 而不是硬编码。
void testShippedTable() {
    const NewsModel model = shipped();
    check(model.entries.size() == 5,
          "the shipped table must hold 1 build + 4 changelog entries, got " +
              std::to_string(model.entries.size()));
    check(model.entries.front().isBuild(), "the build entry must come first");
    check(model.entries.front().id == "build", "the first entry id must be `build`");
    check(model.version == "0.1.0",
          "the build version must come from native/CMakeLists.txt, got " + model.version);
    check(model.data == "460.9",
          "the data version must come from native/CMakeLists.txt, got " + model.data);
    check(model.generated.rfind("sha256:", 0) == 0,
          "the table must carry a content-addressed stamp, got " + model.generated);
    check(model.source == "CHANGELOG.md", "the source must be CHANGELOG.md, got " + model.source);

    std::set<std::string> ids;
    int changelog = 0;
    for (const NewsEntry& entry : model.entries) {
        check(ids.insert(entry.id).second, "duplicate entry id " + entry.id);
        check(!entry.title.empty(), "entry " + entry.id + " must have a title");
        check(entry.notes.size() <= 3,
              "no entry may carry more than the compiled 3 notes, " + entry.id + " has " +
                  std::to_string(entry.notes.size()));
        if (entry.isBuild()) continue;
        ++changelog;
        check(!entry.date.empty(), "changelog entry " + entry.id + " must carry a date");
        check(entry.date.size() == 10 && entry.date[4] == '-' && entry.date[7] == '-',
              "the date must be YYYY-MM-DD, got " + entry.date);
        for (const std::string& note : entry.notes) {
            // `--clip 120` counts *characters* (news.py slices the Python string), so the check has
            // to count glyphs too: a CJK note is up to three bytes per character, and comparing
            // `std::string::size()` here would fail on a correctly clipped line.
            const std::size_t glyphs = newsGlyphs(note);
            check(glyphs <= 120,
                  "a note longer than the 120-character clip: " + std::to_string(glyphs) +
                      " chars (" + std::to_string(note.size()) + " bytes) in " + entry.id);
        }
    }
    check(changelog == 4, "CHANGELOG.md has four headings, got " + std::to_string(changelog));
    const NewsEntry* release = pick(model, "changelog:0:0.1.0");
    check(release != nullptr, "the 0.1.0 release entry must be present");
    check(release->date == "2026-11-25", "the 0.1.0 entry must carry its release date");
    check(release->title == "首次可打包发行", "the 0.1.0 entry title, got " + release->title);
    check(model.notes == 15,
          "the build entry and four changelog entries carry 3 notes each, got " +
              std::to_string(model.notes));
}

// ② 线格式：键集与计数必须与渲染同源，`entries` 是真数出来的，不是写死的。
void testJsonShape() {
    const NewsModel model = shipped();
    const Json json = newsJson(model);
    check(json["screen"] == "news", "the JSON screen must be `news`");
    check(json["available"] == true, "a loaded table must report available:true");
    check(json["entries"] == static_cast<int>(model.entries.size()),
          "news must count the compiled entries, got " + json["entries"].dump());
    check(json["items"].size() == model.entries.size(),
          "`items` must hold one row per entry");
    check(json.contains("build"), "the JSON must carry the `build` object");
    check(json["build"]["version"] == model.version, "`build.version` must match the model");
    check(json["build"]["data"] == model.data, "`build.data` must match the model");
    for (const Json& item : json["items"]) {
        for (const char* key : {"id", "title", "date", "notes", "version", "kind"}) {
            check(item.contains(key), std::string("an item is missing `") + key + "`");
        }
        check(item["notes"].is_array(), "`notes` must stay an array");
    }
    check(json.dump() == newsJson(model).dump(),
          "two serialisations of the same model must be byte-identical");
    check(json.dump().find('\n') == std::string::npos, "the wire format must be one line");
}

// ③ 缺表：不是异常，是答案。这条是任务要求的「表缺失时 available:false」。
void testMissingTableIsAnAnswer() {
    const fs::path nowhere = gTemp / "no-such-generated-tree";
    NewsModel model;
    try {
        model = loadNews(nowhere);
    } catch (const std::exception& error) {
        check(false, std::string("loadNews must never throw, saw: ") + error.what());
    }
    check(!model.available, "a missing table must report available:false");
    check(!model.reason.empty(), "a missing table must say why");
    check(model.reason.find("announcements.json") != std::string::npos,
          "the reason must name announcements.json, got " + model.reason);
    const Json json = newsJson(model);
    check(json["screen"] == "news", "the unavailable document still names the screen");
    check(json["entries"] == 0, "the unavailable document must report 0 entries");
    check(json["available"] == false, "the unavailable document must report available:false");
    check(!json.contains("items"), "the unavailable document must not invent items");
    check(json.contains("reason"), "the unavailable document must carry the reason");
}

// ④ 坏表：同样返回 available:false，且理由点名坏在哪。
void testBrokenTableIsAnAnswer() {
    const fs::path directory = gTemp / "broken-news";
    std::error_code createError;
    fs::create_directories(directory, createError);

    writeAll(directory / "announcements.json", "{\"entries\":\"nope\"}");
    const NewsModel wrongType = loadNews(directory);
    check(!wrongType.available, "a non-array `entries` must not be available");
    check(wrongType.reason.find("not an array") != std::string::npos,
          "the reason must say `entries` is not an array, got " + wrongType.reason);

    writeAll(directory / "announcements.json", "{not json at all");
    const NewsModel invalid = loadNews(directory);
    check(!invalid.available, "invalid JSON must not be available");
    check(invalid.reason.find("invalid JSON") != std::string::npos,
          "the reason must say the JSON is invalid, got " + invalid.reason);

    writeAll(directory / "announcements.json", "{\"entries\":[{\"id\":\"x\",\"title\":\"\"}]}");
    const NewsModel emptyTitle = loadNews(directory);
    check(!emptyTitle.available, "an entry without a title must not be available");
    check(emptyTitle.reason.find("empty `title`") != std::string::npos,
          "the reason must say the title is empty, got " + emptyTitle.reason);
}

// ⑤ 夹具：顺序、备注、空备注与 build 回填都按文档走。
void testFixtureTable() {
    const fs::path directory = gTemp / "fixture-news";
    std::error_code createError;
    fs::create_directories(directory, createError);
    writeAll(directory / "announcements.json",
             R"({"build":{"version":"9.9.9","data":"1.2.3"},"generated":"sha256:abc",)"
             R"("source":"fixture","entries":[)"
             R"({"id":"build","kind":"build","title":"当前构建","version":"9.9.9","date":"","notes":["一行"]},)"
             R"({"id":"changelog:0:9.9.9","kind":"changelog","title":"测试","date":"2026-01-02",)"
             R"("version":"9.9.9","notes":["甲","乙"]},)"
             R"({"id":"changelog:1:9.9.8","kind":"changelog","title":"无备注","date":"2026-01-01",)"
             R"("version":"9.9.8","notes":[]}]})");
    const NewsModel model = loadNews(directory);
    check(model.available, "the fixture must load, reason: " + model.reason);
    check(model.entries.size() == 3, "the fixture holds three entries");
    check(model.entries[1].notes.size() == 2, "the second entry keeps both notes");
    check(model.entries[2].notes.empty(), "the third entry has no notes");
    check(model.notes == 3, "the model must count 1 + 2 + 0 notes, got " +
                                std::to_string(model.notes));
    check(model.version == "9.9.9" && model.data == "1.2.3",
          "`build` must come from the table, got " + model.version + "/" + model.data);
    check(model.generated == "sha256:abc", "the stamp must survive the round trip");
    const Json json = newsJson(model);
    check(json["entries"] == 3, "news must count the fixture entries");
    check(json["items"][2]["notes"].empty(), "an empty note list stays an empty array");

    // A directory that *is* the file's parent still resolves; so does being handed the file.
    check(loadNews(directory / "announcements.json").available,
          "loadNews must accept the file itself, not only its directory");
}

#ifdef PVZ_ENABLE_DESKTOP
// ⑥ 两次渲染逐字节相同（同一份表、同一帧数、两个输出路径）。
void testTwoRendersAreByteIdentical(const fs::path& assets) {
    const NewsModel model = shipped();
    const fs::path first = gTemp / "news-a.png";
    const fs::path second = gTemp / "news-b.png";

    NewsOptions options;
    options.assetRoot = assets;
    options.frames = 1;
    options.snapshot = first;
    const Json jsonA = renderNewsHeadless(model, options);
    options.snapshot = second;
    const Json jsonB = renderNewsHeadless(model, options);

    check(fs::is_regular_file(first) && fs::is_regular_file(second),
          "both renders must write a snapshot");
    check(readAll(first) == readAll(second), "two renders of the same table must be byte-identical");
    check(jsonA.dump() == jsonB.dump(), "and their JSON must be identical too");
    check(jsonA["entries"] == static_cast<int>(model.entries.size()),
          "the rendered JSON must count the same entries");

    pvz::sdl::Surface image(IMG_Load(pvz::pathUtf8(first).c_str()), SDL_DestroySurface);
    check(bool(image), "the snapshot must decode");
    check(image->w == 1280 && image->h == 720,
          "the news screen must be 1280x720, got " + std::to_string(image->w) + "x" +
              std::to_string(image->h));

    // A different table must not produce the same picture, or the renderer is drawing a constant.
    NewsModel smaller = model;
    smaller.entries.erase(smaller.entries.begin() + 1, smaller.entries.end());
    options.snapshot = gTemp / "news-one-entry.png";
    renderNewsHeadless(smaller, options);
    check(readAll(options.snapshot) != readAll(first),
          "a one-entry table must not be pixel-identical to the full one");

    // The CLI-facing entry resolves both the table and the assets itself and never throws.
    const Json viaContentRoot = renderNewsHeadless(gGenerated.parent_path(), 1, gTemp / "news-cli.png");
    check(viaContentRoot["available"] == true, "the content-root entry must find the table");
    check(viaContentRoot["rendered"] == true,
          "the content-root entry must render, reason: " + viaContentRoot.value("reason", ""));
    check(fs::is_regular_file(gTemp / "news-cli.png"), "the content-root entry must write the PNG");

    // Clear the path first: the assertion is about *this* call not writing, and a file left over
    // from an earlier run would make the check lie in either direction.
    std::error_code ignored;
    fs::remove(gTemp / "never.png", ignored);
    const Json missing = renderNewsHeadless(gTemp / "no-such-root", 1, gTemp / "never.png");
    check(missing["available"] == false, "a missing table must come back unavailable, not throw");
    check(!fs::exists(gTemp / "never.png"), "an unavailable table must not write a snapshot");
}

// ⑦ 任何 note 的绘制宽度都不得超过卡片内宽——长句必须被截断并带省略号，而不是冲出卡片。
void testNotesFitTheCard(const fs::path& assets) {
    const float limit = NewsLayout::kCardTextLimit;
    check(limit > 0.0f && limit == NewsLayout::kCardWidth - NewsLayout::kNoteInset -
                                          NewsLayout::kCardPadRight,
          "the note budget must come from the card geometry");

    pvz::sdl::Display display(true, "news width test");
    auto* renderer = display.renderer.get();
    const fs::path fontFile = assets / "ui/font_zh.ttc";
    check(fs::is_regular_file(fontFile), "the font must be there: " + pvz::pathUtf8(fontFile));
    pvz::TextRenderer text(renderer, fontFile);
    constexpr int kSize = NewsLayout::kNotePixelSize;

    const NewsModel model = shipped();
    std::size_t clipped = 0;
    std::size_t widest = 0;
    for (const NewsEntry& entry : model.entries) {
        for (const std::string& note : entry.notes) {
            const std::string fitted = fitNote(text, note);
            const float drawn = text.width(fitted, kSize);
            check(drawn <= limit + 0.5f,
                  "a note must be drawn within " + std::to_string(static_cast<int>(limit)) +
                      " px, got " + std::to_string(static_cast<int>(drawn)) + " px for " + entry.id);
            if (text.width(note, kSize) > limit) {
                ++clipped;
                check(fitted.size() >= 3 && fitted.compare(fitted.size() - 3, 3, "…") == 0,
                      "a clipped note must end in an ellipsis: " + entry.id);
            } else {
                check(fitted == note, "a note that fits must be drawn unchanged: " + entry.id);
            }
            widest = std::max<std::size_t>(widest, fitted.size());
        }
    }
    check(clipped > 0, "the shipped table must exercise the clip, otherwise this test proves nothing");

    // A short note passes through, a very long one is cut down to the budget.
    check(fitNote(text, "短句") == "短句", "a short note must not be touched");
    std::string longNote;
    for (int i = 0; i < 400; ++i) longNote += "长";
    const std::string fitted = fitNote(text, longNote);
    check(text.width(fitted, kSize) <= limit + 0.5f, "a 400-glyph note must still fit the card");
    check(fitted.size() < longNote.size(), "a 400-glyph note must actually be shortened");

    std::cout << "notes: " << model.notes << " notes, " << clipped
              << " clipped, widest fitted " << widest << " bytes, limit "
              << static_cast<int>(limit) << " px\n";
}

// ⑧ 缺字体时渲染半边要抛（并点名 font_zh.ttc），纯逻辑半边不受影响。
void testMissingFontThrows() {
    const NewsModel model = shipped();
    NewsOptions options;
    options.assetRoot = gTemp / "no-such-assets";
    options.frames = 1;
    options.snapshot = gTemp / "never-font.png";
    bool threw = false;
    try {
        renderNewsHeadless(model, options);
    } catch (const std::exception& error) {
        threw = true;
        check(std::string(error.what()).find("font_zh.ttc") != std::string::npos,
              std::string("a missing font must name font_zh.ttc, got ") + error.what());
    }
    check(threw, "a missing font must throw rather than draw an empty screen");
    check(!fs::exists(options.snapshot), "a failed render must not leave a snapshot behind");
}
#endif

int run(int argc, char** argv) {
#ifdef PVZ_ENABLE_DESKTOP
    if (argc < 4) {
        std::cerr << "usage: news_test <generated dir> <temp dir> <assets dir>\n";
        return 2;
    }
#else
    if (argc < 3) {
        std::cerr << "usage: news_test <generated dir> <temp dir>\n";
        return 2;
    }
#endif
    gGenerated = fs::path(argv[1]);
    gTemp = fs::path(argv[2]);
    std::error_code error;
    fs::create_directories(gTemp, error);
    check(!error, "cannot create the temp directory " + gTemp.string() + ": " + error.message());

    testShippedTable();
    testJsonShape();
    testMissingTableIsAnAnswer();
    testBrokenTableIsAnAnswer();
    testFixtureTable();
#ifdef PVZ_ENABLE_DESKTOP
    testTwoRendersAreByteIdentical(fs::path(argv[3]));
    testNotesFitTheCard(fs::path(argv[3]));
    testMissingFontThrows();
    std::cout << "news render tests passed\n";
#else
    std::cout << "news tests passed\n";
#endif
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
