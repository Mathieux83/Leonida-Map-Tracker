#include "survey_recorder.h"
#include <windows.h>
#ifdef _MSC_VER
#include <objbase.h>
#endif
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <utility>
#include "vicehook_dyn.h"

namespace lmap {
namespace {
constexpr uint64_t kEveryMs = 1000, kIdleMs = 10000, kReopenMs = 5000, kRetryMs = 5000, kQuietMs = 2000, kOldMs = 6000,
                   kBeforeMs = 1000, kKeptMs = 60000;
constexpr double kDark = 6.0;  // out of 255; a street at night is about 15
constexpr size_t kPictures = 5;  // four before, one of now
constexpr size_t kMostWaiting = 200;
}  // namespace

struct SurveyRecorder::Work {
    using Shot = std::shared_ptr<const Picture>;
    struct Keep { uint32_t serial; uint64_t atMs; bool nowOnly; };
    struct Kept { std::vector<Shot> shots; std::vector<std::string> names; uint64_t sinceMs = 0; };  // names: those written

    Work(SurveyStore s, Open o) : store(std::move(s)), open(std::move(o)) {}

    std::mutex mtx;
    std::condition_variable wake;
    // Under the lock
    bool watching = false, forgetting = false, stopping = false, done = false;
    std::vector<Keep> keeps;
    std::vector<std::pair<uint32_t, SurveyRecord>> writes;
    std::vector<std::pair<SurveyRecord, std::string>> removals;
    std::vector<Result> results;
    // The thread's own
    SurveyStore store;
    Open open;
    std::unique_ptr<PictureSource> source;
    std::deque<Shot> last;
    std::unordered_map<uint32_t, Kept> kept;
    std::vector<SurveyRecord> unwritten;
    uint64_t grabNextMs = 0, openNextMs = 0, wantedMs = 0, quietUntilMs = 0, retryMs = 0;
    int misses = 0;

    void step(uint64_t nowMs, bool closing) {
        std::vector<Keep> newKeeps;
        std::vector<std::pair<uint32_t, SurveyRecord>> newWrites;
        std::vector<std::pair<SurveyRecord, std::string>> newRemovals;
        bool on = false;
        {
            std::lock_guard<std::mutex> lk(mtx);
            newKeeps.swap(keeps);
            newWrites.swap(writes);
            newRemovals.swap(removals);
            on = watching;
            if (std::exchange(forgetting, false)) {
                last.clear();
                quietUntilMs = nowMs + kQuietMs;  // the place there is still loading
            }
        }

        const bool want = !closing && (!newKeeps.empty() || (on && nowMs >= quietUntilMs));
        if (want) wantedMs = nowMs;
        if (source && (closing || nowMs > wantedMs + kIdleMs)) source.reset();
        if (want && !source && nowMs >= openNextMs) {
            openNextMs = nowMs + kReopenMs;
            misses = 0;
            source = open();
        }
        Shot fresh;
        if (want && source && (nowMs >= grabNextMs || !newKeeps.empty())) {
            grabNextMs = nowMs + kEveryMs;
            auto picture = std::make_shared<Picture>();
            if (source->grab(*picture)) {
                misses = 0;
                picture->atMs = nowMs;
                fresh = picture;
                last.push_back(std::move(picture));
                if (last.size() > kPictures) last.pop_front();
            } else if (++misses >= 3) {
                source.reset();
            }
        }

        for (const auto& k : newKeeps) {
            Kept& to = kept[k.serial];
            to.sinceMs = nowMs;
            if (k.nowOnly) {
                if (fresh) to.shots.push_back(fresh);
                continue;
            }
            for (const auto& shot : last) {
                if (shot->atMs + kOldMs >= k.atMs) to.shots.push_back(shot);
            }
            // The black screen of a card opening is no picture of the place, unless there is nothing else
            const auto dark = [](const Shot& s) { return brightness(*s) < kDark; };
            if (!std::all_of(to.shots.begin(), to.shots.end(), dark)) std::erase_if(to.shots, dark);
            // The main one: about a second before, the object is still there
            const auto off = [&](const Shot& s) {
                return std::llabs(static_cast<long long>(s->atMs) + static_cast<long long>(kBeforeMs) - static_cast<long long>(k.atMs));
            };
            const auto best = std::min_element(to.shots.begin(), to.shots.end(), [&](const Shot& a, const Shot& b) { return off(a) < off(b); });
            if (best != to.shots.end()) std::rotate(to.shots.begin(), best, best + 1);
        }

        std::vector<Result> told;
        for (auto& [serial, record] : newWrites) {
            Result result;
            result.serial = serial;
            record.photos.clear();
            if (const auto it = kept.find(serial); it != kept.end()) {
                int n = 0;
                for (const auto& shot : it->second.shots) {
                    const auto jpeg = encodeJpeg(*shot);
                    if (jpeg.empty()) continue;
                    if (!store.photoRoom(jpeg.size())) {
                        result.full = true;
                        break;
                    }
                    if (std::string name = store.writePhoto(record.id, n++, jpeg); !name.empty()) record.photos.push_back(std::move(name));
                }
                it->second.shots.clear();
                it->second.names.insert(it->second.names.end(), record.photos.begin(), record.photos.end());
                record.photos = it->second.names;  // a survey written again: the same ones
            }
            result.photos = static_cast<int>(record.photos.size());
            result.written = unwritten.empty() && store.append(record);
            result.record = record;
            if (!result.written && unwritten.size() < kMostWaiting) {
                if (unwritten.empty()) retryMs = nowMs + kRetryMs;
                unwritten.push_back(std::move(record));
            }
            told.push_back(std::move(result));
        }
        for (auto& [record, photo] : newRemovals) {
            std::erase(record.photos, photo);
            if (store.append(record)) store.removePhoto(photo);
        }
        if (!unwritten.empty() && (closing || nowMs >= retryMs)) {  // in their order
            retryMs = nowMs + kRetryMs;
            size_t n = 0;
            while (n < unwritten.size() && store.append(unwritten[n])) ++n;
            unwritten.erase(unwritten.begin(), unwritten.begin() + static_cast<std::ptrdiff_t>(n));
        }
        std::erase_if(kept, [&](const auto& k) { return nowMs > k.second.sinceMs + kKeptMs; });
        if (!told.empty()) {
            std::lock_guard<std::mutex> lk(mtx);
            results.insert(results.end(), told.begin(), told.end());
        }
    }

    void run() {
#ifdef _MSC_VER
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
        for (bool closing = false; !closing;) {
            {
                std::unique_lock<std::mutex> lk(mtx);
                wake.wait_for(lk, std::chrono::milliseconds(100), [this] { return stopping || !keeps.empty() || !writes.empty() || !removals.empty(); });
                closing = stopping;
            }
            try {
                step(GetTickCount64(), closing);
            } catch (const std::exception& e) {  // out of memory, disk: never the game's trouble
                vh::log("Survey: %s", e.what());
            }
        }
        source.reset();
#ifdef _MSC_VER
        CoUninitialize();
#endif
        std::lock_guard<std::mutex> lk(mtx);
        done = true;
        wake.notify_all();
    }
};

SurveyRecorder::SurveyRecorder(SurveyStore store, Open open, bool ownThread)
    : m_work(std::make_shared<Work>(std::move(store), std::move(open))) {
    if (ownThread) std::thread([work = m_work] { work->run(); }).detach();
    else m_work->done = true;
}

SurveyRecorder::~SurveyRecorder() { stop(); }

void SurveyRecorder::watch(bool on) {
    std::lock_guard<std::mutex> lk(m_work->mtx);
    m_work->watching = on;
}

void SurveyRecorder::forget() {
    std::lock_guard<std::mutex> lk(m_work->mtx);
    m_work->forgetting = true;
}

void SurveyRecorder::keep(uint32_t serial, uint64_t atMs, bool nowOnly) {
    std::lock_guard<std::mutex> lk(m_work->mtx);
    m_work->keeps.push_back({serial, atMs, nowOnly});
    m_work->wake.notify_all();
}

void SurveyRecorder::write(uint32_t serial, SurveyRecord record) {
    std::lock_guard<std::mutex> lk(m_work->mtx);
    m_work->writes.emplace_back(serial, std::move(record));
    m_work->wake.notify_all();
}

void SurveyRecorder::removePhoto(SurveyRecord record, const std::string& photo) {
    std::lock_guard<std::mutex> lk(m_work->mtx);
    m_work->removals.emplace_back(std::move(record), photo);
    m_work->wake.notify_all();
}

std::vector<SurveyRecorder::Result> SurveyRecorder::takeResults() {
    std::lock_guard<std::mutex> lk(m_work->mtx);
    return std::exchange(m_work->results, {});
}

void SurveyRecorder::stop() {
    std::unique_lock<std::mutex> lk(m_work->mtx);
    m_work->stopping = true;
    m_work->wake.notify_all();
    m_work->wake.wait_for(lk, std::chrono::seconds(2), [this] { return m_work->done; });
}

void SurveyRecorder::step(uint64_t nowMs, bool closing) { m_work->step(nowMs, closing); }

}  // namespace lmap
