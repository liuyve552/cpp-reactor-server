#!/usr/bin/env bash
set -euo pipefail

PORT="${PORT:-8080}"
CONNECTIONS="${CONNECTIONS:-200}"
REQUESTS="${REQUESTS:-20000}"
THREADS="${THREADS:-4}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build"
RESULT_DIR="${ROOT_DIR}/tests/results"
RESULT_FILE="${RESULT_DIR}/pressure_$(date +%Y%m%d_%H%M%S).txt"

mkdir -p "${RESULT_DIR}"

cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" -j"$(nproc)"

"${BUILD_DIR}/reactor_server" --port "${PORT}" --threads "${THREADS}" --root "${ROOT_DIR}/static" >"${BUILD_DIR}/server.log" 2>&1 &
SERVER_PID=$!
trap 'kill ${SERVER_PID} 2>/dev/null || true' EXIT
sleep 1

{
  echo "Pressure test date: $(date -Is)"
  echo "Target: http://127.0.0.1:${PORT}/"
  echo "Connections: ${CONNECTIONS}"
  echo "Requests: ${REQUESTS}"
  echo

  if command -v wrk >/dev/null 2>&1; then
    echo "Tool: wrk"
    wrk -t"${THREADS}" -c"${CONNECTIONS}" -d30s "http://127.0.0.1:${PORT}/"
  elif command -v ab >/dev/null 2>&1; then
    echo "Tool: ab"
    ab -n "${REQUESTS}" -c "${CONNECTIONS}" "http://127.0.0.1:${PORT}/"
  else
    echo "Neither wrk nor ab was found. Install wrk or apache2-utils and rerun this script."
    exit 2
  fi
} | tee "${RESULT_FILE}"

echo "pressure result saved to ${RESULT_FILE}"

