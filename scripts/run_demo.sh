#!/usr/bin/env bash
# Builds Cinderpipe (if needed) and runs the bundled example pipeline,
# showing isolated step execution, a timeout being enforced, and the final
# build report.
set -euo pipefail
cd "$(dirname "$0")/.."

if [ ! -x build/cinderpipe ]; then
  echo "=== Building Cinderpipe ==="
  cmake -B build -S .
  cmake --build build
fi

echo "=== Running unit tests ==="
./build/cinderpipe_tests

echo
echo "=== Running example pipeline (examples/demo-pipeline.cinder) ==="
echo "Note: this pipeline deliberately includes a step that exceeds its"
echo "timeout, to demonstrate the sandbox killing a runaway step."
echo
set +e
./build/cinderpipe examples/demo-pipeline.cinder
RC=$?
set -e
echo "cinderpipe exited with code $RC (expected: 1, because 'slow-step' times out on purpose)"
