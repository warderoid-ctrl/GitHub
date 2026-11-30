#!/bin/sh
# Builds and runs the core's tests on this computer. Needs only g++.
set -e
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/terralink-host-test"
g++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined \
    test_main.cpp ../../lib/core/machine.cpp ../../lib/core/planner.cpp ../../lib/core/ebb.cpp -o "$OUT"
"$OUT"
