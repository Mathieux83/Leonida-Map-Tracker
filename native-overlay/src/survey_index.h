#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include "map_data.h"
#include "survey_store.h"

namespace lmap {

// What a survey says of its marker's place
enum class Correction {
    None,       // nothing, or as good as the survey itself
    Automatic,  // the marker is moved there
    ToConfirm,  // the card offers it
};

// Taken by hand, the player beside them: the 18 series of trading cards and the gold doubloons. Not the basketball
// hoops (thrown at from afar: 12 m in game), the book swaps, nor the flamingos until it is seen how they are taken.
bool preciseCategory(const Marker& m);
// Compared with the data's own place of the marker, never the corrected one
Correction correctionFor(const SurveyRecord& r, const Marker& m);

// The surveys of each marker
class SurveyIndex {
public:
    void load(const std::vector<SurveyRecord>& records);
    void add(const SurveyRecord& r);  // the same id again: takes its place, or takes it away (cancelled)
    // File names, the one chosen first, then those of the photo key, then the main one of each pickup, then the others,
    // and last those of the photo key taken a few steps away from the pickup
    std::vector<std::string> photos(const std::string& marker, const std::string& main) const;
    // The survey to place the marker by, nullptr: none. The latest one that needs no confirmation, else the latest
    const SurveyRecord* best(const Marker& m) const;
    const SurveyRecord* withPhoto(const std::string& marker, const std::string& photo) const;
    std::vector<std::string> markers() const;

private:
    std::unordered_map<std::string, std::vector<SurveyRecord>> m_byMarker;  // oldest first
};

}  // namespace lmap
