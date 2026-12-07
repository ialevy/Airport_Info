#!/usr/bin/env bash
# Builds and runs the PC-side tests. Needs g++ and the single-header ArduinoJson (v7):
#   curl -L -o /tmp/aj/ArduinoJson.h https://github.com/bblanchon/ArduinoJson/releases/download/v7.2.1/ArduinoJson-v7.2.1.h
# then:  AJ=/tmp/aj ./run.sh
set -e
cd "$(dirname "$0")"
AJ="${AJ:-/tmp/aj}"
g++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -I. -I"$AJ" test_logic.cpp -o /tmp/esp32_logic_test
/tmp/esp32_logic_test
