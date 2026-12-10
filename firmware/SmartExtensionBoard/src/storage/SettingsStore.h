/**
 * @file SettingsStore.h
 * @brief Persists Settings in EEPROM behind a versioned, CRC-protected header.
 *
 * A blank chip, a firmware with a different settings layout, or a corrupt
 * image all fall back to factory defaults instead of loading garbage.
 * Settings are only written on an explicit `save`, to spare EEPROM wear.
 */
#pragma once

#include <stdint.h>

#include "../core/Settings.h"

namespace sxb {

class SettingsStore {
 public:
  enum class LoadResult : uint8_t {
    Loaded = 0,  ///< valid image read
    Repaired,    ///< valid image, but some fields were out of range and clamped
    Blank,       ///< nothing stored (or a different layout version): defaults used
    Corrupt      ///< CRC mismatch: defaults used
  };

  static LoadResult load(Settings& s);
  static bool save(const Settings& s);
  /// Make the next boot use factory defaults.
  static void erase();
};

}  // namespace sxb
