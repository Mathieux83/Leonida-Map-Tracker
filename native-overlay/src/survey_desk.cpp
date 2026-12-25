#include "survey_desk.h"
#include <cmath>
#include <cwchar>
#include <unordered_set>
#include "survey_rules.h"
#include "vicehook_dyn.h"

namespace lmap {
namespace {
constexpr uint32_t kKeySerials = 0x40000000u;
constexpr uint64_t kLookMs = 250;
constexpr double kJumpM = 60.0;  // in a quarter of a second: a teleport
}  // namespace

void SurveyDesk::init(const GameItemMap& items) {
    std::unordered_set<std::string> keys;
    for (const auto& item : items.items()) {
        if (item.kind == 'c') {
            keys.insert(item.progressKey);
        } else if (item.kind == 'p' || item.kind == 'n') {
            if (const auto* pool = items.pool(item.progressKey)) keys.insert(pool->begin(), pool->end());
        } else if (item.kind == 's') {
            const auto set = items.sets().find(item.progressKey);
            if (set != items.sets().end()) keys.insert(set->second.progressKeys.begin(), set->second.progressKeys.end());
        }
    }
    m_keys.assign(keys.begin(), keys.end());
}

std::string SurveyDesk::newId() { return ProgressStore::now() + "-" + std::to_string(++m_count); }

void SurveyDesk::matched(uint32_t hash, const std::string& marker, bool learnt) {
    if (m_recorder) m_pending.matched(hash, marker, marker.empty() ? MarkerLink::None : learnt ? MarkerLink::Learnt : MarkerLink::Near, GetTickCount64());
}

void SurveyDesk::tick(OverlayAppState& st, SharedBridge& bridge, const PlayerTelemetry& tel, const GameItemMap& items,
                      HWND game) {
    const bool on = st.cfg.surveys;
    bridge.surveysOn.store(on && st.cfg.gameSync, std::memory_order_relaxed);
    const bool keyAsked = std::exchange(st.photoAsked, false);
    if (on && !m_recorder) {
        m_recorder = std::make_unique<SurveyRecorder>(SurveyStore(st.baseDir / "releves"),
                                                      [window = m_game] { return makeGameCapture(window->load()); });
        vh::log("Survey: on, %zu markers the game can report", m_keys.size());
    }
    if (!m_recorder) return;
    m_game->store(game);
    const uint64_t nowMs = GetTickCount64();

    std::vector<Pickup> seen;
    std::vector<std::pair<uint32_t, uint32_t>> resolved;
    if (const int cancelled = bridge.takePickups(seen, resolved)) {
        for (auto& [serial, record] : m_pending.cancel(cancelled == 2, nowMs)) m_recorder->write(serial, std::move(record));
    }
    for (const auto& p : seen) {
        m_recorder->keep(p.serial, p.atMs);
        m_pending.seen(p, newId());
    }
    for (const auto& [serial, hash] : resolved) {
        m_pending.resolved(serial, hash);
        const GameItem* item = items.find(hash);
        if (!item) continue;
        if (item->kind == 'c') m_pending.matched(hash, item->progressKey, MarkerLink::Exact, nowMs);
        else if (item->kind == 's') m_pending.matched(hash, {}, MarkerLink::None, nowMs);  // ticked only with its whole set
    }
    if (on && keyAsked) photoKey(st, tel, nowMs, bridge.gameVersion);

    if (nowMs >= m_lookNextMs) {
        m_lookNextMs = nowMs + kLookMs;
        if (tel.valid) {
            if (m_hadPlace && std::hypot(tel.wx - m_lastX, tel.wy - m_lastY) > kJumpM) m_recorder->forget();
            m_lastX = tel.wx;
            m_lastY = tel.wy;
        }
        m_hadPlace = tel.valid;
        double nearest = -1.0;
        const bool could = photoWanted(on && st.cfg.gameSync, tel, st.nativeMap.active, st.menuOpen, 0.0);
        if (could && st.data.nearestUncollectedKey(m_keys, tel.wx, tel.wy, kPhotoNearM, &nearest).empty()) nearest = -1.0;
        m_recorder->watch(could && nearest >= 0.0);
    }

    for (auto& [serial, record] : m_pending.ready(nowMs)) {
        record.gameBuild = bridge.gameVersion;
        vh::log("Survey: %08X (%08X) -> %s", record.hash, record.category, record.marker.empty() ? "no marker" : record.marker.c_str());
        m_recorder->write(serial, std::move(record));
    }
    tellResults(st);
}

void SurveyDesk::photoKey(OverlayAppState& st, const PlayerTelemetry& tel, uint64_t nowMs, uint32_t build) {
    if (!tel.valid) return;
    SurveyRecord record;
    record.id = newId();
    record.byKey = true;
    record.x = tel.wx;
    record.y = tel.wy;
    record.z = tel.wz;
    record.headingRad = tel.pedHeadingRad;
    record.speedMs = tel.speedMs;
    record.onFoot = !tel.inVehicle;
    record.gameBuild = build;
    m_keyTitle.clear();
    if (const Marker* m = st.data.getMarker(st.data.nearestMarker(st.cfg.source, tel.wx, tel.wy, kPhotoKeyM))) {
        record.marker = m->progressKey;
        record.link = MarkerLink::Near;
        m_keyTitle = m->displayTitle();
    }
    const uint32_t serial = kKeySerials + ++m_keySerial;
    m_recorder->keep(serial, nowMs, true);
    m_recorder->write(serial, std::move(record));
}

void SurveyDesk::tellResults(OverlayAppState& st) {
    for (const auto& r : m_recorder->takeResults()) {
        if (!r.written) {
            if (!std::exchange(m_failTold, true)) {
                vh::log("Survey: releves.jsonl cannot be written now, tried again every five seconds");
                st.showToast(st.texts.text("survey.failed"), 6.0);
            }
            continue;
        }
        m_failTold = false;
        if (r.full && !std::exchange(m_fullTold, true)) {
            vh::log("Survey: 1 GB of pictures, positions only from now on");
            st.showToast(st.texts.text("survey.full"), 6.0);
            continue;
        }
        if (r.serial <= kKeySerials) continue;
        if (r.photos == 0) {
            st.showToast(st.texts.text("survey.no_photo"), 4.0);
        } else if (r.serial != kKeySerials + m_keySerial || m_keyTitle.empty()) {
            st.showToast(st.texts.text("survey.photo_alone"), 4.0);
        } else {
            wchar_t toast[256];
            std::swprintf(toast, 256, st.texts.text("survey.photo"), m_keyTitle.substr(0, 120).c_str());
            st.showToast(toast, 4.0);
        }
    }
}

void SurveyDesk::stop() {
    if (!m_recorder) return;
    for (auto& [serial, record] : m_pending.ready(GetTickCount64(), true)) m_recorder->write(serial, std::move(record));
    m_recorder->stop();
    m_recorder.reset();
}

}  // namespace lmap
