#!/usr/bin/env bash
# Host-side wrapper: run the container smoke test.
#   ./tests/run-smoke.sh
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
runner="$(dirname "$here")/rp2350-build.sh"
cd "$here/smoke"
exec "$runner" -- /bin/bash -lc './smoke.sh'
