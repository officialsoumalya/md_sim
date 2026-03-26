# Network Layer Implementation Details

## 1. Server-Side Design
The `ExchangeSimulator` utilizes a single-threaded, non-blocking `epoll` architecture to handle multiple clients concurrently.
* **Multi-Client Handling:** The server socket is registered with `epoll` in level-triggered mode. `accept4()` is used with `SOCK_NONBLOCK` to instantly create non-blocking file descriptors for incoming clients.
* **Broadcast Strategy:** The server iterates over an active client list. To prevent a single slow consumer from blocking the market data feed for everyone, the server utilizes `send()` with the `MSG_NOSIGNAL` flag. If the kernel's send buffer is full (`EAGAIN`), the server drops the packet for that specific client and proceeds.
* **Connection State:** Disconnections (detected via `EPOLLRDHUP` or `EPIPE`) are handled by immediately removing the file descriptor from the `epoll` instance and erasing the client from the broadcast list.

## 2. Client-Side Design
The `FeedHandler` represents the core networking client, designed for absolute minimum latency.
* **epoll vs. select/poll:** `epoll` is utilized because its performance scales O(1) with the number of monitored file descriptors, whereas `select`/`poll` scale O(N).
* **Edge-Triggered Tradeoffs:** We use Edge-Triggered (`EPOLLET`) mode for the client socket. This is more efficient as the kernel only notifies the application once when data arrives. However, it requires the application to aggressively `recv()` in a loop until `EAGAIN` is returned, ensuring no bytes are left in the kernel buffer.

## 3. TCP Stream Handling
TCP provides a stream of bytes, not discrete messages. Packet fragmentation is expected.
* **Partial Read Buffering:** The `BinaryParser` maintains a small internal staging buffer (64 bytes). If the network loop reads an incomplete message (e.g., only 10 bytes of a 16-byte header), these bytes are copied to the staging buffer.
* **Zero-Copy Resumption:** On the next `recv()`, the parser completes the message in the staging buffer, and then immediately resumes zero-copy parsing directly from the main 64KB network receive buffer.

## 4. Connection Management & Recovery
* **Backoff Algorithm:** The client employs an exponential backoff strategy for reconnections. If the connection fails, it waits 100ms, doubling the wait time on subsequent failures up to a maximum of 5000ms.
* **Error Handling:** Kernel-level TCP errors (like `ECONNRESET`) are caught by `epoll` error flags (`EPOLLERR | EPOLLHUP`). The client responds by gracefully tearing down the socket, resetting its state, and jumping into the reconnection loop automatically.
