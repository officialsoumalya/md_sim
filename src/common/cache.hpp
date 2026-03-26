#pragma once

#include <cstdint>
#include <atomic>
#include <vector>
#include <memory>

namespace mdfh {
    namespace cache {
        struct alignas(64) MarketState {
            double best_bid = 0.0;
            double best_ask = 0.0;
            uint32_t bid_quantity = 0;
            uint32_t ask_quantity = 0;
            double last_traded_price = 0.0;
            double last_traded_quantity = 0.0;
            double last_update_time = 0.0;
            uint64_t update_count = 0;
        };


        class LockFreeSymbolCache {
            public:
                LockFreeSymbolCache(size_t max_symbols = 500);

                void updateBidAsk(uint16_t symbol_id, double bid, uint32_t bid_qty, 
                                double ask, uint32_t ask_qty, uint64_t timestamp);
                void updateTrade(uint16_t symbol_id, double price, uint32_t qty, uint64_t timestamp);
                
                // Returns a consistent snapshot for visualization
                bool getSnapshot(uint16_t symbol_id, MarketState& snapshot) const;

            private:
                // Align to 64 bytes to prevent false sharing between network and UI threads
                struct alignas(64) CacheEntry {
                    std::atomic<uint64_t> sequence{0};
                    MarketState state{};
                };

                std::unique_ptr<CacheEntry[]> entries_;
                size_t max_symbols_;
        };
    }
}