#!/usr/bin/env bash
# The golden frames: runs the game with --golden-capture (GalaxyEggbertGame::EnableGoldenCaptureMode)
# and compares its pictures with the approved ones in tests/golden/. Every pixel must be the same: the
# capture is deterministic, so any difference is a real change of what is drawn.
#
# The pixels are compared, not the files: the same picture can be packed into a PNG in many ways.
#
# The approved pictures are from desktop OpenGL and Mesa's software renderer, so that is what this
# runs. Another driver, or OpenGL ES, rounds some pixels differently by a little.
#
# Needs a display (xvfb-run or a real one), and Python's numpy and Pillow.
#
#   xvfb-run -a tools/verify_golden_frames.sh build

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

export GALAXY_GRAPHICS="${GALAXY_GRAPHICS:-gl33}" LIBGL_ALWAYS_SOFTWARE="${LIBGL_ALWAYS_SOFTWARE:-1}"
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-dummy}"

frames=(golden_frame_0060.png golden_frame_0120.png golden_frame_0180.png)

# The classic look (GALAXY_EFFECTS=0, whatever the build directory's savedata.txt says), then the 3D
# effects at medium and high (the Setup's "3D effects", 2026-11-09) against their own references in
# tests/golden/effects-<level>/. GOLDEN_UPDATE=1 writes the effects' references from this build
# (after a deliberate change of the effects; the classic ones are only ever replaced by hand).
all_ok=1
check_level() {
    local level="$1" reference_dir="$2"
    for f in "${frames[@]}"; do
        rm -f "${build_dir}/${f}"
    done
    (cd "${build_dir}" && GALAXY_USER_DIR=. GALAXY_EFFECTS="${level}" timeout 180 "./GalaxyEggbert" --golden-capture) > /dev/null 2>&1 || true
    for f in "${frames[@]}"; do
        fresh="${build_dir}/${f}"
        reference="${reference_dir}/${f}"
        label="${f} (effects ${level})"
        if [[ ! -f "${fresh}" ]]; then
            echo "FAIL: ${label} was not captured"
            all_ok=0
        elif [[ "${GOLDEN_UPDATE:-}" == 1 && "${level}" != 0 ]]; then
            mkdir -p "${reference_dir}"
            cp "${fresh}" "${reference}"
            echo "UPDATED: ${label} -> ${reference}"
        elif [[ ! -f "${reference}" ]]; then
            echo "FAIL: ${label} has no reference copy at ${reference}"
            all_ok=0
        elif python3 "${repo_root}/tools/compare_pictures.py" "${reference}" "${fresh}"; then
            echo "PASS: ${label} matches the approved reference"
        else
            echo "FAIL: ${label} differs from the approved reference (${reference})"
            all_ok=0
        fi
    done
}

check_level 0 "${golden_dir}"
check_level medium "${golden_dir}/effects-medium"
check_level high "${golden_dir}/effects-high"

if [[ "${all_ok}" -eq 1 ]]; then
    echo "ALL CHECKS PASSED"
    exit 0
else
    echo "SOME CHECKS FAILED"
    exit 1
fi
