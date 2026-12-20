#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build"

echo "=== Building Restaurant Kitchen System (B3) ==="
echo "Project root: ${ROOT_DIR}"

for tool in cmake g++; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "ERROR: '$tool' is not installed. Run:"
        echo "  sudo apt update && sudo apt install -y build-essential cmake qt6-base-dev"
        exit 1
    fi
done

cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" -j"$(nproc)"

echo ""
echo "Build complete! Executables are in: ${BUILD_DIR}"
ls -1 "${BUILD_DIR}/restaurant_gui" "${BUILD_DIR}/order_dispatcher" "${BUILD_DIR}/terminal_worker" \
      "${BUILD_DIR}/kitchen_manager" "${BUILD_DIR}/cook_station" "${BUILD_DIR}/biller" "${BUILD_DIR}/delivery_rider"
