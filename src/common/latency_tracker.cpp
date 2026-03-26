#include "latency_tracker.hpp"
#include <algorithm>
#include <numeric>
#include <fstream>
#include <iostream>

namespace mdfh {
namespace common {

LatencyTracker::LatencyTracker(size_t capacity) 
    : ring_buffer_(capacity, 0), write_index_(0), capacity_(capacity) {}

void LatencyTracker::record(uint64_t latency_ns) {
    size_t current_idx = write_index_.fetch_add(1, std::memory_order_relaxed);
    
    // Write to the ring buffer. Note: In a massive multi-writer scenario, 
    // there's a microscopic race condition where an older thread gets suspended 
    // and overwrites a newer value, but for stats approximation, 
    // we consider this is acceptable.
    ring_buffer_[current_idx % capacity_] = latency_ns;
}

LatencyStats LatencyTracker::get_stats() const {
    LatencyStats stats = {0, 0, 0, 0, 0, 0, 0, 0};
    
    size_t total_written = write_index_.load(std::memory_order_acquire);
    if (total_written == 0) return stats;

    stats.sample_count = std::min(total_written, capacity_);
    
    // Build approximate histogram on the fly
    std::vector<uint64_t> histogram(NUM_BUCKETS + 1, 0);
    uint64_t sum = 0;
    stats.min = UINT64_MAX;

    // We iterate up to sample_count to avoid reading uninitialized zeros
    for (size_t i = 0; i < stats.sample_count; ++i) {
        uint64_t val = ring_buffer_[i];
        
        sum += val;
        if (val < stats.min) stats.min = val;
        if (val > stats.max) stats.max = val;

        size_t bucket = val / BUCKET_SIZE_NS;
        if (bucket >= NUM_BUCKETS) {
            histogram[NUM_BUCKETS]++; // Overflow bucket
        } else {
            histogram[bucket]++;
        }
    }

    stats.mean = sum / stats.sample_count;

    // Calculate percentiles from the histogram (O(K) time instead of O(N log N))
    auto calculate_percentile = [&](double percentile) -> uint64_t {
        uint64_t target = static_cast<uint64_t>(percentile * stats.sample_count);
        uint64_t cumulative = 0;
        
        for (size_t i = 0; i <= NUM_BUCKETS; ++i) {
            cumulative += histogram[i];
            if (cumulative >= target) {
                // If it's in the overflow bucket, we just return max
                if (i == NUM_BUCKETS) return stats.max;
                // Otherwise, return the upper bound of the bucket
                return (i + 1) * BUCKET_SIZE_NS;
            }
        }
        return stats.max;
    };

    stats.p50 = calculate_percentile(0.50);
    stats.p95 = calculate_percentile(0.95);
    stats.p99 = calculate_percentile(0.99);
    stats.p999 = calculate_percentile(0.999);

    return stats;
}

void LatencyTracker::export_to_csv(const std::string& filename) const {
    std::ofstream file(filename);
    if (!file.is_open()) {
        std::cerr << "Failed to open " << filename << " for exporting latency stats.\n";
        return;
    }

    file << "Latency_ns\n";
    size_t total_written = write_index_.load(std::memory_order_acquire);
    size_t limit = std::min(total_written, capacity_);
    
    for (size_t i = 0; i < limit; ++i) {
        file << ring_buffer_[i] << "\n";
    }
    
    file.close();
}

}
}