// loadPictureRgba on PengVIn (../../src/tile_manager.h): the pixels handed to VISE for the mod's icons on the game's
// blips (issue 28). Linked with the objects build.sh leaves in build/.
// Usage: test_picture <icons folder> <writable folder>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../../src/tile_manager.h"

namespace {
int failures = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++failures;
}

// A 2x2 RGBA PNG, written by another program (Python's zlib): opaque red, half green / clear blue, opaque white
const uint8_t kPng[] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
    0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x06, 0x00, 0x00, 0x00, 0x72, 0xb6, 0x0d,
    0x24, 0x00, 0x00, 0x00, 0x19, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8, 0xcf, 0xc0, 0xf0,
    0x9f, 0xe1, 0x04, 0x43, 0x03, 0x03, 0x03, 0x43, 0x14, 0xc3, 0x7f, 0x20, 0x00, 0x00, 0x39, 0x65,
    0x07, 0x9d, 0x26, 0xe2, 0xe2, 0x5a, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42,
    0x60, 0x82,
};
}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    const std::filesystem::path icons = argv[1], tmp = argv[2];

    const auto small = tmp / "icône.png";
    std::ofstream(small, std::ios::binary).write(reinterpret_cast<const char*>(kPng), sizeof(kPng));
    std::vector<uint8_t> px;
    int w = 0, h = 0;
    // Straight alpha, R G B A, top row first: as VISE takes it
    const std::vector<uint8_t> expected = {255, 0, 0, 255, 0, 200, 0, 128, 0, 0, 90, 0, 255, 255, 255, 255};
    check(lmap::loadPictureRgba(small, px, w, h) && w == 2 && h == 2 && px == expected, "a picture is read as straight RGBA");
    check(!lmap::loadPictureRgba(tmp / "no_such.png", px, w, h), "a missing picture is refused");

    // Every theme's atlas, under the name the overlay asks for
    for (int i = 0; i < lmap::Config::kIconAtlases; ++i) {
        const std::string name = std::string(lmap::Config::iconAtlasName(i)) + "_atlas.png";
        px.clear();
        w = h = 0;
        const bool read = lmap::loadPictureRgba(icons / name, px, w, h);
        check(read && w > 0 && h > 0 && px.size() == static_cast<size_t>(w) * h * 4, name + " is read");
    }
    std::printf("%s\n", failures ? "PICTURE TEST FAILED" : "picture test passed");
    return failures ? 1 : 0;
}
