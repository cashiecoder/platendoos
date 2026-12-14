// A portable platendoos (the patcher's portable copy, for a USB stick) and the full paths in its settings.
//
// Moved: rekordbox writes full paths into its settings at its first start (its library's folder, the recordings',
// the sampler's...), so they name the drive and folder the copy was in then. When it has moved since (another drive
// letter or volume name on another computer, a renamed folder), they are changed to where it is now, before
// rekordbox starts and reads them; else rekordbox would look for its library where the copy used to be (or make a
// new, empty one). Where that was comes from rekordbox's own masterDbDirectory (<data>/<library folder>/rekordbox,
// as the portable copy gave it), so nothing of ours has to remember a path (followMove: tools/win/launcher.cpp and
// core/plat_mac.mm portableStart).
//
// Taken along: a copy that starts with this computer's rekordbox library and settings (the patcher's option) gets
// the same change once, when it is made: this computer's folders become the copy's (swapPaths, from the patcher).
//
// First start: rekordbox's first start for a user on a computer sets up its licence store with an administrator's
// rights (its rbinit helper; macOS asks for an administrator's password in the middle of the start, Windows asks
// through UAC), and then writes a mark into activations.xml in its settings folder, next to its login. A portable
// copy has its own settings folder, without that mark.
//  - macOS: the store is the Mac's, outside any home folder. The mark alone (nothing of the login) is copied from
//    the Mac's own rekordbox before each start, and taken out again on a Mac that has neither it nor this copy's
//    own first start behind it (firstStart).
//  - Windows: the store is in ProgramData, which a copy has of its own in data\, and there rekordbox makes it by
//    itself without rbinit (the folder is the copy's: no administrator needed). rbinit would only ask for an
//    administrator and set up the PC's own store, which the copy never reads. So a copy has the mark from its
//    first start on (firstStartDone). Run under Wine (rekordbox 7.2.20, 2026-12-14); not on a PC.
//
// Header only, plain C++ (the Windows launcher is built without the rest of core).
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace rbm::portable {

inline std::string u8(const std::filesystem::path& p) {
    auto s = p.u8string();
    std::string out(s.begin(), s.end());
    for (char& c : out) if (c == '\\') c = '/';
    return out;
}

inline bool sameText(const std::string& a, const std::string& b) {  // (ASCII case: drive letters)
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) return false;
    return true;
}

// Where rekordbox keeps things in the folder it has as its home (a portable copy's data folder).
struct Layout {
    const char* settings;  // Pioneer's settings folder: rekordbox6/rekordbox3.settings is in it
    const char* library;   // Pioneer's library folder: rekordbox/master.db is in it (masterDbDirectory names <library>/rekordbox)
    const char* mods;      // the mods' folder (config.txt)
};
inline constexpr Layout kMac{"Library/Application Support/Pioneer", "Library/Pioneer", "Library/Application Support/rekordbox-mods"};
inline constexpr Layout kWindows{"AppData/Roaming/Pioneer", "AppData/Roaming/Pioneer", "AppData/Roaming/rekordbox-mods"};

inline bool readText(const std::filesystem::path& p, std::string* out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out->assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

// (written next to the file and moved over it: never half a file)
inline bool writeText(const std::filesystem::path& p, const std::string& text) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path tmp = p;
    tmp += ".platendoos-new";
    {
        std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
        o.write(text.data(), (std::streamsize)text.size());
        if (!o) {
            o.close();
            fs::remove(tmp, ec);
            return false;
        }
    }
    fs::rename(tmp, p, ec);
    if (ec) fs::remove(tmp, ec);
    return !ec;
}

// rekordbox's settings are JUCE's XML: a character outside its plain set is written as &#<code point>; (a home
// folder with an accent in its name), and & " < > by name.
inline void appendUtf8(std::string& out, unsigned long c) {
    if (c < 0x80) out += (char)c;
    else if (c < 0x800) out += (char)(0xC0 | (c >> 6)), out += (char)(0x80 | (c & 0x3F));
    else if (c < 0x10000) out += (char)(0xE0 | (c >> 12)), out += (char)(0x80 | ((c >> 6) & 0x3F)), out += (char)(0x80 | (c & 0x3F));
    else out += (char)(0xF0 | (c >> 18)), out += (char)(0x80 | ((c >> 12) & 0x3F)), out += (char)(0x80 | ((c >> 6) & 0x3F)), out += (char)(0x80 | (c & 0x3F));
}
inline std::string xmlPlain(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        size_t end = s[i] == '&' ? s.find(';', i) : std::string::npos;
        if (end == std::string::npos || end - i > 10) {
            out += s[i++];
            continue;
        }
        std::string name = s.substr(i + 1, end - i - 1);
        if (name == "amp") out += '&';
        else if (name == "quot") out += '"';
        else if (name == "apos") out += '\'';
        else if (name == "lt") out += '<';
        else if (name == "gt") out += '>';
        else if (name.size() > 1 && name[0] == '#') appendUtf8(out, name[1] == 'x' ? strtoul(name.c_str() + 2, nullptr, 16) : strtoul(name.c_str() + 1, nullptr, 10));
        else {
            out += s[i++];
            continue;
        }
        i = end + 1;
    }
    return out;
}
inline std::string xmlEscaped(const std::string& s) {
    static const std::string plain = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .,;:-()_+=?!$#@[]/|*%~{}'\\";
    std::string out;
    for (size_t i = 0; i < s.size();) {
        unsigned char b = (unsigned char)s[i];
        int len = b < 0x80 ? 1 : (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : (b >> 3) == 30 ? 4 : 1;
        if (i + len > s.size()) len = 1;
        unsigned long c = len == 1 ? b : b & (0xFF >> (len + 1));
        for (int k = 1; k < len; k++) c = (c << 6) | ((unsigned char)s[i + k] & 0x3F);
        i += len;
        if (c < 0x80 && plain.find((char)c) != std::string::npos) out += (char)c;
        else if (c == '&') out += "&amp;";
        else if (c == '"') out += "&quot;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else out += "&#" + std::to_string(c) + ";";
    }
    return out;
}

// The folder rekordbox's library is in, as its settings file says (/ between the folders; "" without one).
inline std::string masterDbDir(const std::filesystem::path& settingsFile) {
    std::string text;
    if (!readText(settingsFile, &text)) return "";
    const std::string key = "name=\"masterDbDirectory\" val=\"";
    size_t a = text.find(key);
    if (a == std::string::npos) return "";
    a += key.size();
    std::string dir = xmlPlain(text.substr(a, text.find('"', a) - a));
    for (char& c : dir) if (c == '\\') c = '/';
    while (dir.size() > 1 && dir.back() == '/') dir.pop_back();
    return dir;
}

// The files full paths are kept in: rekordbox's settings (small text files in its two folders; not the analysis
// files of its library's share folder, thousands of them) and the mods' config.
inline std::vector<std::filesystem::path> textFiles(const std::filesystem::path& data, const Layout& l) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<fs::path> files{data / fs::path(l.mods) / "config.txt"};
    std::vector<fs::path> dirs{data / fs::path(l.settings)};
    if (std::string(l.library) != l.settings) dirs.push_back(data / fs::path(l.library));
    for (const fs::path& dir : dirs)
        for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (it->is_directory(ec)) {
                if (it->path().filename() == "share") it.disable_recursion_pending();
                continue;
            }
            std::string ext = it->path().extension().string();
            for (char& c : ext) c = (char)tolower((unsigned char)c);
            if (it->is_regular_file(ec) && it->file_size(ec) < (8u << 20) && (ext == ".settings" || ext == ".xml" || ext == ".json" || ext == ".txt"))
                files.push_back(it->path());
        }
    return files;
}

// Changes the folders of fromTo (full paths, / between the folders; the first that fits wins, so a folder inside
// another one goes first) in those files, in each way a path is written: with / , with \ , with \\ (JSON), and as
// rekordbox's XML writes it. Whole folder names only, and only at the start of a path. One pass over each file:
// what was put in is never changed again (a copy made inside the home folder it takes its paths from).
inline void swapPaths(const std::vector<std::filesystem::path>& files, const std::vector<std::pair<std::string, std::string>>& fromTo) {
    namespace fs = std::filesystem;
    auto with = [](const std::string& p, const char* sep) {
        std::string out;
        for (char c : p) c == '/' ? out += sep : out += c;
        return out;
    };
    std::vector<std::pair<std::string, std::string>> swaps;
    for (auto& [from, to] : fromTo) {
        if (from.empty() || sameText(from, to)) continue;
        for (const char* sep : {"/", "\\", "\\\\"}) {
            swaps.push_back({with(from, sep), with(to, sep)});
            std::string x = xmlEscaped(swaps.back().first);
            if (sep[1] == 0 && x != swaps.back().first) swaps.push_back({x, xmlEscaped(swaps.back().second)});
        }
    }
    if (swaps.empty()) return;
    auto lower = [](char c) { return (char)tolower((unsigned char)c); };
    for (const fs::path& f : files) {
        std::string s, out;
        if (!readText(f, &s)) continue;
        bool changed = false;
        for (size_t i = 0; i < s.size();) {
            const std::pair<std::string, std::string>* hit = nullptr;
            // (not in the middle of a longer path or name: /Volumes/x/Users/me is not /Users/me)
            char before = i ? s[i - 1] : '"';
            if (!isalnum((unsigned char)before) && before != '.' && before != '_' && before != '-' && !((unsigned char)before & 0x80))
                for (auto& sw : swaps) {
                    const std::string& from = sw.first;
                    if (lower(s[i]) != lower(from[0]) || s.size() - i < from.size()) continue;
                    size_t k = 1;
                    while (k < from.size() && lower(s[i + k]) == lower(from[k])) k++;
                    if (k < from.size()) continue;
                    char next = i + from.size() < s.size() ? s[i + from.size()] : '"';
                    if (next != '/' && next != '\\' && next != '"' && next != '<' && next != '\r' && next != '\n') continue;
                    hit = &sw;
                    break;
                }
            if (!hit) {
                out += s[i++];
                continue;
            }
            out += hit->second;
            i += hit->first.size();
            changed = true;
        }
        if (changed) writeText(f, out);
    }
}

// data: the portable copy's data folder now.
inline void followMove(const std::filesystem::path& data, const Layout& l) {
    std::string was = masterDbDir(data / std::filesystem::path(l.settings) / "rekordbox6" / "rekordbox3.settings");
    std::string tail = "/" + std::string(l.library) + "/rekordbox";
    if (was.size() <= tail.size() || !sameText(was.substr(was.size() - tail.size()), tail)) return;  // (moved by hand: left alone)
    was.resize(was.size() - tail.size());
    std::string now = u8(data);
    if (sameText(was, now)) return;
    swapPaths(textFiles(data, l), {{was, now}});
}

// The "first start done" marks of an activations.xml: its <init_done .../> elements, as written.
inline std::vector<std::string> initMarks(const std::string& xml) {
    std::vector<std::string> out;
    for (size_t a = 0; (a = xml.find("<init_done", a)) != std::string::npos;) {
        size_t b = xml.find('>', a);
        if (b == std::string::npos) break;
        out.push_back(xml.substr(a, b + 1 - a));
        a = b + 1;
    }
    return out;
}

// An activations.xml (mine; "" for none yet) with these marks added. version: the <version .../> element for a new file.
inline std::string withInitMarks(std::string mine, const std::vector<std::string>& marks, const std::string& version = "") {
    std::string add;
    for (const std::string& m : marks) add += "  " + m + "\n";
    size_t end = mine.rfind("</activation_info>");
    if (end == std::string::npos)
        return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n\n<activation_info>\n  " + (version.empty() ? std::string("<version value=\"6.0\"/>") : version) + "\n" + add + "</activation_info>\n";
    while (end && (mine[end - 1] == ' ' || mine[end - 1] == '\t')) end--;  // (the closing tag's own indent)
    mine.insert(end, add);
    return mine;
}

// Windows, before each start of a portable copy: the copy's activations.xml says rekordbox's first start is done,
// as rekordbox itself writes it (see the top of this file). Nothing when it says so already.
inline void firstStartDone(const std::filesystem::path& data, const Layout& l) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path file = data / fs::path(l.settings) / "rekordbox6" / "activations.xml";
    std::string mine;
    readText(file, &mine);
    if (!initMarks(mine).empty()) return;
    fs::create_directories(file.parent_path(), ec);
    writeText(file, withInitMarks(mine, {"<init_done feature=\"RB_ENTRY\" version=\"\"/>"}));
}

// macOS, before each start of a portable copy. own: Pioneer's settings folder of this computer's own rekordbox ("" when
// unknown), data: the copy's data folder, machine: something that names this computer (any text; "" when unknown).
//  - this computer's rekordbox has the mark and the copy hasn't: the copy gets it (rekordbox's first start was done
//    here, the copy needn't ask for an administrator again).
//  - this computer's rekordbox hasn't, the copy has, and the copy never started on this computer: the copy's is
//    taken out, so that rekordbox does its first start here as it would by itself (it writes the mark again).
// The computers the copy has started on are kept, one line each and not by name, in first-start.txt in the mods'
// folder of the copy.
inline void firstStart(const std::filesystem::path& own, const std::filesystem::path& data, const Layout& l, const std::string& machine) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path file = data / fs::path(l.settings) / "rekordbox6" / "activations.xml", note = data / fs::path(l.mods) / "first-start.txt";
    std::string theirs, mine, seen, id;
    if (!own.empty()) readText(own / "rekordbox6" / "activations.xml", &theirs);
    readText(file, &mine);
    readText(note, &seen);
    if (!machine.empty()) {
        unsigned long long h = 1469598103934665603ull;  // (FNV-1a)
        for (unsigned char c : machine) h = (h ^ c) * 1099511628211ull;
        char hex[17];
        snprintf(hex, sizeof hex, "%016llx", h);
        id = hex;
    }
    bool known = id.empty() || seen.find(id) != std::string::npos;
    std::vector<std::string> here = initMarks(theirs), have = initMarks(mine);
    if (!here.empty() && have.empty()) {
        size_t v = theirs.find("<version"), ve = v == std::string::npos ? v : theirs.find('>', v);
        fs::create_directories(file.parent_path(), ec);
        writeText(file, withInitMarks(mine, here, ve == std::string::npos ? "" : theirs.substr(v, ve + 1 - v)));
    } else if (here.empty() && !have.empty() && !known && !seen.empty()) {
        for (const std::string& m : have) {
            size_t a = mine.find(m), b = a + m.size();
            if (a == std::string::npos) continue;
            while (a && (mine[a - 1] == ' ' || mine[a - 1] == '\t')) a--;
            if (b < mine.size() && mine[b] == '\r') b++;
            if (b < mine.size() && mine[b] == '\n') b++;
            mine.erase(a, b - a);
        }
        writeText(file, mine);
    }
    if (!known) {
        fs::create_directories(note.parent_path(), ec);
        if (!seen.empty() && seen.back() != '\n') seen += '\n';
        writeText(note, seen + id + "\n");
    }
}

}  // namespace rbm::portable
