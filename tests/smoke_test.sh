#!/usr/bin/env bash
set -euo pipefail

PORT="${PORT:-8080}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build"

cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" -j"$(nproc)"

"${BUILD_DIR}/reactor_server" --port "${PORT}" --threads 4 --root "${ROOT_DIR}/static" >"${BUILD_DIR}/server.log" 2>&1 &
SERVER_PID=$!
trap 'kill ${SERVER_PID} 2>/dev/null || true' EXIT

sleep 1

curl -fsS "http://127.0.0.1:${PORT}/" | grep -q "CppReactorServer"
curl -fsS "http://127.0.0.1:${PORT}/hello.txt" | grep -q "hello from"

echo "smoke test passed on port ${PORT}"

