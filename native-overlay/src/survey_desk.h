#pragma once
#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include "app_state.h"
#include "game_sync.h"
#include "shared_state.h"
#include "survey_pending.h"
#include "survey_recorder.h"

namespace lmap {

// Surveys, on the overlay thread: brings together a pickup, its marker and its pictures. Off by default; what is
// written stays in the folder "releves" beside progress.json.
class SurveyDesk {
public:
    // Reads the surveys and the cards' changes, and places the markers
    void init(OverlayAppState& st, const GameItemMap& items);
    // The game sync has just matched a find by position. hash: the id, or the category of a find only counted
    void matched(uint32_t hash, const std::string& marker, bool learnt);
    // Every turn of the loop, after the game sync
    void tick(OverlayAppState& st, SharedBridge& bridge, const PlayerTelemetry& tel, const GameItemMap& items,
              HWND game);
    void stop(OverlayAppState& st);

private:
    std::string newId();
    void openRecorder(OverlayAppState& st);
    // By its surveys, when nothing else was decided for that marker. True: moved
    static bool placeBySurvey(OverlayAppState& st, const std::string& key);
    static void placeAll(OverlayAppState& st);
    void photoKey(OverlayAppState& st, const PlayerTelemetry& tel, uint64_t nowMs, uint32_t build);
    void tellResults(OverlayAppState& st);

    std::vector<std::string> m_keys;  // the markers the game can report
    std::unique_ptr<SurveyRecorder> m_recorder;
    std::shared_ptr<std::atomic<HWND>> m_game = std::make_shared<std::atomic<HWND>>(nullptr);
    SurveyPending m_pending;
    uint32_t m_count = 0;      // for the ids
    uint32_t m_keySerial = 0;  // surveys of the key: numbered from kKeySerials, pickups below it
    std::wstring m_keyTitle;
    uint64_t m_lookNextMs = 0, m_retryMs = 0;
    double m_lastX = 0.0, m_lastY = 0.0;
    bool m_hadPlace = false, m_failTold = false, m_fullTold = false;
};

}  // namespace lmap
