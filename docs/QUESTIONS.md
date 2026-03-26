# Answers to Critical Thinking Questions

### 1. Exchange Simulator
* **How do you efficiently broadcast to multiple clients without blocking?**
    By utilizing non-blocking sockets and `epoll`. We loop through active clients and call `send()`. If a client is full, `send()` returns `EAGAIN`, and we instantly move to the next client without pausing the thread.
* **What happens when a client's TCP send buffer fills up?**
    The kernel refuses to accept more bytes, and `send()` returns `-1` with `EAGAIN`. In our low-latency design, we intentionally drop this packet for that specific client to prevent slow consumers from bottlenecking the entire exchange.
* **How do you ensure fair distribution when some clients are slower?**
    Because we never block on write, fast clients always receive their data immediately. Slower clients will simply experience sequence gaps as the server discards packets they cannot ingest fast enough.
* **How would you handle 1000+ concurrent client connections?**
    The current `epoll` architecture naturally scales to thousands of connections. However, for 1000+ clients, iterating through a vector to call `send()` sequentially would introduce latency for the clients at the end of the list. We would need to implement a dedicated fan-out/multicast architecture, potentially utilizing multiple worker threads or utilizing UDP Multicast instead of TCP.

### 2. TCP Client Socket
* **Why use epoll edge-triggered instead of level-triggered for feed handler?**
    Edge-triggered (`EPOLLET`) reduces system call overhead. The kernel only interrupts the application once when the state changes from unreadable to readable, rather than continuously polling the descriptor.
* **How do you handle the case where recv() returns EAGAIN/EWOULDBLOCK?**
    This indicates the kernel buffer has been fully drained. The client safely exits its `while(true)` read loop and returns control to `epoll_wait` to listen for the next batch of network packets.
* **What happens if the kernel receive buffer fills up?**
    The client's TCP stack will advertise a zero window size to the server. The server will then receive `EAGAIN` on its end and begin dropping packets, resulting in sequence gaps on the client side once reading resumes.
* **How do you detect a silent connection drop (no FIN/RST)?**
    TCP Keepalives or application-level Heartbeat messages. If the client receives no data or heartbeats within a specific timeout threshold, it assumes a silent drop and forces a socket reconnect.
* **Should reconnection logic be in the same thread or separate?**
    In our implementation, it is handled in the same thread using a non-blocking `connect()` and `poll()`. However, in a production system with multiple feeds, blocking the network thread for a 5-second backoff is dangerous; reconnection should ideally be delegated to a background watchdog thread.

### 3. Binary Protocol Parser
* **How do you buffer incomplete messages across multiple recv() calls efficiently?**
    By utilizing a small, fixed-size static buffer array inside the parser. We strictly copy *only* the fragmented bytes into this buffer, complete the parsing on the next network cycle, and resume zero-copy casting for the rest of the stream.
* **What happens when you detect a sequence gap—drop it or request retransmission?**
    We drop it and increment a statistics counter. In low-latency trading, stale data is useless. Pausing the feed handler to request TCP retransmission would cause unacceptable microsecond latency spikes; we always want the freshest order book state.
* **How would you handle messages arriving out of order?**
    Standard TCP guarantees in-order delivery of bytes. If we were using UDP, out-of-order packets would require a ring buffer sequenced by the message header's sequence number to re-order them before applying them to the cache.
* **How do you prevent buffer overflow with malicious large message lengths?**
    The parser strictly relies on the hardcoded `sizeof()` our statically defined struct payloads based on the 2-byte Message Type. We never allocate buffer memory based on an arbitrary length field provided by the network payload.

### 4. Lock-Free Symbol Cache
* **How do you prevent readers from seeing inconsistent state during updates?**
    By using a Sequence Lock. The writer increments an atomic counter to an odd state before writing, and even state after. Readers spin if they see an odd counter, or if the counter changes during their read, guaranteeing no torn reads.
* **What memory ordering do you need for atomic operations?**
    The writer uses `std::memory_order_release` to ensure all preceding memory writes (the actual struct data) are visible to other threads before the sequence counter is incremented. The reader uses `std::memory_order_acquire` to ensure it sees those writes.
* **How do you handle cache line bouncing with single writer, visualization reader?**
    The `CacheEntry` struct is aligned to 64 bytes (`alignas(64)`). This prevents "false sharing," ensuring that writing to Symbol A does not invalidate the CPU cache line for Symbol B, isolating the thread contention purely to the symbol actively being updated.
* **Do you need read-copy-update (RCU) pattern here?**
    No. RCU is excellent for highly concurrent reads of dynamically sized linked structures (like trees/lists). Since our cache is a pre-allocated fixed-size array of small primitives, a SeqLock is significantly faster and less complex.

### 5. Terminal Visualization & Performance
* **How do you calculate percentiles faster than O(n log n) sorting?**
    By using an approximate histogram. We bucket the latency values into 1-microsecond fixed arrays during the read phase (O(N)). We can then calculate any percentile linearly (O(K) where K is the number of buckets) by finding the cumulative frequency threshold.
* **How do you minimize the overhead of timestamping?**
    `std::chrono::high_resolution_clock` relies on Linux's vDSO mechanism. It reads the system time from a memory page mapped directly into the process space, entirely bypassing the expensive context switch of a traditional `sys_clock_gettime` kernel call.
