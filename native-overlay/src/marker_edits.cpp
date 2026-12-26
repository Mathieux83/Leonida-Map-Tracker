#include "marker_edits.h"
#include <cstdio>
#include <map>
#include <utility>
#include "json_mini.h"
#include "vicehook_dyn.h"

namespace lmap {

bool MarkerEdits::parse(const std::string& text, std::unordered_map<std::string, MarkerEdit>& out) {
    Json root;
    if (!Json::parse(text, root) || !root.isObject()) return false;
    const auto yes = [](const Json& j, const char* key) {
        const Json* v = j.get(key);
        return v && v->isBool() && v->b;
    };
    for (const auto& [key, j] : root.obj) {
        if (!j.isObject()) continue;
        MarkerEdit e;
        if (const Json* place = j.get("position"); place && place->isObject()) {
            e.hasPlace = true;
            e.x = place->getNumber("x");
            e.y = place->getNumber("y");
            e.z = place->getNumber("z");
            e.byHand = yes(*place, "choisie");
            e.survey = place->getString("releve");
        }
        e.original = yes(j, "origine");
        if (const Json* note = j.get("note"); note && note->isObject()) {
            e.note = note->getString("texte");
            e.noteLanguage = note->getString("langue");
            e.noteDate = note->getString("date");
        }
        e.mainPhoto = j.getString("photo");
        out.emplace(key, std::move(e));
    }
    return true;
}

std::string MarkerEdits::text() const {
    std::map<std::string, const MarkerEdit*> sorted;
    for (const auto& [key, e] : m_edits) if (!e.empty()) sorted.emplace(key, &e);
    std::string out = "{";
    for (const auto& [key, e] : sorted) {
        out += (out.size() > 1 ? ",\n" : "\n") + Json::escape(key) + ":{";
        std::string body;
        const auto add = [&body](const std::string& part) { body += (body.empty() ? "" : ",") + part; };
        if (e->hasPlace) {
            char buf[120];
            std::snprintf(buf, sizeof(buf), "\"position\":{\"x\":%.2f,\"y\":%.2f,\"z\":%.2f,\"choisie\":%s,\"releve\":", e->x, e->y, e->z,
                          e->byHand ? "true" : "false");
            add(buf + Json::escape(e->survey) + "}");
        }
        if (e->original) add("\"origine\":true");
        if (!e->note.empty()) {
            add("\"note\":{\"texte\":" + Json::escape(e->note) + ",\"langue\":" + Json::escape(e->noteLanguage) + ",\"date\":" +
                Json::escape(e->noteDate) + "}");
        }
        if (!e->mainPhoto.empty()) add("\"photo\":" + Json::escape(e->mainPhoto));
        out += body + "}";
    }
    return out + "\n}\n";
}

void MarkerEdits::take(const std::string& text) {
    std::unordered_map<std::string, MarkerEdit> there;
    if (!parse(text, there)) {
        vh::log("Cards: fiches.json is damaged, the copy of before is taken");
        std::error_code ec;
        std::filesystem::copy_file(m_path, withSuffix(m_path, L".damaged"), std::filesystem::copy_options::overwrite_existing, ec);
        std::string before;
        there.clear();
        if (readWholeFile(withSuffix(m_path, L".bak"), before, 0) == FileRead::Read && !parse(before, there)) there.clear();
        // The next save must not put the damaged file in the place of that copy
        if (!there.empty()) std::filesystem::copy_file(withSuffix(m_path, L".bak"), m_path, std::filesystem::copy_options::overwrite_existing, ec);
    }
    for (auto& [key, old] : there) {
        MarkerEdit& now = m_edits[key];
        if (!now.hasPlace && !now.original) {
            now.hasPlace = old.hasPlace;
            now.byHand = old.byHand;
            now.original = old.original;
            now.x = old.x;
            now.y = old.y;
            now.z = old.z;
            now.survey = old.survey;
        }
        if (now.note.empty()) {
            now.note = old.note;
            now.noteLanguage = old.noteLanguage;
            now.noteDate = old.noteDate;
        }
        if (now.mainPhoto.empty()) now.mainPhoto = old.mainPhoto;
    }
}

FileRead MarkerEdits::load(const std::filesystem::path& path, DWORD waitMs) {
    m_path = path;
    m_edits.clear();
    m_unsaved = false;
    std::string text;
    const FileRead read = readWholeFile(path, text, waitMs);
    m_locked = read == FileRead::Locked;
    if (read == FileRead::Read) take(text);
    // Gone, its copy is still there: what the player wrote is not lost
    if (read == FileRead::Absent && readWholeFile(withSuffix(path, L".bak"), text, 0) == FileRead::Read && !parse(text, m_edits)) m_edits.clear();
    if (m_locked) vh::log("Cards: fiches.json is held by another program, read later");
    return read;
}

bool MarkerEdits::retry() {
    bool justRead = false;
    if (m_locked) {
        std::string text;
        const FileRead read = readWholeFile(m_path, text, 0);
        if (read == FileRead::Locked) return false;
        m_locked = false;
        if (read == FileRead::Read) take(text);
        justRead = true;
    }
    if (m_unsaved) save();
    return justRead;
}

bool MarkerEdits::save() {
    m_unsaved = true;
    if (m_path.empty() || m_locked) return false;  // retry() reads it first
    if (!writeWholeFile(m_path, text(), true, 3)) return false;
    m_unsaved = false;
    std::erase_if(m_edits, [](const auto& e) { return e.second.empty(); });
    return true;
}

}  // namespace lmap
