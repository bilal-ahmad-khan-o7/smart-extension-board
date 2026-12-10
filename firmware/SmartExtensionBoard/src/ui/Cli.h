/**
 * @file Cli.h
 * @brief Serial console: configure the board without reflashing it.
 *
 * Open the Serial Monitor at 115200 baud, line ending "Newline", and type
 * `help`. Every command and its help text live in one table in Cli.cpp, so
 * adding a command is one handler plus one table row.
 */
#pragma once

#include <Arduino.h>

namespace sxb {

class App;

class Cli {
 public:
  static constexpr uint8_t kLineMax = 64;
  static constexpr uint8_t kMaxArgs = 6;

  Cli(App& app, Stream& io) : app_(app), io_(io) {}

  /// Read whatever has arrived; execute complete lines. Never blocks.
  void poll();

 private:
  void execute(char* line);

  App& app_;
  Stream& io_;
  char line_[kLineMax] = {};
  uint8_t len_ = 0;
  bool overflow_ = false;
};

}  // namespace sxb
