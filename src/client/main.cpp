#include "feed_handler.hpp"
#include "visualizer.hpp"
#include "stats.hpp"
#include "../common/cache.hpp"
#include "../common/latency_tracker.hpp"
#include <iostream>
#include <csignal>
#include <vector>
#include <memory>
#include <thread>

// Global pointers for the signal handler to trigger a clean shutdown
mdfh::client::FeedHandler* global_handler = nullptr;
mdfh::client::Visualizer* global_visualizer = nullptr;

void signal_handler(int /*signal*/) {
    if (global_visualizer) {
        global_visualizer->stop();
    }
    if (global_handler) {
        global_handler->stop();
    }
}

int main() {
    // Register Ctrl+C handler
    std::signal(SIGINT, signal_handler);

    try {
        
        auto cache = std::make_shared<mdfh::cache::LockFreeSymbolCache>(500);
        auto tracker = std::make_shared<mdfh::common::LatencyTracker>();
        auto stats = std::make_shared<mdfh::client::FeedStats>();

        mdfh::client::Visualizer visualizer(cache, tracker, stats);
        
        // *Assumes you updated FeedHandler constructor to accept the stats pointer*
        mdfh::client::FeedHandler handler("127.0.0.1", 9876, cache, tracker, stats);

        global_visualizer = &visualizer;
        global_handler = &handler;

        //Subscription List (Subscribe to all 500 symbols for the test scenario)
        std::vector<uint16_t> symbols;
        symbols.reserve(500);
        for (uint16_t i = 0; i < 500; ++i) {
            symbols.push_back(i);
        }

        
        visualizer.start();

        // The feed handler blocks the main thread with its epoll event loop
        handler.start(symbols);

        
        std::cout << "\n[Client] Shutting down cleanly. Exporting latency stats...\n";
        tracker->export_to_csv("latency_histogram.csv");
        std::cout << "[Client] Goodbye.\n";

    } catch (const std::exception& e) {
        std::cerr << "\n[Client Fatal Error] " << e.what() << "\n";
        return 1;
    }

    return 0;
}