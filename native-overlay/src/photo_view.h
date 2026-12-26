#pragma once
#include <filesystem>
#include <memory>
#include "game_capture.h"

namespace lmap {

// One picture of a card, read on a thread of its own: the file may be on a slow disk, or gone
class PhotoView {
public:
    static constexpr int kMaxWidth = 780;  // twice the card, for the large sizes of the interface
    PhotoView();
    ~PhotoView();
    PhotoView(const PhotoView&) = delete;
    PhotoView& operator=(const PhotoView&) = delete;

    void want(const std::filesystem::path& file);  // empty: none. The same again: nothing
    std::shared_ptr<const Picture> current() const;  // of the file wanted; null until it is ready
    bool failed() const;
    bool waiting() const;

private:
    struct Work;
    std::shared_ptr<Work> m_work;
};

}  // namespace lmap
