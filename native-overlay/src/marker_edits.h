#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include "safe_file.h"

namespace lmap {

// What the player changed of a marker, over the data's own, which are never written
struct MarkerEdit {
    bool hasPlace = false;
    bool byHand = false;     // placed with the card's button, not by a survey alone
    bool original = false;   // the player asked for the data's own place back: no survey moves it again
    double x = 0.0, y = 0.0, z = 0.0;  // z: the player's own height there
    std::string survey;      // the survey the place comes from
    std::string note, noteLanguage, noteDate;  // UTF-8
    std::string mainPhoto;

    bool empty() const { return !hasPlace && !original && note.empty() && mainPhoto.empty(); }
    bool operator==(const MarkerEdit&) const = default;
};

// releves/fiches.json, by progress key. Those of markers the data no longer have are kept.
class MarkerEdits {
public:
    // Damaged: the copy of before is taken, the damaged file kept as "fiches.json.damaged"
    FileRead load(const std::filesystem::path& path, DWORD waitMs = 1000);
    // False: not written now, tried again by retry(). Never over a file that could not be read.
    bool save();
    // True: a file held until now has just been read, what it holds is to be shown
    bool retry();
    // There, but not read yet: what is missing here may be in it
    bool locked() const { return m_locked; }
    const MarkerEdit* find(const std::string& key) const {
        const auto it = m_edits.find(key);
        return it == m_edits.end() ? nullptr : &it->second;
    }
    MarkerEdit& edit(const std::string& key) { return m_edits[key]; }  // followed by save()
    const std::unordered_map<std::string, MarkerEdit>& all() const { return m_edits; }

private:
    static bool parse(const std::string& text, std::unordered_map<std::string, MarkerEdit>& out);
    std::string text() const;
    void take(const std::string& text);  // the file's, under what was changed since; damaged: the copy of before
    std::unordered_map<std::string, MarkerEdit> m_edits;
    std::filesystem::path m_path;
    bool m_locked = false;   // there, not read yet
    bool m_unsaved = false;
};

}  // namespace lmap
