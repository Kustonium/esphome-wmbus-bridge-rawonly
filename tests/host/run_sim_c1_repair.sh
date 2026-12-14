#!/usr/bin/env bash
# Build and run the C1 format A bit-repair simulator (host only, no radio).
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build
g++ -std=c++17 -O2 -Wall -Wextra -Itests/host -Icomponents/wmbus_radio \
  tests/host/sim_c1_repair.cpp -o build/sim_c1_repair
./build/sim_c1_repair "$@"
