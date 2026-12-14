#!/usr/bin/env bash
# Build and run the S1 erasure-recovery simulator (host only, no radio).
#   bash tests/host/run_sim_s1_repair.sh [--limit N] [sim args]
# --limit sets WMBUS_S1_MAX_ERASURES_PER_BLOCK for this build (firmware: 5).
set -euo pipefail
cd "$(dirname "$0")/../.."
limit=5
if [[ "${1:-}" == "--limit" ]]; then limit="$2"; shift 2; fi
mkdir -p build
g++ -std=c++17 -O2 -Wall -Wextra -Wno-unused-variable -DWMBUS_S1_MAX_ERASURES_PER_BLOCK="$limit" \
  -Itests/host -Icomponents/wmbus_radio \
  tests/host/sim_s1_repair.cpp components/wmbus_radio/decode3of6.cpp components/wmbus_radio/packet.cpp \
  -o "build/sim_s1_repair_${limit}"
"./build/sim_s1_repair_${limit}" "$@"
