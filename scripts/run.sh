#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build"

if [ ! -x "${BUILD_DIR}/restaurant_gui" ]; then
    echo "Binaries not built yet. Running scripts/build.sh..."
    "${SCRIPT_DIR}/build.sh"
fi

# Clean up any leftover FIFOs from a prior crashed session
rm -f /tmp/b3_orders /tmp/b3_ready /tmp/b3_paid /tmp/b3_ctl

cleanup() {
    rm -f /tmp/b3_orders /tmp/b3_ready /tmp/b3_paid /tmp/b3_ctl
}
trap cleanup EXIT

echo "=== Launching Restaurant Kitchen System (B3) ==="
exec "${BUILD_DIR}/restaurant_gui" "$@"
