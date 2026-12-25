#pragma once
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include "shared_state.h"
#include "survey_store.h"

namespace lmap {

// Pickups waiting for their object's id and their marker: the game sync matches by position only at the end of
// its pass, a few seconds later. Written without what is still missing after kWaitMs.
class SurveyPending {
public:
    static constexpr uint64_t kWaitMs = 10000;

    void seen(const Pickup& p, std::string id) {
        Item item;
        item.serial = p.serial;
        item.atMs = p.atMs;
        item.record.id = std::move(id);
        item.record.category = p.category;
        item.record.x = p.at.wx;
        item.record.y = p.at.wy;
        item.record.z = p.at.wz;
        item.record.headingRad = p.at.pedHeadingRad;
        item.record.speedMs = p.at.speedMs;
        item.record.onFoot = !p.at.inVehicle;
        m_items.push_back(std::move(item));
        settle();
    }
    void resolved(uint32_t serial, uint32_t hash) {
        for (auto& item : m_items) {
            if (item.serial == serial) item.record.hash = hash;
        }
        settle();
    }
    // hash: the object's id, or the category for one the game only counts
    void matched(uint32_t hash, const std::string& marker, MarkerLink link, uint64_t nowMs) {
        m_matches.push_back({hash, marker, link, nowMs});
        settle();
    }
    void clear() {
        m_items.clear();
        m_matches.clear();
    }
    std::vector<std::pair<uint32_t, SurveyRecord>> ready(uint64_t nowMs, bool everything = false) {
        std::vector<std::pair<uint32_t, SurveyRecord>> out;
        std::erase_if(m_items, [&](Item& item) {
            if (!item.matched && !everything && nowMs < item.atMs + kWaitMs) return false;
            out.emplace_back(item.serial, std::move(item.record));
            return true;
        });
        std::erase_if(m_matches, [&](const Match& m) { return nowMs >= m.atMs + kWaitMs; });
        return out;
    }

private:
    struct Item {
        uint32_t serial = 0;
        uint64_t atMs = 0;
        bool matched = false;
        SurveyRecord record;
    };
    struct Match {
        uint32_t hash;
        std::string marker;
        MarkerLink link;
        uint64_t atMs;
    };
    void settle() {
        std::erase_if(m_matches, [&](const Match& m) {
            const auto it = std::find_if(m_items.begin(), m_items.end(), [&](const Item& i) {
                return !i.matched && (i.record.hash != 0 ? i.record.hash == m.hash : i.record.category == m.hash);
            });
            if (it == m_items.end()) return false;
            it->matched = true;
            it->record.marker = m.marker;
            it->record.link = m.link;
            return true;
        });
    }
    std::vector<Item> m_items;
    std::vector<Match> m_matches;
};

}  // namespace lmap
