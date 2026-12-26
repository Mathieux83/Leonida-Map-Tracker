#include "survey_index.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace lmap {
namespace {
constexpr int kPrecise[] = {29112, 29113, 29114, 29146, 29167, 29168, 29169, 29170, 29171, 29172,
                            29173, 29174, 29175, 29176, 29177, 29178, 29179, 29180, 29181};
constexpr double kAsGoodM = 3.0;  // under that the marker is as right as the survey
constexpr double kTooFarM = 60.0;
constexpr float kSlowMs = 2.0f;
constexpr double kSameSpotM = 5.0;  // the photo key pressed at the object, not a few steps away

// From a file anyone can edit: a name of the photos folder, nothing else
bool plainName(const std::string& s) {
    return !s.empty() && s.size() < 100 && s.find_first_of("/\\:") == std::string::npos && s.find("..") == std::string::npos;
}
}  // namespace

bool preciseCategory(const Marker& m) {
    return m.source == MapSource::MapGenie && std::find(std::begin(kPrecise), std::end(kPrecise), m.catId) != std::end(kPrecise);
}

Correction correctionFor(const SurveyRecord& r, const Marker& m) {
    if (r.cancelled || r.link == MarkerLink::None || r.marker != m.progressKey) return Correction::None;
    const double away = std::hypot(r.x - m.ox, r.y - m.oy);
    if (away < kAsGoodM || away > MapDataStore::kMaxMoveM) return Correction::None;
    const bool sure = !r.byKey && r.link == MarkerLink::Exact && r.onFoot && r.speedMs < kSlowMs && away <= kTooFarM && preciseCategory(m);
    return sure ? Correction::Automatic : Correction::ToConfirm;
}

void SurveyIndex::load(const std::vector<SurveyRecord>& records) {
    m_byMarker.clear();
    for (const auto& r : records) add(r);
}

void SurveyIndex::add(const SurveyRecord& r) {
    for (auto it = m_byMarker.begin(); it != m_byMarker.end();) {  // first written without its marker, or with another
        if (it->first != r.marker) std::erase_if(it->second, [&](const SurveyRecord& o) { return o.id == r.id; });
        it = it->second.empty() ? m_byMarker.erase(it) : std::next(it);
    }
    if (r.marker.empty()) return;
    auto& list = m_byMarker[r.marker];
    const auto same = std::find_if(list.begin(), list.end(), [&](const SurveyRecord& o) { return o.id == r.id; });
    if (r.cancelled) {
        if (same != list.end()) list.erase(same);
    } else {
        SurveyRecord& to = same != list.end() ? *same : list.emplace_back();
        to = r;
        std::erase_if(to.photos, [](const std::string& p) { return !plainName(p); });
    }
    if (list.empty()) m_byMarker.erase(r.marker);
}

std::vector<std::string> SurveyIndex::photos(const std::string& marker, const std::string& main) const {
    std::vector<std::string> out;
    const auto it = m_byMarker.find(marker);
    if (it == m_byMarker.end()) return out;
    const auto& list = it->second;
    const auto add = [&out](const std::string& p) {
        if (std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
    };
    for (const auto& r : list) if (std::find(r.photos.begin(), r.photos.end(), main) != r.photos.end()) add(main);
    // Where it was picked up; without that, any photo the player took is the best there is
    const auto taken = std::find_if(list.rbegin(), list.rend(), [](const SurveyRecord& r) { return !r.byKey; });
    const auto away = [&](const SurveyRecord& r) {
        return r.byKey && taken != list.rend() && std::hypot(r.x - taken->x, r.y - taken->y) > kSameSpotM;
    };
    for (const bool key : {true, false}) {
        for (auto r = list.rbegin(); r != list.rend(); ++r) if (r->byKey == key && !away(*r) && !r->photos.empty()) add(r->photos.front());
    }
    for (const bool elsewhere : {false, true}) {
        for (auto r = list.rbegin(); r != list.rend(); ++r) if (away(*r) == elsewhere) for (const auto& p : r->photos) add(p);
    }
    return out;
}

const SurveyRecord* SurveyIndex::best(const Marker& m) const {
    const auto it = m_byMarker.find(m.progressKey);
    if (it == m_byMarker.end()) return nullptr;
    const SurveyRecord* offered = nullptr;
    for (auto r = it->second.rbegin(); r != it->second.rend(); ++r) {
        const Correction c = correctionFor(*r, m);
        if (c == Correction::Automatic) return &*r;
        if (c == Correction::ToConfirm && !offered) offered = &*r;
    }
    return offered;
}

const SurveyRecord* SurveyIndex::withPhoto(const std::string& marker, const std::string& photo) const {
    const auto it = m_byMarker.find(marker);
    if (it == m_byMarker.end()) return nullptr;
    for (const auto& r : it->second) if (std::find(r.photos.begin(), r.photos.end(), photo) != r.photos.end()) return &r;
    return nullptr;
}

std::vector<std::string> SurveyIndex::markers() const {
    std::vector<std::string> out;
    for (const auto& [key, list] : m_byMarker) out.push_back(key);
    return out;
}

}  // namespace lmap
