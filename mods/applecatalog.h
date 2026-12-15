#pragma once
// Catalog metadata is discovery only. A separate provider must independently license full MP3 downloads
// and persistent local DJ use. No Apple Music streams, previews, credentials or DRM are used for audio.
#include <string>
#include <cstdint>
#include <cstddef>

namespace rbm::applecatalog {
struct Track {
    std::string id, title, artist, album, storefront;
};
struct Download {
    std::string mp3;
    bool licensedForLocalUse = false;
};
// Implement in a separate mod and register as "applecatalog.acquire". Called on a background worker.
// Return false with a user-safe explanation if unavailable, ambiguous or not entitled.
// A true return is not enough: licensedForLocalUse must explicitly confirm persistent local use.
using Acquire = bool (*)(const Track&, Download*, std::string* error);

inline constexpr size_t maxBytes = 100 * 1024 * 1024;
inline std::string encode(const std::string& s) {
    const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') out += char(c);
        else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
    }
    return out;
}
inline bool validId(const std::string& s) {
    if (s.empty() || s.size() > 24) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    return true;
}
inline bool validStorefront(const std::string& s) {
    return s.size() == 2 && s[0] >= 'a' && s[0] <= 'z' && s[1] >= 'a' && s[1] <= 'z';
}
// Conservative MPEG Layer III frame-header sanity check (not a full decoder). Reject obvious error
// bodies and incomplete first frames, including ID3-only responses.
inline bool plausibleMp3(const std::string& s) {
    if (s.size() < 4 || s.size() > maxBytes) return false;
    const auto b = [&](size_t i) { return static_cast<unsigned char>(s[i]); };
    size_t p = 0;
    if (s.compare(0, 3, "ID3") == 0) {
        if (s.size() < 10 || b(3) < 2 || b(3) > 4) return false;
        for (size_t i = 6; i < 10; ++i) if (b(i) & 128) return false;
        p = 10 + (size_t(b(6)) << 21) + (size_t(b(7)) << 14) + (size_t(b(8)) << 7) + b(9);
        if (b(3) == 4 && (b(5) & 16)) p += 10;
    }
    auto frame = [&](size_t at) -> size_t {
        if (at > s.size() || s.size() - at < 4 || b(at) != 255 || (b(at+1) & 224) != 224) return 0;
        unsigned version = (b(at+1) >> 3) & 3, layer = (b(at+1) >> 1) & 3;
        unsigned bitrate = b(at+2) >> 4, rate = (b(at+2) >> 2) & 3;
        if (version == 1 || layer != 1 || !bitrate || bitrate == 15 || rate == 3) return 0;
        constexpr int v1[] = {0,32,40,48,56,64,80,96,112,128,160,192,224,256,320};
        constexpr int v2[] = {0,8,16,24,32,40,48,56,64,80,96,112,128,144,160};
        constexpr int rates[] = {44100,48000,32000};
        int hz = rates[rate] / (version == 3 ? 1 : version == 2 ? 2 : 4);
        size_t n = (version == 3 ? 144000 : 72000) * (version == 3 ? v1[bitrate] : v2[bitrate]) / hz
                   + ((b(at+2) >> 1) & 1);
        return n <= s.size() - at ? n : 0;
    };
    size_t n = frame(p);
    return n && frame(p+n); // at least two complete consecutive frames
}
} // namespace rbm::applecatalog
