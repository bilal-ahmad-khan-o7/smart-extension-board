#include "Telemetry.h"

#include "../app/App.h"
#include "Format.h"

namespace sxb {
namespace telemetry {

void emit(Print& out, const App& app, uint32_t nowMs) {
  const LoadManager& m = app.manager();
  const uint8_t n = app.socketCount();

  out.print(F("{\"t\":"));
  fmt::fixed(out, nowMs / 1000.0f, 1);
  out.print(F(",\"i\":"));
  fmt::fixed(out, m.currentA(), 3);
  out.print(F(",\"b\":"));
  fmt::fixed(out, m.budgetA(), 2);
  out.print(F(",\"v\":"));
  fmt::fixed(out, app.voltage(), 1);
  out.print(F(",\"lv\":"));
  out.print(static_cast<uint8_t>(m.level()));
  out.print(F(",\"h\":"));
  fmt::fixed(out, m.overload().heatFraction(), 2);
  out.print(F(",\"src\":"));
  out.print(static_cast<uint8_t>(m.supplySource()));
  out.print(F(",\"tb\":"));
  out.print(static_cast<uint8_t>(m.tariffBand()));
  out.print(F(",\"sim\":"));
  out.print(app.simulationActive() ? 1 : 0);

  out.print(F(",\"st\":["));
  for (uint8_t i = 0; i < n; ++i) {
    if (i) out.print(',');
    out.print(static_cast<uint8_t>(m.socket(i).state));
  }
  out.print(F("],\"d\":["));
  for (uint8_t i = 0; i < n; ++i) {
    if (i) out.print(',');
    fmt::fixed(out, m.relayOn(i) ? m.socket(i).drawA : 0.0f, 2);
  }
  out.print(F("],\"wh\":"));
  fmt::fixed(out, app.energy().totalWh(), 2);
  out.println('}');
}

}  // namespace telemetry
}  // namespace sxb
