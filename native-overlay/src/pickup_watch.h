#pragma once
#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>
#include "shared_state.h"

namespace lmap {

// Surveys: the game's count of finds per category, read at every frame, goes up as the object is taken
// (seen in game on the cards; up to two seconds later for the art scanned with the phone).
class PickupWatch {
public:
    static constexpr int kMostAtOnce = 4;  // more at once: another save
    void reset() { m_counts.clear(); }
    // How many were taken since the last look, 0 to kMostAtOnce
    int update(uint32_t category, int found) {
        const auto [it, isNew] = m_counts.try_emplace(category, found);
        const int rose = isNew ? 0 : found - it->second;
        it->second = found;
        return rose > 0 && rose <= kMostAtOnce ? rose : 0;
    }

private:
    std::unordered_map<uint32_t, int> m_counts;
};

// Pickups whose object is not known yet: only their category is
class OpenPickups {
public:
    static constexpr uint64_t kWaitMs = 1500;
    void add(const Pickup& p) { m_open.push_back(p); }
    bool empty() const { return m_open.empty(); }
    void clear() { m_open.clear(); }
    bool wants(uint32_t category) const {
        return std::any_of(m_open.begin(), m_open.end(), [&](const Pickup& p) { return p.category == category; });
    }
    // The oldest of that category
    bool take(uint32_t category, Pickup& out) {
        const auto it = std::find_if(m_open.begin(), m_open.end(), [&](const Pickup& p) { return p.category == category; });
        if (it == m_open.end()) return false;
        out = *it;
        m_open.erase(it);
        return true;
    }
    void expire(uint64_t nowMs) {
        std::erase_if(m_open, [&](const Pickup& p) { return nowMs > p.atMs + kWaitMs; });
    }

private:
    std::vector<Pickup> m_open;
};

}  // namespace lmap
