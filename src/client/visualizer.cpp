#include "visualizer.hpp"
#include <iostream>
#include <iomanip>
#include <sstream>
#include <algorithm>
#include <pthread.h>

// ANSI Escape Codes
constexpr const char* ESC_CLEAR_SCREEN = "\033[2J";
constexpr const char* ESC_CURSOR_HOME  = "\033[H";
constexpr const char* COLOR_GREEN      = "\033[32m";
constexpr const char* COLOR_RED        = "\033[31m";
constexpr const char* COLOR_RESET      = "\033[0m";

namespace mdfh {
namespace client {

Visualizer::Visualizer(std::shared_ptr<cache::LockFreeSymbolCache> cache,
                       std::shared_ptr<common::LatencyTracker> tracker,
                       std::shared_ptr<FeedStats> stats)
    : cache_(cache), tracker_(tracker), stats_(stats), running_(false), open_prices_(500, 0.0) {}

Visualizer::~Visualizer() {
    stop();
}

void Visualizer::start() {
    start_time_ = std::chrono::steady_clock::now();
    running_ = true;
    
    // Clear the screen once at startup
    std::cout << ESC_CLEAR_SCREEN << std::flush;
    
    render_thread_ = std::thread(&Visualizer::render_loop, this);
}

void Visualizer::stop() {
    running_ = false;
    if (render_thread_.joinable()) {
        render_thread_.join();
    }
}

void Visualizer::render_loop() {

    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(2, &cpuset);
    
    int rc = pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
    if (rc != 0) {
        std::cerr << "[FeedHandler] Warning: Could not set thread affinity.\n";
    }

    uint64_t last_msg_count = 0;
    auto last_time = std::chrono::steady_clock::now();

    while (running_) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500)); // 500ms update rate
        
        // --- Calculate Rates ---
        auto now = std::chrono::steady_clock::now();
        double elapsed_sec = std::chrono::duration<double>(now - last_time).count();
        uint64_t current_msg_count = stats_->total_messages_received.load(std::memory_order_relaxed);
        
        uint64_t msg_rate = static_cast<uint64_t>((current_msg_count - last_msg_count) / elapsed_sec);
        
        last_msg_count = current_msg_count;
        last_time = now;

        // --- Fetch and Sort Symbols ---
        struct SymbolData {
            uint16_t id;
            cache::MarketState state;
        };
        std::vector<SymbolData> active_symbols;
        active_symbols.reserve(500);

        uint64_t total_cache_updates = 0;

        for (uint16_t i = 0; i < 500; ++i) {
            cache::MarketState state;
            if (cache_->getSnapshot(i, state) && state.update_count > 0) {
                active_symbols.push_back({i, state});
                total_cache_updates += state.update_count;
                
                // Record open price if it's the first time we see it traded
                if (open_prices_[i] == 0.0 && state.last_traded_price > 0) {
                    open_prices_[i] = state.last_traded_price;
                }
            }
        }

        // Sort to find top 20 by update frequency
        std::sort(active_symbols.begin(), active_symbols.end(), 
                  [](const SymbolData& a, const SymbolData& b) {
                      return a.state.update_count > b.state.update_count;
                  });

        // --- Render UI to string stream (prevents tearing on standard output) ---
        std::ostringstream oss;
        oss << ESC_CURSOR_HOME; // Move cursor to top-left

        auto uptime_sec = std::chrono::duration_cast<std::chrono::seconds>(now - start_time_).count();

        oss << "=== NSE Market Data Feed Handler ===\n";
        oss << "Connected to: localhost:9876\n";
        oss << "Uptime: " << format_time(uptime_sec) 
            << " | Messages: " << format_number(current_msg_count) 
            << " | Rate: " << format_number(msg_rate) << " msg/s\n\n";

        oss << std::left 
            << std::setw(10) << "Symbol" 
            << std::setw(10) << "Bid" 
            << std::setw(10) << "Ask" 
            << std::setw(10) << "LTP" 
            << std::setw(12) << "Volume" 
            << std::setw(10) << "Chg%" 
            << "Updates\n";
        oss << std::string(75, '-') << "\n";

        // Print Top 20
        size_t display_count = std::min(static_cast<size_t>(20), active_symbols.size());
        for (size_t i = 0; i < display_count; ++i) {
            const auto& item = active_symbols[i];
            const auto& state = item.state;
            
            // Calculate % Change
            double pct_change = 0.0;
            if (open_prices_[item.id] > 0) {
                pct_change = ((state.last_traded_price - open_prices_[item.id]) / open_prices_[item.id]) * 100.0;
            }

            // Generate synthetic symbol names
            std::string sym_name = "SYM_" + std::to_string(item.id);

            oss << std::left << std::setw(10) << sym_name
                << std::fixed << std::setprecision(2)
                << std::setw(10) << state.best_bid
                << std::setw(10) << state.best_ask
                << std::setw(10) << state.last_traded_price
                << std::setw(12) << format_number(state.last_traded_quantity);
                
            // Color code the change percentage
            if (pct_change > 0) oss << COLOR_GREEN << "+" << std::setw(8) << pct_change << "%" << COLOR_RESET;
            else if (pct_change < 0) oss << COLOR_RED << std::setw(9) << pct_change << "%" << COLOR_RESET;
            else oss << std::setw(9) << "0.00%";
            
            oss << " " << format_number(state.update_count) << "\n";
        }

        // --- Bottom Statistics ---
        auto lat_stats = tracker_->get_stats();
        
        oss << "\nStatistics:\n";
        oss << "Parser Throughput:  " << format_number(msg_rate) << " msg/s\n";
        oss << "End-to-End Latency: p50=" << lat_stats.p50 << "ns p99=" << lat_stats.p99 
            << "ns p999=" << lat_stats.p999 << "ns\n";
        oss << "Sequence Gaps:      " << stats_->total_sequence_gaps.load(std::memory_order_relaxed) << "\n";
        oss << "Cache Updates:      " << format_number(total_cache_updates) << "\n";
        oss << "Press Ctrl+C to quit\n";

        // dump the entire buffer to cout at once
        std::cout << oss.str() << std::flush;
    }
}

std::string Visualizer::format_time(uint64_t total_seconds) const {
    uint64_t h = total_seconds / 3600;
    uint64_t m = (total_seconds % 3600) / 60;
    uint64_t s = total_seconds % 60;
    
    char buf[16];
    snprintf(buf, sizeof(buf), "%02lu:%02lu:%02lu", h, m, s);
    return std::string(buf);
}

std::string Visualizer::format_number(uint64_t num) const {
    std::string s = std::to_string(num);
    int insert_pos = s.length() - 3;
    while (insert_pos > 0) {
        s.insert(insert_pos, ",");
        insert_pos -= 3;
    }
    return s;
}

}
}