#!/usr/bin/env bash
# The golden trace: runs the game with --golden-capture-trace (GalaxyEggbertGame::EnableGoldenTraceMode),
# which walks Blupi through a fixed script with one jump and writes where he is at every step, and
# compares it with the approved one in tests/golden/. It must be the same byte for byte: movement,
# gravity and collisions are deterministic.
#
# Needs a display (xvfb-run or a real one).
#
#   xvfb-run -a tools/verify_golden_trace.sh build

set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "Usage: $0 <build-dir>" >&2
    exit 2
fi

build_dir="$1"
repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
golden_dir="${repo_root}/tests/golden"
binary="${build_dir}/GalaxyEggbert"

if [[ ! -x "${binary}" ]]; then
    echo "FAIL: ${binary} not found or not executable -- build it first:" >&2
    echo "  cmake --build ${build_dir} --target GalaxyEggbert --parallel 4" >&2
    exit 2
fi

export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-dummy}"

trace="golden_trace.txt"
rm -f "${build_dir}/${trace}"

(cd "${build_dir}" && GALAXY_USER_DIR=. timeout 60 "./GalaxyEggbert" --golden-capture-trace) > /dev/null 2>&1 || true

fresh="${build_dir}/${trace}"
reference="${golden_dir}/${trace}"

if [[ ! -f "${fresh}" ]]; then
    echo "FAIL: ${trace} was not captured"
    exit 1
elif [[ ! -f "${reference}" ]]; then
    echo "FAIL: ${trace} has no reference copy at ${reference}"
    exit 1
elif cmp -s "${fresh}" "${reference}"; then
    echo "PASS: ${trace} matches the approved reference"
    echo "ALL CHECKS PASSED"
    exit 0
else
    echo "FAIL: ${trace} differs from the approved reference (${reference})"
    diff "${fresh}" "${reference}" | head -20 || true
    echo "SOME CHECKS FAILED"
    exit 1
fi
