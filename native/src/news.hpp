#pragma once

// The announcements screen (S8), compiled locally: no network, ever.
//
// What this is. The S8 plan started as a small online feature - ask a server for the current
// version, ask it for the news list. Neither is needed to ship the screen, and neither is done
// here:
//   * the version is compiled in (`PVZ_VERSION` / `PVZ_DATA_VERSION`, the same constants
//     `--version` prints) and written into the table by `tools/contentc/news.py`;
//   * the announcements are the `CHANGELOG.md` headings, compiled into
//     `native/generated/announcements.json` by that same script.
//
// The whole file therefore reads one local JSON document and draws it. There is no socket, no
// curl, no URL anywhere in this translation unit - the S8 report greps for that.
//
// Two halves, the same split the other screens use:
//   * the pure half (model + JSON + path resolution) has no SDL, so `news_test` runs in the
//     AuditOnly configuration;
//   * `renderNewsHeadless()` is the desktop half that draws the frames and writes the PNG, and
//     it is what the render test and (later) `--news` call.
//
// Degradation is explicit: a missing or broken table is not an exception, it is an answer -
// `{"screen":"news","entries":0,"available":false,"reason":"..."}`. A screen that throws when
// the generated tree is not there would take the launcher down with it.

#include <nlohmann/json.hpp>

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#ifdef PVZ_ENABLE_DESKTOP
namespace pvz {
class TextRenderer;
}
#endif

namespace pvz::news {

using Json = nlohmann::json;

/// One row of the table. `kind` is `build` for the compiled-in version line and `changelog`
/// for a `## <version> — <title>` heading.
struct NewsEntry {
    std::string id;
    std::string kind;
    std::string version;
    std::string title;
    /// `YYYY-MM-DD`, or empty for the `build` entry (a build has no release date).
    std::string date;
    std::vector<std::string> notes;

    bool isBuild() const { return kind == "build"; }
};

struct NewsModel {
    std::vector<NewsEntry> entries;
    /// `build.version` / `build.data` as written by the compiler.
    std::string version;
    std::string data;
    /// The content-addressed stamp and source file name, reported so the screen can show what
    /// it is drawing without claiming freshness it cannot prove.
    std::string generated;
    std::string source;
    /// The file that was read (empty when it was not found).
    std::filesystem::path file;
    bool available = false;
    /// Set only when `available` is false; always a sentence, never empty.
    std::string reason;
    /// Sum of `entries[].notes.size()`, for the JSON and the tests.
    std::size_t notes = 0;

    /// Parses one `announcements.json`. Throws `news: <path>: <reason>` on a missing file, a
    /// non-object root, a missing `entries` array, or an entry without `id`/`title` - a half
    /// read table would silently shrink the screen.
    static NewsModel loadFile(const std::filesystem::path& file);
};

/// Reads `<generatedDir>/announcements.json`. **Never throws**: a missing directory, a missing
/// file and a broken file all come back as `available == false` with a reason. This is the
/// entry the audit tests and any future `--news` use.
NewsModel loadNews(const std::filesystem::path& generatedDir);

/// The generated tree an announcements file lives in, resolved the way the rest of the CLI
/// resolves generated tables: `PVZ_GENERATED_DIR`, then `<root>/announcements.json`, then
/// `<root>/../native/generated`, then `<root>/../generated`, then a walk up from the current
/// directory looking for `native/generated/announcements.json`. Empty when nothing matches.
std::filesystem::path locateAnnouncements(const std::filesystem::path& contentRoot);

/// The wire format, shared by the audit tests and the renderer so the picture and the JSON
/// cannot disagree:
///   available:   `{"screen":"news","entries":N,"available":true,
///                  "items":[{"id","kind","version","title","date","notes":[..]}, ..],
///                  "build":{"version":..,"data":..},"generated":..,"source":..}`
///   unavailable: `{"screen":"news","entries":0,"available":false,"reason":"..."}`
Json newsJson(const NewsModel& model);

/// Layout constants the renderer and the tests share.
struct NewsLayout {
    static constexpr float kWidth = 1280.0f;
    static constexpr float kHeight = 720.0f;
    static constexpr float kCardLeft = 40.0f;
    static constexpr float kCardTop = 132.0f;
    static constexpr float kCardWidth = 1200.0f;
    static constexpr float kHeaderHeight = 40.0f;
    static constexpr float kNoteHeight = 26.0f;
    static constexpr float kCardGap = 12.0f;
    /// Notes start this far inside the card and stop this far short of its right edge.
    static constexpr float kNoteInset = 28.0f;
    static constexpr float kCardPadRight = 16.0f;
    /// The pixel size every note is drawn at, and the widest a note may be: a longer sentence is
    /// clipped with an ellipsis instead of running off the card and past the screen edge.
    static constexpr int kNotePixelSize = 18;
    static constexpr float kCardTextLimit = kCardWidth - kNoteInset - kCardPadRight;
};

#ifdef PVZ_ENABLE_DESKTOP
struct NewsOptions {
    /// Holds `ui/font_zh.ttc`.
    std::filesystem::path assetRoot;
    /// Optional frame capture: `.png` writes PNG, anything else BMP (the same rule as `--menu`).
    std::filesystem::path snapshot;
    /// >0 renders this many frames headlessly and returns; 0 runs the interactive window.
    int frames = 0;
};

/// Fits one note into `limit` pixels at `NewsLayout::kNotePixelSize`, ending a clipped line with
/// `…`. Whole UTF-8 sequences are dropped, never half a character. The renderer draws exactly what
/// this returns and `news_test` re-measures it, so "the note stays inside the card" is a checked
/// property rather than a look at the picture.
std::string fitNote(pvz::TextRenderer& text, const std::string& note,
                    float limit = NewsLayout::kCardTextLimit);

/// Draws every entry and returns `newsJson(model)`, so the picture and the wire format cannot
/// disagree. Throws when the font is missing (`font_zh.ttc` appears in the message): a screen
/// that silently draws no text is worse than one that refuses to start.
Json renderNewsHeadless(const NewsModel& model, const NewsOptions& options);

/// The CLI-facing entry: resolves the table from `contentRoot`, resolves the asset tree, draws
/// and returns the JSON. **Never throws** - when the table is missing it draws the "no local
/// announcements" card and returns the `available:false` document.
Json renderNewsHeadless(const std::filesystem::path& contentRoot, int frames,
                        const std::filesystem::path& snapshot);
#endif

}  // namespace pvz::news
