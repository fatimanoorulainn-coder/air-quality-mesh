#!/usr/bin/env bash
# Runs the Unity test suites with plain g++ (no PlatformIO needed).
# Usage: scripts/run_tests_gcc.sh <path-to-Unity> <path-to-ArduinoJson>
#   git clone https://github.com/ThrowTheSwitch/Unity.git
#   git clone --branch v7.2.1 https://github.com/bblanchon/ArduinoJson.git
# Normally you would just run:  pio test -e native
set -euo pipefail
UNITY=${1:?path to Unity}
AJSON=${2:?path to ArduinoJson}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(mktemp -d)
FLAGS="-std=c++11 -Wall -Wextra -Werror -g -fsanitize=address,undefined"
INC="-I$ROOT/lib/aq_core/src -I$ROOT/test/support -I$UNITY/src -I$AJSON/src"
fail=0
gcc -g -fsanitize=address,undefined -I"$UNITY/src" -c "$UNITY/src/unity.c" -o "$OUT/unity.o"
for dir in "$ROOT"/test/test_*/; do
  name=$(basename "$dir")
  g++ $FLAGS $INC "$dir"*.cpp "$ROOT"/lib/aq_core/src/*.cpp "$OUT/unity.o" -o "$OUT/$name"
  echo "=== $name"
  if ! "$OUT/$name"; then fail=1; fi
done
exit $fail
