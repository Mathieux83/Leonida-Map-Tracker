#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace lmap {

// How the marker of a survey was found: written "aucun", "proche", "appris", "exact"
enum class MarkerLink { None, Near, Learnt, Exact };

struct SurveyRecord {
    std::string id;            // "20261225-204512-3": date, time, number
    bool byKey = false;        // the photo key, not a pickup
    uint32_t hash = 0;         // the game's id, 0: not known
    uint32_t category = 0;
    std::string marker;        // progress key, empty: none
    MarkerLink link = MarkerLink::None;
    double x = 0.0, y = 0.0, z = 0.0;  // where the player stood
    float headingRad = 0.0f, speedMs = 0.0f;
    bool onFoot = true;
    uint32_t gameBuild = 0;
    std::vector<std::string> photos;   // file names, the main one first
    bool cancelled = false;    // not a pickup after all: takes back the lines of that id

    bool operator==(const SurveyRecord&) const = default;
};

// Folder "releves" beside progress.json: releves.jsonl, only ever added to, and photos/.
// A survey is written as soon as possible, then again once complete: the last line of an id is the right one.
// Nothing leaves the computer. Not for two threads at once.
class SurveyStore {
public:
    static constexpr uint64_t kMaxPhotoBytes = 1ull << 30;
    explicit SurveyStore(std::filesystem::path folder, uint64_t maxPhotoBytes = kMaxPhotoBytes);

    static std::string toJson(const SurveyRecord& r);
    static bool parse(const std::string& line, SurveyRecord& out);
    bool append(const SurveyRecord& r);
    std::vector<SurveyRecord> readAll() const;  // the last line of each id, those taken back left out

    bool photoRoom(uint64_t bytes);
    // The file's name; empty: not written
    std::string writePhoto(const std::string& id, int n, const std::vector<uint8_t>& jpeg);

    // Taken away by the player
    bool removePhoto(const std::string& name);

private:
    std::filesystem::path m_folder;
    uint64_t m_max;
    uint64_t m_photoBytes = 0;
    bool m_counted = false;
};

}  // namespace lmap
