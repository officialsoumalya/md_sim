#pragma once

#include "socket.hpp"
#include "parser.hpp"
#include "stats.hpp"
#include "../common/cache.hpp"
#include "../common/latency_tracker.hpp"
#include <string>
#include <memory>
#include <atomic>
#include <vector>

namespace mdfh {
namespace client {

class FeedHandler {
public:
    FeedHandler(const std::string& host, uint16_t port, std::shared_ptr<cache::LockFreeSymbolCache> cache, 
        std::shared_ptr<common::LatencyTracker> latency_tracker, std::shared_ptr<FeedStats> stats);
    ~FeedHandler();

    void start(const std::vector<uint16_t>& symbols_to_subscribe);
    void stop();

private:
    std::string host_;
    uint16_t port_;
    std::shared_ptr<cache::LockFreeSymbolCache> cache_;
    std::shared_ptr<common::LatencyTracker> latency_tracker_;
    std::shared_ptr<FeedStats> stats_;
    
    MarketDataSocket socket_;
    std::unique_ptr<BinaryParser> parser_;
    
    std::atomic<bool> running_;
    int epoll_fd_;

    void run_loop();
    void handle_reconnect(const std::vector<uint16_t>& symbols_to_subscribe);
    inline uint64_t get_current_nanos() const;
    
    // Parser callbacks
    void on_trade(const protocol::MessageHeader& header, const protocol::TradePayload& payload);
    void on_quote(const protocol::MessageHeader& header, const protocol::QuotePayload& payload);
    void on_gap(uint32_t expected, uint32_t received);
};

}
}