#!/usr/bin/env bash
# Builds and runs the host-side unit tests (and the scenario simulator) with g++.
# Same steps as build.ps1, for Linux, macOS and WSL.
#   bash host/build.sh              # unit tests
#   bash host/build.sh --scenario   # also runs the evening scenario (build/evening_scenario.csv)
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
src="$here/../firmware/SmartExtensionBoard/src"
out="$here/build"
mkdir -p "$out"

flags=(-std=c++14 -O1 -Wall -Wextra -Wshadow -I "$src" -I "$here")
core=("$src"/core/*.cpp)

g++ "${flags[@]}" "${core[@]}" "$here/BoardSim.cpp" "$here"/tests/*.cpp -o "$out/unit_tests"
"$out/unit_tests"

if [[ "${1:-}" == "--scenario" ]]; then
  g++ "${flags[@]}" "${core[@]}" "$here/BoardSim.cpp" "$here/scenario/evening_scenario.cpp" -o "$out/evening_scenario"
  "$out/evening_scenario" "$out/evening_scenario.csv"
fi
