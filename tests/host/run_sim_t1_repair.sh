#!/usr/bin/env bash
# Build and run the T1 3-of-6 repair simulator (tests/host/sim_t1_repair.cpp)
# against the firmware's own decode3of6.cpp. Arguments go to the simulator:
#   --trials N   frames per error model (default 200000)
#   --seed S     RNG seed (default fixed, so runs are repeatable)
#   --quick      short fixed run with pass/fail checks (CI)
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build
g++ -std=c++17 -O2 -Wall -Wextra -Wno-unused-variable \
  -Itests/host -Icomponents/wmbus_radio \
  tests/host/sim_t1_repair.cpp components/wmbus_radio/decode3of6.cpp \
  -o build/sim_t1_repair
./build/sim_t1_repair "$@"
