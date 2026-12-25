#pragma once
#include <windows.h>
#include <cstdint>
#include <memory>
#include <vector>

namespace lmap {

struct Picture {
    int w = 0, h = 0;
    std::vector<uint8_t> bgra;
    uint64_t atMs = 0;
};

class PictureSource {
public:
    virtual ~PictureSource() = default;
    virtual bool grab(Picture& out) = 0;  // the picture of now; false: none
};

// The game's window alone (Windows Graphics Capture): neither the desktop, nor a notification, nor what this mod
// draws, which is in a window of its own. The middle of it in 16:9, 1280 pixels wide at most.
// nullptr: not possible here (always so on PengVIn).
std::unique_ptr<PictureSource> makeGameCapture(HWND game);

// Empty: failed. The thread needs COM.
std::vector<uint8_t> encodeJpeg(const Picture& p, float quality = 0.85f);

}  // namespace lmap
