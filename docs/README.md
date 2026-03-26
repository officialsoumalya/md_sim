# Low-Latency Market Data Feed Handler

A high-performance, event-driven C++ market data feed handler and exchange simulator. This project is designed to process high-frequency trading ticks (up to 500,000 msgs/sec) with sub-microsecond parsing overhead using zero-copy memory management, lock-free data structures, and Linux `epoll`.

## Project Overview

This repository contains two primary standalone applications:
1. **Exchange Simulator (Server):** Generates realistic market ticks using Geometric Brownian Motion (GBM) and broadcasts them to connected clients via a non-blocking TCP server.
2. **Feed Handler (Client):** Consumes the binary TCP stream using Edge-Triggered `epoll`, parses messages with zero allocations in the hot path, updates a lock-free Sequence Lock (SeqLock) cache, and renders a live ANSI terminal dashboard.

## Prerequisites

Since this system utilizes Linux-specific system calls (`epoll`, `pthread_setaffinity_np`) for low-latency networking and thread pinning, it must be built and run on a Linux environment (or WSL2 on Windows).

* **OS:** Linux (Ubuntu/Debian, CentOS, Alpine, etc.) or WSL2
* **Compiler:** GCC 9.0+ or Clang 10.0+ (Must support C++17)
* **Build System:** CMake 3.10 or higher
* **Libraries:** `pthread` (Standard POSIX threads)
* **Build:** mkdir build
cd build
cmake ..
make -j$(nproc)

To start the exchange simulator: ./exchange_simulator
To start the feed handler : ./feed_client

## 📁 Repository Structure

```text
.
├── CMakeLists.txt              # Build configuration
├── README.md                   # This startup guide
├── docs/                       # Architectural and performance documentation
│   ├── DESIGN.md
│   ├── GBM.md
│   ├── NETWORK.md
│   ├── PERFORMANCE.md
│   └── QUESTIONS.md
└── src/
    ├── common/                 # Shared protocols, cache, and latency tracking
    ├── server/                 # Exchange simulator and GBM tick generator
    └── client/                 # Feed handler, epoll networking, and visualizer
