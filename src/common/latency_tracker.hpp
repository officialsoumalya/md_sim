#pragma once

#include <cstdint>
#include <vector>
#include <atomic>
#include <string>

namespace mdfh {
namespace common {

struct LatencyStats {
    uint64_t min;
    uint64_t max;
    uint64_t mean;
    uint64_t p50;
    uint64_t p95;
    uint64_t p99;
    uint64_t p999;
    uint64_t sample_count;
};

class LatencyTracker {
public:
    // Initialize with 1 million samples capacity 
    LatencyTracker(size_t capacity = 1000000);
    void record(uint64_t latency_ns);
    LatencyStats get_stats() const;
    void export_to_csv(const std::string& filename) const;

private:
    std::vector<uint64_t> ring_buffer_;
    std::atomic<size_t> write_index_;
    size_t capacity_;
    
    // Histogram parameters for approximation
    // We'll use 1 microsecond (1000 ns) buckets up to 1 millisecond.
    // Anything above 1ms goes into the final overflow bucket.
    static constexpr uint64_t BUCKET_SIZE_NS = 1000; 
    static constexpr size_t NUM_BUCKETS = 1000; 
};

}
}