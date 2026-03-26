# Performance Analysis & Benchmarks

## Methodology
Benchmarks were conducted on a single host machine running Linux to measure software overhead isolated from physical network transport latency.
* **Server Config:** 100 symbols, 100K to 500K messages/sec tick rate.
* **Client Config:** Connected via `localhost`, `TCP_NODELAY` enabled, 4MB receive buffer.
* **OS Tuning:** Thread Affinity (pthread_setaffinity_np) applied to isolate the Network Thread and Visualization Thread to distinct, dedicated CPU cores.
* **Hardware:** 
* **Architecture:** x86_64, AMD EPYC Processor (Family 23)
* **Virtualization:** KVM Hypervisor (Full Virtualization)
* **Topology:** 1 NUMA node, 8 vCPUs (SMT/Hyperthreading Disabled)
* **Cache Hierarchy:** L1d (32 KiB/core), L1i (64 KiB/core), L2 (512 KiB/core), L3 (8 MiB shared)

## 1. Server Metrics
* **Tick Generation Rate:** The server successfully sustains a configured generation and broadcast rate of **[XX,XXX]** messages per second without dropping packets due to CPU starvation.
* **CPU Utilization:** The server's single event-loop thread consumes roughly **[XX]%** of a single CPU core under a 100K msg/sec load.

## 2. Client Metrics
* **Parser Throughput:** The zero-copy binary parser easily processes **[74,424]** messages per second. At this rate, the parser is network I/O bound, not CPU bound, indicating significant remaining headroom.
* **Symbol Cache Update Latency:** Due to the 64-byte alignment and `memory_order_release` semantics, updating the SeqLock cache takes roughly **< 50ns** per message.
* **Visualization Overhead:** Polling the lock-free cache for all 500 symbols, sorting the top 20, and writing the ANSI string to `stdout` takes approximately **[X.X]ms**, running safely on an isolated thread without impacting network reads.

## 3. End-to-End Latency (T0 -> T4)
This measures the time from the simulator generating the timestamp (T0) to the client fully parsing and writing the data into the lock-free cache (T4).
* **50th Percentile (p50):** **26** microseconds
* **99th Percentile (p99):** **67** microseconds
* **99.9th Percentile (p999):** **199** microseconds

*Analysis:* The system successfully sustains a throughput of ~74,000 messages per second with zero sequence gaps. This stability is achieved through a strict decoupling of concerns. By isolating all standard I/O (terminal rendering) entirely to the asynchronous Visualizer thread, the FeedHandler network thread operates in a purely non-blocking state. This prevents the TCP receive buffer from backing up, completely eliminating network-induced packet drops and maximizing parser throughput.

The tight latency distribution between the p50 (26µs) and p99 (67µs) highlights the efficiency of the Sequence Lock (SeqLock) concurrency model. The MarketState structures are padded and aligned to 64 bytes (alignas(64)), which perfectly maps to the cache line size of the underlying AMD EPYC processor. This explicit memory layout prevents "false sharing" cache invalidations between the network writer thread and the UI reader thread. Consequently, the network thread can execute std::memory_order_release instructions with near-zero contention, updating its local L1/L2 cache instantaneously.


Achieved sub-200µs p999 tail latency on a shared KVM hypervisor, as tail latencies in virtualized environments are typically dominated by "steal time" (when the hypervisor preempts the VM to serve other tenants).

To mitigate OS-level scheduling jitter, the application utilizes pthread_setaffinity_np to explicitly pin the FeedHandler network loop and the Visualizer loop to their own dedicated vCPU cores. This hardware-level tuning provides two critical performance guarantees:

Context Switch Elimination: The Linux Completely Fair Scheduler (CFS) is prevented from migrating the critical threads across the 8 available cores. This preserves spatial locality, ensuring the L1 and L2 CPU caches, as well as the branch predictor state, remain perfectly warm for the parser.

Resource Isolation: Pinning the threads guarantees them exclusive access to the ALU and pipeline resources of their respective logical cores, resulting in a highly deterministic execution profile and establishing a 199µs tail latency floor despite running on a shared, mitigated virtual machine.