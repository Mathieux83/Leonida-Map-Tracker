#pragma once
// VISE's table of calls on the game's UI (vise/game_ui.hpp) where it comes by message instead of from vise_core.dll:
// the VISE of PengVIn's mod catalogue (libvise.so) tells the other mods where its table is, as "vise.gameui.ready"
// with {"api":"0x...","ticks":"0x..."}, when it starts and each time "vise.gameui.query" is sent.
//
// The mod does not get that table but one of its own with the four map calls it uses (vise_icons.h), each going
// through a gate: once closed, at the mod's shutdown, VISE is no longer called (it may have stopped before the mod).
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>

#include "vise/game_ui.hpp"

namespace lmap {

inline constexpr char kViseQueryTopic[] = "vise.gameui.query";
inline constexpr char kViseReadyTopic[] = "vise.gameui.ready";

// The address under "api" in VISE's message; 0 when there is none that can be a table.
inline uintptr_t viseTableAddress(std::string_view payload) {
    constexpr std::string_view kKey = "\"api\"";
    size_t at = payload.find(kKey);
    if (at == std::string_view::npos) return 0;
    at += kKey.size();
    const auto skip = [&](char c) {
        while (at < payload.size() && payload[at] == ' ') ++at;
        if (at >= payload.size() || payload[at] != c) return false;
        ++at;
        return true;
    };
    if (!skip(':') || !skip('"')) return 0;
    const size_t end = payload.find('"', at);
    if (end == std::string_view::npos) return 0;
    const std::string digits(payload.substr(at, end - at));  // "0x..."
    if (digits.size() < 3 || digits.size() > 18 || digits[0] != '0' || digits[1] != 'x' ||
        digits.find_first_not_of("0123456789abcdefABCDEF", 2) != std::string::npos) {
        return 0;
    }
    const auto address = static_cast<uintptr_t>(std::strtoull(digits.c_str() + 2, nullptr, 16));
    return address % alignof(vise_gameui_api_v1) == 0 ? address : 0;
}

class ViseLink {
public:
    // VISE's message, on any thread. True when it opened the link: the first table that has the map calls is kept.
    bool onReady(std::string_view payload) {
        const auto* api = reinterpret_cast<const vise_gameui_api_v1*>(viseTableAddress(payload));
        std::lock_guard<std::mutex> lk(m_mtx);
        if (!api || m_closed || m_open.load(std::memory_order_relaxed)) return false;
        if (api->size < kNeeded) return false;  // a VISE from before the map calls
        std::memcpy(&m_vise, api, kNeeded);
        if (!m_vise.map_style_add || !m_vise.map_style_remove || !m_vise.map_sprite_add || !m_vise.map_sprite_remove) return false;
        m_open.store(true, std::memory_order_release);
        return true;
    }

    bool open() const { return m_open.load(std::memory_order_acquire); }

    // For good: every later call answers VISE_ERR_UNAVAILABLE.
    void close() {
        std::lock_guard<std::mutex> lk(m_mtx);
        m_closed = true;
        m_open.store(false, std::memory_order_release);
    }

    // As vise_core_get_gameui_api: 1 and the table (the gated one) once VISE gave its own.
    int copyTable(void* out, uint32_t size) {
        if (!out || size < kNeeded || !open()) return 0;
        vise_gameui_api_v1 api{};
        api.size = kNeeded;
        api.version = m_vise.version;
        api.available = m_vise.available;
        api.ctx = this;
        api.map_style_add = styleAdd;
        api.map_style_remove = styleRemove;
        api.map_sprite_add = spriteAdd;
        api.map_sprite_remove = spriteRemove;
        std::memcpy(out, &api, kNeeded);
        return 1;
    }

private:
    static constexpr uint32_t kNeeded =
        static_cast<uint32_t>(offsetof(vise_gameui_api_v1, map_sprite_remove) + sizeof(vise_gameui_api_v1::map_sprite_remove));

    static ViseLink& self(void* ctx) { return *static_cast<ViseLink*>(ctx); }
    static vise_status_t VISE_CALL styleAdd(void* ctx, const vise_gameui_map_style_v1* style, uint32_t* out) {
        ViseLink& l = self(ctx);
        return l.open() ? l.m_vise.map_style_add(l.m_vise.ctx, style, out) : VISE_ERR_UNAVAILABLE;
    }
    static vise_status_t VISE_CALL styleRemove(void* ctx, uint32_t style) {
        ViseLink& l = self(ctx);
        return l.open() ? l.m_vise.map_style_remove(l.m_vise.ctx, style) : VISE_ERR_UNAVAILABLE;
    }
    static vise_status_t VISE_CALL spriteAdd(void* ctx, const vise_gameui_map_sprite_v1* sprite, uint32_t* out) {
        ViseLink& l = self(ctx);
        return l.open() ? l.m_vise.map_sprite_add(l.m_vise.ctx, sprite, out) : VISE_ERR_UNAVAILABLE;
    }
    static vise_status_t VISE_CALL spriteRemove(void* ctx, uint32_t sprite) {
        ViseLink& l = self(ctx);
        return l.open() ? l.m_vise.map_sprite_remove(l.m_vise.ctx, sprite) : VISE_ERR_UNAVAILABLE;
    }

    std::mutex m_mtx;
    vise_gameui_api_v1 m_vise{};  // written once, before m_open
    std::atomic<bool> m_open{false};
    bool m_closed = false;
};

}  // namespace lmap
