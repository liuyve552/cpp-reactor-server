# CppReactorServer

`CppReactorServer` is a C++17 Linux network server based on the Reactor pattern. It uses non-blocking TCP sockets, `epoll`, `eventfd`, `timerfd`, a worker thread pool, and a small HTTP GET/static-file layer.

## Features

- TCP listening socket with `SO_REUSEADDR` and non-blocking accept.
- Reactor loop based on `epoll`.
- `Channel` abstraction for read/write/close/error events.
- `Acceptor` and `TcpConnection` connection management.
- Worker `ThreadPool` for HTTP parsing and static-file response generation.
- Cross-thread handoff back to the event loop through `eventfd`.
- HTTP GET support for static files including `html`, `txt`, `css`, `js`, `json`, `jpg`, `png`, `gif`, and `svg`.
- Idle connection cleanup through `timerfd`.
- Thread-safe console logger.
- Test scripts for smoke testing and `wrk`/`ab` pressure testing.

## Requirements

- Linux or WSL. Native Windows builds are intentionally rejected because this project depends on Linux APIs: `epoll`, `eventfd`, and `timerfd`.
- CMake 3.16 or newer.
- A C++17 compiler such as GCC 9+ or Clang 10+.
- `curl` for smoke tests.
- Optional: `wrk` or `apache2-utils` for pressure testing.

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

## Run

```bash
./build/reactor_server --port 8080 --threads 4 --root static --idle-timeout 60
```

Arguments:

- `--port`, `-p`: listen port, default `8080`.
- `--threads`, `-t`: worker thread count, default `4`.
- `--root`, `-r`: static document root, default `static`.
- `--idle-timeout`: idle connection timeout in seconds, default `60`.

Verify with:

```bash
curl -v http://127.0.0.1:8080/
curl -v http://127.0.0.1:8080/hello.txt
```

## Tests

Smoke test:

```bash
bash tests/smoke_test.sh
```

Pressure test:

```bash
bash tests/pressure_test.sh
```

The pressure script writes output to `tests/results/pressure_YYYYmmdd_HHMMSS.txt`.

## Example Pressure Result

This repository was generated on a Windows host without WSL installed, so Linux `epoll` runtime tests were not executed locally in this environment. A status note is stored at `tests/results/pressure_NOT_RUN.txt`. Run `tests/pressure_test.sh` inside Linux or WSL to collect real QPS and latency data.

Expected output fields:

- With `wrk`: `Requests/sec`, `Latency`, transfer rate, and socket error counts.
- With `ab`: `Requests per second`, `Time per request`, and percentile latency table.

## Project Structure

```text
.
├── CMakeLists.txt
├── include
│   ├── Acceptor.h
│   ├── Channel.h
│   ├── Epoller.h
│   ├── EventLoop.h
│   ├── Http.h
│   ├── Logger.h
│   ├── NetworkUtil.h
│   ├── Server.h
│   ├── TcpConnection.h
│   └── ThreadPool.h
├── src
│   ├── Acceptor.cpp
│   ├── Channel.cpp
│   ├── Epoller.cpp
│   ├── EventLoop.cpp
│   ├── Http.cpp
│   ├── Logger.cpp
│   ├── NetworkUtil.cpp
│   ├── Server.cpp
│   ├── TcpConnection.cpp
│   ├── ThreadPool.cpp
│   └── main.cpp
├── static
│   ├── hello.txt
│   └── index.html
└── tests
    ├── pressure_test.sh
    └── smoke_test.sh
```

## Design Notes

The main thread owns the `EventLoop`, `epoll` instance, listening socket, connection channels, and timer channel. Incoming HTTP requests are read without blocking. Once a full header is available, the request text is copied to the worker pool. The worker parses HTTP and reads static files, then schedules the response back onto the event-loop thread with `EventLoop::queueInLoop`.

This keeps socket writes and channel updates serialized on the loop thread while still moving file and protocol work off the event loop.

## Self-Check

- Project folder and standard structure: complete.
- Git initialization: expected after copying to `E:\C++_Reactor_Server`.
- CMake configuration: Linux-only by design.
- Server features: TCP accept, `epoll`, non-blocking read/write, HTTP GET, static files, idle timer, logger, thread pool.
- Pressure test script: included; real QPS/latency must be collected under Linux or WSL.

