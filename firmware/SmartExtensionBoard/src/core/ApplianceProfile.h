/**
 * @file ApplianceProfile.h
 * @brief Default behaviour for each appliance class.
 *
 * Instead of hard-coding "LED strip on pin 4", every socket is told what
 * kind of appliance it feeds, and the controller looks up how that kind of
 * appliance should be treated. Adding a new class means adding one row.
 */
#pragma once

#include "Types.h"

namespace sxb {

struct ApplianceProfile {
  uint16_t restartDelayS;   ///< minimum off-time before re-energising (policy seconds)
  uint16_t inrushMs;        ///< start-up surge window (physical)
  uint16_t minOnS;          ///< once restored, prefer not to shed it again for this long
  uint16_t maxOffS;         ///< 0 = no limit; else after this long it may displace lower priorities
  uint8_t defaultPriority;  ///< 1 = most important ... 9 = shed first
  bool deferrable;          ///< may be held off in the peak-tariff window / on inverter
  bool essential;           ///< never shed automatically
};

/** Profile for a class. Out-of-range values return the General profile. */
const ApplianceProfile& applianceProfile(ApplianceClass c);

}  // namespace sxb
