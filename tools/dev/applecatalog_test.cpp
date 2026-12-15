// Standalone contract tests: c++ -std=c++20 tools/dev/applecatalog_test.cpp -o /tmp/applecatalog-test && /tmp/applecatalog-test
#include "../../mods/applecatalog.h"
#include <cassert>
#include <string>
using namespace rbm::applecatalog;

int main() {
    assert(encode("AC/DC & caf\xc3\xa9") == "AC%2FDC%20%26%20caf%C3%A9");
    assert(validId("12345") && !validId("") && !validId("../a") && !validId("1/2"));
    assert(validStorefront("us") && !validStorefront("US") && !validStorefront("../"));
    assert(!plausibleMp3(""));
    assert(!plausibleMp3("{\"error\":\"not entitled\"}"));
    assert(!plausibleMp3("ID3"));
    // Synthetic MPEG1 Layer III, 128kbps, 44.1kHz, unpadded, 417-byte frames.
    // These exercise header checks only, not decoder/audio validity.
    std::string frame(417, '\0');
    frame[0] = char(0xff); frame[1] = char(0xfb); frame[2] = char(0x90);
    assert(!plausibleMp3(frame));
    assert(plausibleMp3(frame + frame));
    assert(!plausibleMp3(frame + frame.substr(0, 4)));
    std::string tag("ID3\x04\0\0\0\0\0\0", 10);
    assert(!plausibleMp3(tag));
    assert(plausibleMp3(tag + frame + frame));
    tag[6] = char(0x80);
    assert(!plausibleMp3(tag + frame + frame));
    Download d;
    assert(!d.licensedForLocalUse);
}
