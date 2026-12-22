#!/usr/bin/env bash
# Build and run the S1 erasure-recovery simulator (host only, no radio).
#   bash tests/host/run_sim_s1_repair.sh [--limit N] [--dense N] [sim args]
# --limit sets WMBUS_S1_MAX_ERASURES_PER_BLOCK for this build (firmware: 7),
# --dense the count up to which they need not be spread out (firmware: 5; the
# same as --limit switches the spread rule off).
set -euo pipefail
cd "$(dirname "$0")/../.."
limit=7
dense=5
while [[ "${1:-}" == "--limit" || "${1:-}" == "--dense" ]]; do
  if [[ "$1" == "--limit" ]]; then limit="$2"; else dense="$2"; fi
  shift 2
done
mkdir -p build
g++ -std=c++17 -O2 -Wall -Wextra -Wno-unused-variable -DWMBUS_S1_MAX_ERASURES_PER_BLOCK="$limit" \
  -DWMBUS_S1_DENSE_ERASURES="$dense" \
  -Itests/host -Icomponents/wmbus_radio \
  tests/host/sim_s1_repair.cpp components/wmbus_radio/decode3of6.cpp components/wmbus_radio/packet.cpp \
  -o "build/sim_s1_repair_${limit}_${dense}"
"./build/sim_s1_repair_${limit}_${dense}" "$@"
