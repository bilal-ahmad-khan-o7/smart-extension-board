#include "ApplianceProfile.h"

namespace sxb {

namespace {

// Real-world values; LoadManager divides the policy seconds by Settings::timeScale.
//
//  restart  inrush  minOn  maxOff  prio  defer  essential
const ApplianceProfile kProfiles[static_cast<uint8_t>(ApplianceClass::Count)] = {
    // General: no special handling.
    {0, 500, 30, 0, 5, false, false},
    // Heater: geysers keep water hot for hours, so deferring or shedding one is
    // the least painful action in an Indian home. Tiny surge (resistive).
    {0, 200, 60, 0, 8, true, false},
    // Compressor: fridge/AC must stay off ~3 min before restarting (same idea as
    // the "voltage guard" boxes sold for fridges), and must not stay off for
    // more than ~30 min or food starts to warm up.
    {180, 3000, 120, 1800, 2, false, false},
    // Motor: pumps and washing machines draw several times their running current
    // for a second or two. Filling the overhead tank can usually wait.
    {10, 2000, 60, 0, 6, true, false},
    // Electronics: router/TV/CPAP. Small draw, cutting them is disruptive.
    {0, 500, 0, 0, 1, false, true},
    // Lighting: lights and fans. Small draw, high comfort value.
    {0, 300, 0, 0, 3, false, false},
};

}  // namespace

const ApplianceProfile& applianceProfile(ApplianceClass c) {
  const uint8_t i = static_cast<uint8_t>(c);
  return kProfiles[i < static_cast<uint8_t>(ApplianceClass::Count) ? i : 0];
}

}  // namespace sxb
