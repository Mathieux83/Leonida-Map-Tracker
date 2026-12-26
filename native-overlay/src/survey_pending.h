#pragma once
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include "shared_state.h"
#include "survey_store.h"

namespace lmap {

// Pickups waiting for their object's id and their marker. The game sync matches by position at the end of its pass,
// and confirms a find the game only counts over two passes: up to some twenty seconds at a low frame rate. So a
// survey is written after kHoldMs whatever is missing, the game may be quit, then again once complete.
class SurveyPending {
public:
    static constexpr uint64_t kHoldMs = 3000;   // a save starting to load meanwhile: it was no pickup
    static constexpr uint64_t kWaitMs = 25000;
    using Items = std::vector<std::pair<uint32_t, SurveyRecord>>;  // serial, survey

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
    }
    void resolved(uint32_t serial, uint32_t hash) {
        for (auto& item : m_items) {
            if (item.serial != serial) continue;
            item.record.hash = hash;
            item.unwritten = true;
            const auto m = std::find_if(m_matches.begin(), m_matches.end(), [&](const Match& match) { return match.hash == hash; });
            if (m == m_matches.end() || item.matched) continue;
            give(item, m->marker, m->link);
            m_matches.erase(m);
        }
    }
    // hash: the object's id, or the category for one the game only counts
    void matched(uint32_t hash, const std::string& marker, MarkerLink link, uint64_t nowMs) {
        auto it = std::find_if(m_items.begin(), m_items.end(), [&](const Item& i) { return !i.matched && i.record.hash == hash; });
        if (it == m_items.end()) {
            it = std::find_if(m_items.begin(), m_items.end(),
                              [&](const Item& i) { return !i.matched && i.record.hash == 0 && i.record.category == hash; });
        }
        if (it != m_items.end()) give(*it, marker, link);
        else m_matches.push_back({hash, marker, link, nowMs});  // for an id still to come; a category is no id
    }
    // A save loads (all false): what was just seen is dropped. Another save noticed after the fact (all true):
    // everything waiting, and what was already written of it is returned, to be taken back
    Items cancel(bool all, uint64_t nowMs) {
        Items out;
        std::erase_if(m_items, [&](Item& item) {
            if (!all && nowMs >= item.atMs + kHoldMs) return false;
            if (item.written) {
                item.record.cancelled = true;
                out.emplace_back(item.serial, std::move(item.record));
            }
            return true;
        });
        m_matches.clear();
        return out;
    }
    // What is to be written now
    Items ready(uint64_t nowMs, bool everything = false) {
        Items out;
        std::erase_if(m_items, [&](Item& item) {
            if (!everything && nowMs < item.atMs + kHoldMs) return false;
            const bool over = item.matched || everything || nowMs >= item.atMs + kWaitMs;
            if (item.unwritten && (over || !item.written)) {
                out.emplace_back(item.serial, item.record);
                item.written = true;
                item.unwritten = false;
            }
            return over;
        });
        std::erase_if(m_matches, [&](const Match& m) { return nowMs >= m.atMs + kWaitMs; });
        return out;
    }

private:
    struct Item {
        uint32_t serial = 0;
        uint64_t atMs = 0;
        bool matched = false;
        bool written = false;    // at least once
        bool unwritten = true;   // something new since
        SurveyRecord record;
    };
    struct Match {
        uint32_t hash;
        std::string marker;
        MarkerLink link;
        uint64_t atMs;
    };
    static void give(Item& item, const std::string& marker, MarkerLink link) {
        item.matched = item.unwritten = true;
        item.record.marker = marker;
        item.record.link = link;
    }
    std::vector<Item> m_items;
    std::vector<Match> m_matches;
};

}  // namespace lmap
