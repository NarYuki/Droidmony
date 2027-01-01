#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build/output-qa
c++ -std=c++17 -O2 tests/external-display/qa/desktop_native.cc -o build/output-qa/desktop-native
build/output-qa/desktop-native
c++ -std=c++17 -O2 tests/rotation.cc -o build/output-qa/rotation
build/output-qa/rotation
printf 'Cold-only native geometry and existing viewport: PASS\n'
