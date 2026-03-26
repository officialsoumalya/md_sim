#pragma once

#include "../common/cache.hpp"
#include "../common/latency_tracker.hpp"
#include "stats.hpp"
#include <memory>
#include <thread>
#include <atomic>
#include <vector>
#include <chrono>

namespace mdfh {
namespace client {

class Visualizer {
public:
    Visualizer(std::shared_ptr<cache::LockFreeSymbolCache> cache,
               std::shared_ptr<common::LatencyTracker> tracker,
               std::shared_ptr<FeedStats> stats);
    ~Visualizer();

    void start();
    void stop();

private:
    std::shared_ptr<cache::LockFreeSymbolCache> cache_;
    std::shared_ptr<common::LatencyTracker> tracker_;
    std::shared_ptr<FeedStats> stats_;
    
    std::atomic<bool> running_;
    std::thread render_thread_;
    std::chrono::steady_clock::time_point start_time_;

    // To calculate %Chg, we need to remember the "Open" price (first seen price)
    std::vector<double> open_prices_;

    void render_loop();
    void print_dashboard();
    
    std::string format_time(uint64_t seconds) const;
    std::string format_number(uint64_t num) const;
};

}
}