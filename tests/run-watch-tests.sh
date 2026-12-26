#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/tests
for platform in emery diorite; do
  sdk_include="$(pebble sdk include-path "$platform")"
  mode=PBL_COLOR
  if [ "$platform" = diorite ]; then mode=PBL_BW; fi
  gcc -std=gnu11 -O2 -fshort-enums -ffunction-sections -fdata-sections \
    -D"$mode" -DPBL_HEALTH -D"PBL_PLATFORM_${platform^^}" \
    -Itests/include -I"$sdk_include" -Ibuild/include -I"build/$platform" \
    tests/watch.test.c -Wl,--gc-sections -lm -o "build/tests/watch-tests-$platform"
  "build/tests/watch-tests-$platform"
done
