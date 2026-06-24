# CppReactorServer

`CppReactorServer` is a C++17 Reactor-style HTTP static-file server. The primary implementation targets Linux with non-blocking sockets, `epoll`, `eventfd`, `timerfd`, and a worker thread pool. The repository also includes a Windows-native fallback target based on Winsock `select`, so the project can build and run on Windows hosts where WSL cannot be installed from the current shell.

## Features

- Linux Reactor target: `epoll`, `Channel`, `Acceptor`, `TcpConnection`, `EventLoop`, `eventfd`, and `timerfd` idle cleanup.
- Windows fallback target: Winsock non-blocking sockets, readiness polling, connection management, idle cleanup, and worker pool dispatch.
- Shared HTTP GET parser and static-file service.
- Static files for `html`, `txt`, `css`, `js`, `json`, `jpg`, `png`, `gif`, and `svg`.
- Fixed-size worker `ThreadPool` for request parsing and file response work.
- Smoke and pressure test scripts for Linux/WSL and Windows.

## Windows Quick Start

Requirements:

- Windows 10/11 x64.
- Visual Studio 2022 C++ build tools.
- CMake 3.16 or newer.
- PowerShell.

Build:

```powershell
cd E:\C++_Reactor_Server
cmake -S . -B build-windows -A x64
cmake --build build-windows --config Release
```

Run:

```powershell
.\build-windows\Release\reactor_server_windows.exe --port 8080 --threads 4 --root static --idle-timeout 60
```

Verify:

```powershell
Invoke-WebRequest -UseBasicParsing http://127.0.0.1:8080/
Invoke-WebRequest -UseBasicParsing http://127.0.0.1:8080/hello.txt
```

Automated tests:

```powershell
powershell -ExecutionPolicy Bypass -File .\tests\smoke_test.ps1 -Port 8080
powershell -ExecutionPolicy Bypass -File .\tests\pressure_test.ps1 -Port 8080 -Requests 2000 -Concurrency 50 -Threads 4
```

## Linux / WSL Quick Start

Requirements:

- Linux or WSL2 Ubuntu.
- CMake 3.16 or newer.
- GCC or Clang with C++17 support.
- `curl` for smoke testing.
- Optional: `wrk` or `apache2-utils` for pressure testing.

Build:

```bash
cd /mnt/e/C++_Reactor_Server
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

Run:

```bash
./build/reactor_server --port 8080 --threads 4 --root static --idle-timeout 60
```

Test:

```bash
bash tests/smoke_test.sh
bash tests/pressure_test.sh
```

## Installing WSL2 Ubuntu

The current shell used for this setup was not elevated, so WSL optional features could not be enabled automatically. Run these commands from an Administrator PowerShell window if you want the Linux `epoll` target on Windows:

```powershell
wsl --install -d Ubuntu
wsl --set-default-version 2
```

Restart Windows if prompted, then open Ubuntu and install dependencies:

```bash
sudo apt update
sudo apt install -y build-essential cmake curl apache2-utils
```

If `wrk` is preferred:

```bash
sudo apt install -y wrk
```

The Windows `E:` drive is available in WSL as `/mnt/e`, so the project path is:

```bash
cd /mnt/e/C++_Reactor_Server
```

## Measured Windows Result

A real pressure test was run on this Windows host using the Windows-native target:

```text
Target: http://127.0.0.1:8080/hello.txt
Requests: 2000
Concurrency: 50
Completed: 2000
Errors: 0
DurationSeconds: 30.568
RequestsPerSecond: 65.43
LatencyAvgMs: 762.379
LatencyP50Ms: 1010.136
LatencyP95Ms: 1021.046
LatencyP99Ms: 1040.506
```

Full result file: `tests/results/pressure_windows_20260625_000235.txt`.

The Windows fallback uses `select`, so it is intended as a compatibility route. For higher concurrency and closer alignment with the original project goal, run the Linux `epoll` target inside WSL2 or native Linux.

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
├── src_windows
│   └── WindowsReactorServer.cpp
├── static
│   ├── hello.txt
│   └── index.html
└── tests
    ├── pressure_test.ps1
    ├── pressure_test.sh
    ├── results
    ├── smoke_test.ps1
    └── smoke_test.sh
```

## Troubleshooting

- `wsl` reports WSL is not installed: open Administrator PowerShell and run `wsl --install -d Ubuntu`.
- `Get-WindowsOptionalFeature` says elevation is required: reopen PowerShell as Administrator.
- Windows port already in use: rerun scripts with another port, for example `-Port 18080`.
- CMake cannot find a generator: install Visual Studio 2022 C++ build tools or run from a Developer PowerShell.
- Linux pressure script cannot find `wrk` or `ab`: install `wrk` or `apache2-utils`.

## Self-Check

- Windows build: passed with MSVC and CMake.
- Windows smoke test: passed for `/` and `/hello.txt`.
- Windows pressure test: passed, 2000 completed requests, 0 errors.
- WSL2: not installed on this host and cannot be enabled from the current non-admin shell.
- Linux epoll source remains intact for WSL/native Linux builds.