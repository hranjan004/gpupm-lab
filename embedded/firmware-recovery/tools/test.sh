#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
python3 -m unittest discover -s tests -v
