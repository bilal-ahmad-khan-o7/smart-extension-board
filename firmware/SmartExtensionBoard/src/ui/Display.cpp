#include "Display.h"

#include <string.h>

#include "../app/App.h"
#include "../core/TextFormat.h"
#include "../drivers/LcdI2c.h"
#include "Names.h"

namespace sxb {

namespace {

constexpr uint32_t kAutoReturnMs = 30000;  ///< back to the overview after 30 s untouched
constexpr uint32_t kShedBannerMs = 4000;   ///< "SHED S2 Geyser" stays up this long
constexpr char kBlock = static_cast<char>(0xFF);  // full block in the HD44780 ROM

/// Fixed-width line composer (16 characters, space padded, never overflows).
class Line {
 public:
  explicit Line(char* buf) : b_(buf) {
    memset(b_, ' ', 16);
    b_[16] = '\0';
  }
  Line& ch(char c) {
    if (n_ < 16) b_[n_++] = c;
    return *this;
  }
  Line& str(const char* s, uint8_t maxLen = 16) {
    for (uint8_t i = 0; s[i] && i < maxLen; ++i) ch(s[i]);
    return *this;
  }
  Line& str(const __FlashStringHelper* s, uint8_t maxLen = 16) {
    char tmp[17];
    names::copy(tmp, sizeof tmp, s);
    return str(tmp, maxLen);
  }
  Line& num(float v, uint8_t decimals, uint8_t width = 0) {
    char tmp[12];
    text::formatFixed(tmp, sizeof tmp, v, decimals, width);
    return str(tmp);
  }
  Line& count(uint32_t v, uint8_t width = 0) { return num(static_cast<float>(v), 0, width); }
  Line& amps(float a) { return num(a, a >= 9.995f ? 1 : 2).ch('A'); }
  Line& to(uint8_t col) {
    while (n_ < col && n_ < 16) ch(' ');
    return *this;
  }

 private:
  char* b_;
  uint8_t n_ = 0;
};

}  // namespace

void Display::begin(LcdI2c* lcd) {
  lcd_ = lcd;
  memset(shown_, 0, sizeof shown_);  // force a full first draw
}

void Display::splash(const __FlashStringHelper* line1, const __FlashStringHelper* line2) {
  Line(frame_[0]).str(line1);
  Line(frame_[1]).str(line2);
  flush();
}

uint8_t Display::pageCount() const { return static_cast<uint8_t>(3 + app_.socketCount()); }

bool Display::alertActive() const {
  const LoadManager& m = app_.manager();
  return m.sensorFault() || m.cannotShed() ||
         (m.level() != OverloadLevel::Normal && !m.surgeWindowOpen());
}

void Display::nextPage(uint32_t nowMs) {
  page_ = static_cast<uint8_t>((page_ + 1) % pageCount());
  lastPressMs_ = nowMs;
}

void Display::render(uint32_t nowMs) {
  if (!lcd_ || !lcd_->present()) return;
  if (page_ != 0 && (alertActive() || nowMs - lastPressMs_ > kAutoReturnMs)) page_ = 0;

  const uint8_t sockets = app_.socketCount();
  if (page_ == 0) {
    composeOverview(nowMs);
  } else if (page_ == 1) {
    composeSockets(nowMs);
  } else if (page_ < 2 + sockets) {
    composeSocket(static_cast<uint8_t>(page_ - 2), nowMs);
  } else {
    composeEnergy();
  }
  flush();
}

void Display::composeOverview(uint32_t nowMs) {
  const LoadManager& m = app_.manager();
  Line(frame_[0]).amps(m.currentA()).ch('/').amps(m.budgetA()).ch(' ').str(names::supply(m.supplySource()));

  Line l2(frame_[1]);
  const uint8_t shed = m.lastShedSocket();
  if (m.sensorFault()) {
    l2.str(F("SENSOR FAULT!"));
  } else if (m.cannotShed()) {
    l2.str(F("REDUCE LOAD NOW!"));
  } else if (m.level() != OverloadLevel::Normal && !m.surgeWindowOpen()) {
    const float t = m.overload().secondsToTrip();
    l2.str(F("OVER! SHED IN ")).count(t > 0.0f ? static_cast<uint32_t>(t + 0.99f) : 0).ch('s');
  } else if (shed != kNoSocket && nowMs - m.lastShedMs() < kShedBannerMs) {
    l2.str(F("SHED S")).count(shed + 1u).ch(' ').str(app_.settings().socket[shed].name, 8);
  } else if (m.anyLockedOut()) {
    l2.str(F("LOCKOUT:hold btn"));
  } else {
    // Load bar against the budget, percentage, and a one-letter status flag.
    float ratio = m.overload().loadRatio();
    if (ratio < 0.0f) ratio = 0.0f;
    const uint8_t cells = static_cast<uint8_t>(ratio * 10.0f + 0.5f);
    for (uint8_t i = 0; i < 10; ++i) l2.ch(i < cells ? kBlock : '-');
    const uint32_t pct = static_cast<uint32_t>(ratio * 100.0f + 0.5f);
    l2.ch(' ').count(pct > 999 ? 999 : pct, 3).ch('%').ch(' ');
    if (app_.simulationActive()) {
      l2.ch('*');  // virtual loads are being added: be honest about it
    } else {
      switch (m.tariffBand()) {
        case TariffBand::Peak: l2.ch('P'); break;
        case TariffBand::Solar: l2.ch('S'); break;
        case TariffBand::Normal: l2.ch('N'); break;
        default: l2.ch(' '); break;
      }
    }
  }
}

void Display::composeSockets(uint32_t nowMs) {
  const LoadManager& m = app_.manager();
  const uint8_t n = app_.socketCount();
  Line l1(frame_[0]);
  for (uint8_t i = 0; i < n && i < 4; ++i) {
    l1.count(i + 1u).str(names::stateShort(m.socket(i).state)).ch(' ');
  }

  Line l2(frame_[1]);
  for (uint8_t i = 4; i < n; ++i) l2.count(i + 1u).str(names::stateShort(m.socket(i).state)).ch(' ');
  const WallClock& c = app_.clock();
  if (c.isSet()) {
    char hhmm[6];
    text::formatClock(hhmm, c.minuteOfDay(nowMs));
    l2.str(hhmm);
  } else {
    l2.str(F("--:--"));
  }
  if (n <= 4) {
    l2.ch(' ').str(names::tariff(m.tariffBand()));
    if (app_.settings().timeScale > 1) l2.str(F(" x")).count(app_.settings().timeScale);
  }
}

void Display::composeSocket(uint8_t i, uint32_t nowMs) {
  const LoadManager& m = app_.manager();
  const SocketRuntime& s = m.socket(i);
  const SocketConfig& c = app_.settings().socket[i];

  Line(frame_[0]).ch('S').count(i + 1u).ch(' ').str(c.name, 8).to(12).str(names::state(s.state));

  Line l2(frame_[1]);
  switch (s.state) {
    case SocketState::On:
    case SocketState::Starting:
      l2.amps(s.drawA).to(7).ch('P').count(c.priority).ch(' ').str(names::appliance(c.appliance), 7);
      break;
    case SocketState::Waiting:
    case SocketState::Shed: {
      const uint32_t wait = m.secondsUntilAllowed(i, nowMs);
      if (wait > 0) {
        l2.str(F("retry in ")).count(wait).ch('s');
      } else {
        l2.str(F("needs ")).amps(m.expectedNeed(i));
      }
      l2.to(13).ch('P').count(c.priority);
      break;
    }
    case SocketState::Deferred:
      if (m.supplySource() == SupplySource::Backup) {
        l2.str(F("held: inverter"));
      } else {
        l2.str(F("held: peak rate"));
      }
      break;
    case SocketState::LockedOut: l2.str(F("hold btn: reset")); break;
    case SocketState::UserOff: l2.str(F("off by user")); break;
    case SocketState::FailSafe: l2.str(F("sensor fault")); break;
    default: l2.str(F("not in use")); break;
  }
}

void Display::composeEnergy() {
  const float wh = app_.energy().totalWh();
  Line l1(frame_[0]);
  l1.ch('E').ch(' ');
  if (wh < 1000.0f) {
    l1.num(wh, wh < 100.0f ? 2 : 1).str(F("Wh"));
  } else {
    l1.num(wh / 1000.0f, 3).str(F("kWh"));
  }
  l1.to(11).num(app_.voltage(), 1).ch('V');

  Line(frame_[1]).str(F("pk ")).amps(app_.peakCurrent()).str(F(" shed ")).count(app_.events().count(EventType::Shed));
}

void Display::flush() {
  for (uint8_t row = 0; row < 2; ++row) {
    uint8_t col = 0;
    while (col < kCols) {
      if (frame_[row][col] == shown_[row][col]) {
        ++col;
        continue;
      }
      lcd_->setCursor(col, row);
      while (col < kCols && frame_[row][col] != shown_[row][col]) {
        lcd_->write(static_cast<uint8_t>(frame_[row][col]));
        shown_[row][col] = frame_[row][col];
        ++col;
      }
    }
  }
}

}  // namespace sxb
