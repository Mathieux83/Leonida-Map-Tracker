#pragma once
#include <functional>
#include <memory>
#include <vector>
#include "game_capture.h"
#include "survey_store.h"

namespace lmap {

// Surveys: takes a picture a second while asked to, keeps the last ones, and writes the surveys. All on a thread
// of its own, of low priority: no call here waits for the graphics card or the disk (but stop, two seconds at most).
class SurveyRecorder {
public:
    using Open = std::function<std::unique_ptr<PictureSource>()>;
    struct Result {
        uint32_t serial = 0;
        int photos = 0;
        bool written = false;  // false: the file cannot be written now, tried again every five seconds
        bool full = false;     // no picture kept: the limit is reached
        SurveyRecord record;   // as written, its pictures named
    };

    SurveyRecorder(SurveyStore store, Open open, bool ownThread = true);
    ~SurveyRecorder();
    SurveyRecorder(const SurveyRecorder&) = delete;
    SurveyRecorder& operator=(const SurveyRecorder&) = delete;

    void watch(bool on);
    void forget();  // the player was moved elsewhere: the pictures taken before are of another place
    // The last pictures are kept for this survey, with one of now. nowOnly: that one alone (the photo key)
    void keep(uint32_t serial, uint64_t atMs, bool nowOnly = false);
    void write(uint32_t serial, SurveyRecord record);
    // The survey again, without one of its pictures, which is then deleted
    void removePhoto(SurveyRecord record, const std::string& photo);
    std::vector<Result> takeResults();
    void stop();  // what waits is written first

    void step(uint64_t nowMs, bool closing = false);  // what the thread does; called by the tests alone otherwise

private:
    struct Work;
    std::shared_ptr<Work> m_work;  // shared with the thread, which may outlive this
};

}  // namespace lmap
