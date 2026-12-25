// VISE as the mod sees it: GetModuleHandleW(L"vise_core.dll") and GetProcAddress on it, once the VISE of PengVIn's
// mod catalogue has said over PengVIn's events where its table is (../../src/vise_link.h). VISE stays optional:
// mod.toml does not require it, and without it no message comes.
#include <windows.h>

#include <atomic>
#include <cstring>
#include <string>
#include <string_view>

#include "pengvin.h"
#include "../../src/vise_link.h"

namespace {

lmap::ViseLink g_link;
// Its address is the module handle, as ViceHook's
char g_viseTag;
std::atomic<uint64_t> g_subscription{0};
std::atomic<bool> g_asked{false};

int VISE_CALL getGameUiApi(void* out, uint32_t size) { return g_link.copyTable(out, size); }

// No exception may leave it (PengVIn's SDK)
void onReady(uintptr_t, pengvin_utf8_t, pengvin_utf8_t payload) {
    try {
        if (!payload.data || g_link.open()) return;
        const bool opened = g_link.onReady(std::string_view(reinterpret_cast<const char*>(payload.data), payload.len));
        lmap_pv::log(opened ? PENGVIN_LOG_INFO : PENGVIN_LOG_WARN,
                     opened ? "[LeonidaMap] VISE answered: its map calls can be used"
                            : "[LeonidaMap] VISE answered without the map calls: the blips keep the game's icons");
    } catch (...) {
    }
}

}  // namespace

namespace lmap_pv {

void viseSubscribe() {
    const auto* h = host();
    if (!h || !h->events.subscribe || g_subscription.load()) return;
    g_subscription.store(h->events.subscribe(h->events.ctx, utf8(lmap::kViseReadyTopic), onReady, 0));
}

void viseAsk() {
    const auto* h = host();
    if (!h || !h->events.emit || !g_subscription.load() || g_asked.exchange(true)) return;
    if (!g_link.open()) h->events.emit(h->events.ctx, utf8(lmap::kViseQueryTopic), utf8("{}"), PENGVIN_EVENT_EXCLUDE_SELF);
}

void viseClose() {
    g_link.close();
    const auto* h = host();
    const uint64_t subscription = g_subscription.exchange(0);
    if (subscription && h && h->events.unsubscribe) h->events.unsubscribe(h->events.ctx, subscription);
}

HMODULE viseModule() { return g_link.open() ? reinterpret_cast<HMODULE>(&g_viseTag) : nullptr; }

bool isViseModule(HMODULE module) { return module == reinterpret_cast<HMODULE>(&g_viseTag); }

FARPROC viseProc(const char* name) {
    return std::strcmp(name, "vise_core_get_gameui_api") == 0 ? reinterpret_cast<FARPROC>(&getGameUiApi) : nullptr;
}

}  // namespace lmap_pv
