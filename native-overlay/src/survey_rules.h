#pragma once
#include "shared_state.h"

namespace lmap {

constexpr double kPhotoNearM = 40.0;  // of an unfound marker: pictures are taken
constexpr double kPhotoKeyM = 30.0;   // the photo key: the marker it is for

// nearestM: metres to the nearest unfound marker the game can report, negative when there is none
inline bool photoWanted(bool on, const PlayerTelemetry& tel, bool mapOpen, bool menuOpen, double nearestM) {
    return on && tel.valid && !tel.inVehicle && !tel.screenFadedOut && !mapOpen && !menuOpen && nearestM >= 0.0 && nearestM <= kPhotoNearM;
}

}  // namespace lmap
