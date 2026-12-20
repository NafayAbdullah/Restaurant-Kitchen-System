#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build"

if [ ! -x "${BUILD_DIR}/order_dispatcher" ]; then
    echo "Build the project first with ./scripts/build.sh"
    exit 1
fi

rm -f /tmp/b3_orders /tmp/b3_ready /tmp/b3_paid /tmp/b3_ctl

echo "=== 1. Running CTest unit tests ==="
ctest --test-dir "${BUILD_DIR}" --output-on-failure

echo "=== 2. Running End-to-End Multi-Process Integration Test ==="
LOG_DIR=$(mktemp -d)
trap 'kill ${PID_ORD:-} ${PID_KIT:-} ${PID_BIL:-} 2>/dev/null || true; rm -rf "${LOG_DIR}"; rm -f /tmp/b3_*' EXIT

# Create command FIFOs for headless feeding
mkfifo "${LOG_DIR}/ord_in" "${LOG_DIR}/kit_in" "${LOG_DIR}/bil_in"

"${BUILD_DIR}/biller" --auto-pay < "${LOG_DIR}/bil_in" > "${LOG_DIR}/bil.out" 2>&1 &
PID_BIL=$!
"${BUILD_DIR}/kitchen_manager" < "${LOG_DIR}/kit_in" > "${LOG_DIR}/kit.out" 2>&1 &
PID_KIT=$!
"${BUILD_DIR}/order_dispatcher" < "${LOG_DIR}/ord_in" > "${LOG_DIR}/ord.out" 2>&1 &
PID_ORD=$!

# Keep command FIFOs open
exec 3>"${LOG_DIR}/ord_in" 4>"${LOG_DIR}/kit_in" 5>"${LOG_DIR}/bil_in"

sleep 1

# Submit 5 orders across Terminal 1 & Terminal 2 (including 3 take-away orders to test 2-rider semaphore)
echo "SUBMIT|1|1|0|1:1,6:1|Table 1" >&3
echo "SUBMIT|2|2|0|2:1,5:1|Table 2" >&3
echo "SUBMIT|1|3|1|9:1|Addr 1" >&3
echo "SUBMIT|2|4|1|5:1|Addr 2" >&3
echo "SUBMIT|1|5|1|6:1|Addr 3" >&3

sleep 8

echo "SHUTDOWN" >&3
echo "SHUTDOWN" >&4
echo "SHUTDOWN" >&5
exec 3>&- 4>&- 5>&-

wait "${PID_ORD}" || true
wait "${PID_KIT}" || true
wait "${PID_BIL}" || true

echo "--- Orders Log ---"
cat "${LOG_DIR}/ord.out"
echo "--- Kitchen Log ---"
cat "${LOG_DIR}/kit.out"
echo "--- Billing Log ---"
cat "${LOG_DIR}/bil.out"

echo "=== 3. Checking for leftover FIFOs or zombies ==="
ls -l /tmp/b3_* 2>/dev/null && { echo "ERROR: Leftover FIFOs found"; exit 1; } || echo "[PASS] All /tmp/b3_* FIFOs cleaned up"
ps -eo pid,stat,comm | grep -E 'terminal_worker|cook_station|delivery_rider' || echo "[PASS] Zero leftover workers or zombies"

echo "=== Integration Test Finished ==="
