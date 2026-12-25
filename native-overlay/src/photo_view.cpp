#include "photo_view.h"
#ifdef _MSC_VER
#include <objbase.h>
#endif
#include <condition_variable>
#include <mutex>
#include <thread>
#include <utility>

namespace lmap {

struct PhotoView::Work {
    std::mutex mtx;
    std::condition_variable wake;
    std::filesystem::path wanted;
    std::shared_ptr<const Picture> picture;
    bool pending = false, failed = false, stopping = false, started = false;

    void run() {
#ifdef _MSC_VER
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
#endif
        std::unique_lock<std::mutex> lk(mtx);
        for (;;) {
            wake.wait(lk, [this] { return stopping || pending; });
            if (stopping) break;
            const auto file = wanted;
            lk.unlock();
            auto read = std::make_shared<Picture>();
            bool ok = false;
            try {
                ok = decodePhoto(file, kMaxWidth, *read);
            } catch (const std::exception&) {  // out of memory
            }
            lk.lock();
            if (file != wanted) continue;  // another one meanwhile
            pending = false;
            failed = !ok;
            if (ok) picture = std::move(read);
        }
        lk.unlock();
#ifdef _MSC_VER
        if (SUCCEEDED(com)) CoUninitialize();
#endif
    }
};

PhotoView::PhotoView() : m_work(std::make_shared<Work>()) {}

PhotoView::~PhotoView() {
    std::lock_guard<std::mutex> lk(m_work->mtx);
    m_work->stopping = true;
    m_work->wake.notify_all();
}

void PhotoView::want(const std::filesystem::path& file) {
    std::lock_guard<std::mutex> lk(m_work->mtx);
    if (file == m_work->wanted) return;
    m_work->wanted = file;
    m_work->picture.reset();
    m_work->failed = false;
    m_work->pending = !file.empty();
    if (file.empty()) return;
    if (!std::exchange(m_work->started, true)) std::thread([work = m_work] { work->run(); }).detach();
    m_work->wake.notify_all();
}

std::shared_ptr<const Picture> PhotoView::current() const {
    std::lock_guard<std::mutex> lk(m_work->mtx);
    return m_work->picture;
}
bool PhotoView::failed() const {
    std::lock_guard<std::mutex> lk(m_work->mtx);
    return m_work->failed;
}
bool PhotoView::waiting() const {
    std::lock_guard<std::mutex> lk(m_work->mtx);
    return m_work->pending;
}

}  // namespace lmap
