#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
: "${IDF_PATH:?Source the ESP-IDF v5.5.6 export.sh first}"
test "$(git -C "$IDF_PATH" describe --tags --exact-match)" = v5.5.6
idf.py -C firmware build
idf.py -C firmware -B build-lab -D SDKCONFIG=sdkconfig.lab -D 'SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.lab.defaults' build
