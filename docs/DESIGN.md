# System Architecture & Design Document

## 1. System Architecture
The system is built as a highly decoupled, low-latency client-server architecture utilizing asynchronous, event-driven network I/O.
* **Server (Exchange Simulator):** Operates on a single-threaded event loop utilizing `epoll`. It handles client connections, disconnection events, and high-frequency tick generation sequentially, ensuring no thread-synchronization overhead in the critical path.
* **Client (Feed Handler):** Utilizes a multi-threaded architecture separated by concern:
    * **Network Thread:** A dedicated hot-path thread running an `epoll` event loop. It handles socket reads, zero-copy binary parsing, and updating the lock-free cache.
    * **Visualization Thread:** A secondary thread that periodically polls the lock-free cache to calculate statistics and render the ANSI terminal UI without interrupting the network thread.

## 2. Geometric Brownian Motion (GBM)
To generate realistic market data, the server simulates price movements using the discrete-time approximation of the GBM stochastic differential equation:
dS = μ * S * dt + σ * S * dW
* **Implementation:** The continuous Wiener process (dW) is modeled discretely using a Box-Muller transform to generate normally distributed random variables.
* **Parameters:** Each symbol is initialized with an independent drift (μ between -0.05 and 0.05) and volatility (σ between 0.01 and 0.06).
* **Realism:** Bid-ask spreads are dynamically calculated as a randomized percentage (0.05% to 0.2%) of the current simulated mid-price, ensuring quotes scale naturally with asset value.

## 3. Network Layer Design
Both the simulator and the feed handler rely on Linux `epoll` for non-blocking I/O.
* **Server Handling:** Uses standard level-triggered `epoll` for client multiplexing. Flow control is handled by utilizing non-blocking `send()` calls. If a client's TCP receive window is full, the server intentionally drops the packet for that specific client to prevent head-of-line blocking for faster consumers.
* **Client Handling:** Employs **Edge-Triggered** `epoll` (`EPOLLET`). When a read event triggers, the client aggressively drains the socket into a 4MB receive buffer using a `while(true)` loop until `EAGAIN` is encountered.
* **Reconnection Logic:** Connection drops trigger an automatic reconnection sequence with an exponential backoff strategy (capping at 5 seconds) to prevent SYN flood storms during exchange outages.

## 4. Memory Management Strategy
To satisfy strict low-latency requirements, dynamic heap allocations (`new`/`malloc`) are strictly forbidden in the hot path.
* **Zero-Copy Parsing:** The `BinaryParser` processes messages directly from the socket's stack-allocated read buffer. Data is only copied into a small staging buffer if a message is fragmented across network packets.
* **Contiguous Memory:** The lock-free symbol cache utilizes a dynamically allocated array managed by a `std::unique_ptr`. This guarantees spatial locality in memory and zero reallocation overhead.

## 5. Concurrency Model
The system requires sharing market state between a single writer (the high-frequency network thread) and a single reader (the visualization thread). We employ a **Sequence Lock (SeqLock)** pattern using atomic operations to guarantee lock-free, consistent reads.
* **The Writer:** Increments an atomic sequence counter to an odd number, writes the market state, and increments it to an even number. It utilizes `std::memory_order_release` to establish a memory barrier.
* **The Reader:** Reads the sequence number before and after copying the state using `std::memory_order_acquire`. If the sequence is odd or the before/after sequences do not match, the reader spins and retries.

## 6. Visualization Design
The UI avoids external libraries like `ncurses` to minimize dependencies and overhead.
* **Event Loop:** The visualizer operates on an independent thread, waking up every 500ms to poll the `LockFreeSymbolCache`.
* **Rendering:** It constructs the entire UI frame in memory using a `std::ostringstream` and writes it to `std::cout` in a single operation. It utilizes raw ANSI escape codes (`\033[H`) to reset the cursor position and overwrite previous output, eliminating terminal flickering.

## 7. Performance Optimization
* **False Sharing Prevention:** The `MarketState` struct combined with the atomic sequence counter is explicitly aligned to 64 bytes (`alignas(64)`), preventing the network thread and UI thread from continuously invalidating each other's L1/L2 caches.
* **System Call Minimization:** Relying on `clock_gettime` (via `std::chrono`) leverages the Linux vDSO (virtual dynamic shared object), keeping timestamping overhead below 30ns by avoiding user-to-kernel space context switches.
