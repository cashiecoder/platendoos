// applecatalog: metadata discovery and independently licensed local MP3s.
// Does not use rekordbox's Apple Music connection or change its protected playback code.
#include "../core/rbmod.h"
#include "../core/webui.h"
#include "applecatalog.h"
#include <algorithm>
#include <exception>
#include <filesystem>
#include <vector>

using namespace rbm;
namespace web = rbm::webui;
namespace ac = rbm::applecatalog;

namespace {
web::Window* win = nullptr;
std::vector<ac::Track> tracks;
std::string status = "Search for a track.", selected, readyPath;
bool busy = false;

// Keep the native model authoritative. The API returns flat song objects. Split only balanced
// objects inside the results array; whitespace inside strings and escaped quotes are preserved.
std::vector<ac::Track> parse(const std::string& body, const std::string& store) {
    std::vector<ac::Track> out;
    if (body.size() > 4 * 1024 * 1024) return out;
    std::string compact;
    bool quoted = false, escaped = false;
    for (char c : body) {
        if (quoted || (c != ' ' && c != '\t' && c != '\r' && c != '\n')) compact += c;
        if (escaped) escaped = false;
        else if (quoted && c == '\\') escaped = true;
        else if (c == '"') quoted = !quoted;
    }
    auto p = compact.find("\"results\":[");
    if (p == std::string::npos) return out;
    p += 11;
    size_t start = p, depth = 0;
    quoted = escaped = false;
    for (; p < compact.size() && out.size() < 50; ++p) {
        char c = compact[p];
        if (escaped) { escaped = false; continue; }
        if (quoted && c == '\\') { escaped = true; continue; }
        if (c == '"') { quoted = !quoted; continue; }
        if (quoted) continue;
        if (c == ']' && !depth) break;
        if (c == '{') { if (depth++ == 0) start = p; }
        if (c == '}' && depth && --depth == 0) {
            std::string obj = compact.substr(start, p-start+1);
            if (web::jsonGet(obj, "kind") != "song") continue;
            ac::Track t{web::jsonGet(obj, "trackId"), web::jsonGet(obj, "trackName"),
                        web::jsonGet(obj, "artistName"), web::jsonGet(obj, "collectionName"), store};
            if (!ac::validId(t.id) || t.title.empty() || t.artist.empty()) continue;
            if (std::none_of(out.begin(), out.end(), [&](const ac::Track& x) { return x.id == t.id; }))
                out.push_back(std::move(t));
        }
    }
    return out;
}

void refresh() {
    if (!win) return;
    auto rows = web::Json::array();
    for (const auto& t : tracks)
        rows.item(web::Json().add("id", t.id).add("title", t.title).add("artist", t.artist).add("album", t.album));
    web::post(win, web::Json().add("tracks", rows).add("selected", selected)
        .add("provider", service<ac::Acquire>("applecatalog.acquire") != nullptr)
        .add("busy", busy).add("ready", !readyPath.empty()).add("status", status)
        .add("decks", std::max(0, deckCount())).text());
}
void finish(std::string message) {
    busy = false; status = std::move(message); refresh();
}
void search(const std::string& term, const std::string& store) {
    if (term.empty() || term.size() > 640 || !ac::validStorefront(store)) {
        status = "Enter a search term and a two-letter lowercase storefront."; refresh(); return;
    }
    busy = true; tracks.clear(); selected.clear(); readyPath.clear(); status = "Searching Apple catalog…"; refresh();
    plat::background([term, store] {
        std::vector<ac::Track> found;
        std::string message;
        try {
            std::string body;
            int code = plat::httpGet("https://itunes.apple.com/search?media=music&entity=song&limit=50&country=" +
                                     store + "&term=" + ac::encode(term), &body, 20);
            if (code != 200) message = "Catalog search failed. Check your connection and retry.";
            else {
                found = parse(body, store);
                message = found.empty() ? "No matching songs returned." : std::to_string(found.size()) + " songs found.";
            }
        } catch (...) { message = "Catalog search failed. Please retry."; }
        plat::onMain([found = std::move(found), message = std::move(message)]() mutable {
            tracks = std::move(found); finish(std::move(message));
        });
    });
}

// Runs on a worker. No download URL, filename or filesystem path is accepted from the web view.
// The provider returns independently licensed bytes. Stable, content-addressed files are kept outside
// the disposable cache so a collection entry does not break when a cache is cleared.
void load(const std::string& deck);
void acquire(const std::string& id, const std::string& deck) {
    if (deck.size() != 1 || deck[0] < '0' || deck[0] > '9') return;
    int ch = deck[0] - '0';
    if (ch >= deckCount() || deckPlaying(ch) || deckLoading(ch)) {
        status = "Choose an idle deck before requesting a track."; refresh(); return;
    }
    std::string previous = deckPath(ch);
    auto it = std::find_if(tracks.begin(), tracks.end(), [&](const ac::Track& t) { return t.id == id; });
    if (it == tracks.end()) return;
    auto provider = service<ac::Acquire>("applecatalog.acquire");
    if (!provider) { status = "No licensed download provider configured."; refresh(); return; }
    ac::Track track = *it;
    selected = id; readyPath.clear(); busy = true; status = "Requesting licensed MP3…"; refresh();
    plat::background([track, provider, ch, deck, previous] {
        std::string path, message;
        try {
            ac::Download result;
            std::string error;
            if (!provider(track, &result, &error)) message = error.empty() ? "The provider could not supply this track." : web::utf8Prefix(error, 240);
            else if (!result.licensedForLocalUse) message = "The provider did not confirm persistent local-use rights.";
            else if (!ac::plausibleMp3(result.mp3)) message = "The provider did not return a valid-looking MP3.";
            else {
                std::string dir = plat::configDir() + "/licensed-music";
                std::filesystem::create_directories(plat::fsPath(dir));
                std::string digest = plat::sha256Hex(result.mp3.data(), result.mp3.size());
                std::string target = dir + "/" + track.storefront + "-" + track.id + "-" + digest + ".mp3";
                // Reuse a byte-identical file, but do not silently trust a pre-existing file.
                plat::FileInfo info;
                std::string old;
                bool same = plat::fileInfo(target, &info) && !info.isDir &&
                            info.size == result.mp3.size() && plat::readFile(target, &old) && old == result.mp3;
                if (same || plat::writeFileAtomic(target, result.mp3.data(), result.mp3.size(), true)) {
                    path = target;
                    message = "MP3 ready. Load it from its visible rekordbox collection row, or Show MP3 and drag the file onto a deck.";
                } else message = "Could not save the MP3. Check disk space and permissions.";
            }
        } catch (...) { message = "Acquisition failed. Check the provider and local storage."; }
        plat::onMain([path = std::move(path), message = std::move(message), ch, deck, previous]() mutable {
            readyPath = std::move(path); finish(std::move(message));
            if (readyPath.empty()) return;
            if (ch < deckCount() && !deckPlaying(ch) && !deckLoading(ch) && deckPath(ch) == previous) load(deck);
            else { status = "MP3 ready, but the selected deck changed. Choose an idle deck and load manually."; refresh(); }
        });
    });
}

bool fileReady() {
    plat::FileInfo info;
    if (!readyPath.empty() && plat::fileInfo(readyPath, &info) && !info.isDir && info.size > 0) return true;
    readyPath.clear(); status = "Local file is no longer available. Request it again."; refresh(); return false;
}
void load(const std::string& deck) {
    if (deck.size() != 1 || deck[0] < '0' || deck[0] > '9') return;
    int ch = deck[0] - '0';
    if (ch >= deckCount() || !fileReady()) return;
    if (deckPlaying(ch) || deckLoading(ch)) {
        status = "That deck is playing or loading. Choose an idle deck."; refresh(); return;
    }
    auto* lv = mainListViewer();
    if (lv) {
        // The supported helper takes an existing row, not a path. Do not forge database rows
        // or modify rekordbox's collection directly. Cap scanning to avoid stalling the UI.
        for (int i=0, n=std::min(5000, listRows(lv)); i<n; ++i) {
            auto* row = listRow(lv, i);
            auto* path = row ? trackPath(row) : nullptr;
            if (path && readyPath == path) {
                listLoadTrack(lv, ch, i);
                status = "Load requested on deck " + std::to_string(ch+1) + "."; refresh(); return;
            }
        }
    }
    plat::revealPath(readyPath);
    status = "Import or drag the MP3 from Finder/Explorer onto your deck. Automatic import of a new file is not wired up yet.";
    refresh();
}
void onMessage(const std::string& json) {
    auto cmd = web::jsonGet(json, "cmd");
    if (cmd == "ready") { refresh(); return; }
    if (busy || !modEnabled("applecatalog")) return;
    if (cmd == "search") search(web::jsonGet(json, "term"), web::jsonGet(json, "store"));
    else if (cmd == "acquire") acquire(web::jsonGet(json, "id"), web::jsonGet(json, "deck"));
    else if (cmd == "reveal" && fileReady()) plat::revealPath(readyPath);
    else if (cmd == "load") load(web::jsonGet(json, "deck"));
}
void open() {
    if (!modEnabled("applecatalog")) return;
    win = web::open("applecatalog", "applecatalog", "Apple catalog", 850, 580, onMessage);
    refresh();
}
void init() {
    settings::action("applecatalog", "applecatalog.open", "Browse Apple catalog",
                     "Find tracks and obtain independently licensed local MP3s.", open);
}
} // namespace

RBM_MOD({.name = "applecatalog", .init = init,
         .title = "Apple catalog", .about = "Browse song metadata and acquire independently licensed local tracks.",
         .area = "lists", .order = 70});
