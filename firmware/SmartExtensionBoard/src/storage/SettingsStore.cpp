#include "SettingsStore.h"

#include <Arduino.h>
#include <EEPROM.h>

#include "../core/Crc16.h"

namespace sxb {

namespace {

constexpr uint16_t kMagic = 0x5358;  // "SX"
constexpr uint8_t kLayoutVersion = 1;  // bump whenever struct Settings changes
constexpr int kHeaderAddress = 0;
constexpr int kDataAddress = 8;

struct Header {
  uint16_t magic;
  uint8_t version;
  uint8_t reserved;
  uint16_t size;
  uint16_t crc;
};

}  // namespace

SettingsStore::LoadResult SettingsStore::load(Settings& s) {
  Header h;
  EEPROM.get(kHeaderAddress, h);
  if (h.magic != kMagic || h.version != kLayoutVersion || h.size != sizeof(Settings) ||
      kDataAddress + sizeof(Settings) > EEPROM.length()) {
    loadDefaultSettings(s);
    return LoadResult::Blank;
  }

  uint8_t* bytes = reinterpret_cast<uint8_t*>(&s);
  uint16_t crc = 0xFFFF;
  for (uint16_t i = 0; i < sizeof(Settings); ++i) {
    bytes[i] = EEPROM.read(kDataAddress + i);
    crc = crc16Update(crc, bytes[i]);
  }
  if (crc != h.crc) {
    loadDefaultSettings(s);
    return LoadResult::Corrupt;
  }
  return sanitizeSettings(s) ? LoadResult::Repaired : LoadResult::Loaded;
}

bool SettingsStore::save(const Settings& s) {
  if (kDataAddress + sizeof(Settings) > EEPROM.length()) return false;
  // Data first, header last: a reset mid-write leaves a CRC mismatch, never a
  // valid-looking header over half-written data.
  const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&s);
  for (uint16_t i = 0; i < sizeof(Settings); ++i) EEPROM.update(kDataAddress + i, bytes[i]);

  Header h;
  h.magic = kMagic;
  h.version = kLayoutVersion;
  h.reserved = 0;
  h.size = sizeof(Settings);
  h.crc = crc16(&s, sizeof(Settings));
  EEPROM.put(kHeaderAddress, h);

  for (uint16_t i = 0; i < sizeof(Settings); ++i) {  // verify
    if (EEPROM.read(kDataAddress + i) != bytes[i]) return false;
  }
  return true;
}

void SettingsStore::erase() {
  Header h;
  EEPROM.get(kHeaderAddress, h);
  h.magic = 0;
  EEPROM.put(kHeaderAddress, h);
}

}  // namespace sxb
