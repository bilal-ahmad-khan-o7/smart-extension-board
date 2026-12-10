/**
 * @file Types.h
 * @brief Shared vocabulary for the Smart Extension Board firmware.
 *
 * Everything under core/ is plain C++11 with no Arduino dependency, so the
 * load-management logic can be compiled and unit-tested on a PC
 * (see host/ at the repository root).
 */
#pragma once

#include <stdint.h>

namespace sxb {

/// Upper bound on sockets the firmware can manage. The board decides how many are fitted.
constexpr uint8_t kMaxSockets = 6;

/// Sentinel used in events that are not about a particular socket.
constexpr uint8_t kNoSocket = 0xFF;

/**
 * What kind of appliance is plugged into a socket.
 * The class selects default behaviour (restart delay, surge allowance, ...);
 * see ApplianceProfile.cpp for the table.
 */
enum class ApplianceClass : uint8_t {
  General = 0,  ///< anything without special needs
  Heater,       ///< geyser, immersion rod, iron, kettle, room heater: resistive, deferrable
  Compressor,   ///< refrigerator, AC, water cooler: must not be restarted immediately
  Motor,        ///< water pump, washing machine, mixer-grinder: start-up surge
  Electronics,  ///< Wi-Fi router, TV, set-top box, laptop/phone charger, CPAP
  Lighting,     ///< lights and fans: small draw, high comfort value
  Count
};

/** User override for one socket. */
enum class SocketMode : uint8_t {
  Auto = 0,  ///< managed by the controller
  ForceOn,   ///< never shed or deferred ("boost"; the user takes responsibility)
  ForceOff   ///< kept off by the user
};

/** Runtime state of a socket, as decided by the LoadManager. */
enum class SocketState : uint8_t {
  Unused = 0,  ///< socket disabled in the configuration
  UserOff,     ///< switched off by the user (mode ForceOff)
  Waiting,     ///< wants power; queued behind soft-start / restart delay / headroom
  Starting,    ///< relay closed, inside the appliance's start-up surge window
  On,          ///< powered
  Shed,        ///< switched off by the controller to stay inside the budget
  Deferred,    ///< held off during the peak-tariff window or while on inverter backup
  LockedOut,   ///< re-tripped too often; waits for the user to acknowledge
  FailSafe,    ///< held off because the current sensor cannot be trusted
  Count
};

/** Where the board is currently getting power from. */
enum class SupplySource : uint8_t { Grid = 0, Backup };

/** Time-of-Day tariff band. Unknown when the clock has not been set. */
enum class TariffBand : uint8_t { Unknown = 0, Solar, Normal, Peak };

/** Output of the overload detector, in increasing severity. */
enum class OverloadLevel : uint8_t {
  Normal = 0,  ///< at or below budget
  Warning,     ///< above budget; the user still has time to switch something off
  Trip,        ///< sustained overload: the controller must shed now
  HardTrip     ///< far above budget: shed immediately, no grace period
};

/** True when the relay of a socket in this state is closed. */
inline bool isEnergised(SocketState s) {
  return s == SocketState::Starting || s == SocketState::On;
}

}  // namespace sxb
