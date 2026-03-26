#include "cache.hpp"

#if defined(__x86_64__) || defined(_M_X64)
    #include <immintrin.h>
    #define CPU_PAUSE() _mm_pause()
#else
    #define CPU_PAUSE()
#endif

namespace mdfh {
namespace cache {

LockFreeSymbolCache::LockFreeSymbolCache(size_t max_symbols) 
    : entries_(std::make_unique<CacheEntry[]>(max_symbols)), max_symbols_(max_symbols) {}

void LockFreeSymbolCache::updateBidAsk(uint16_t symbol_id, double bid, uint32_t bid_qty, 
                                       double ask, uint32_t ask_qty, uint64_t timestamp) {
    if (symbol_id >= max_symbols_) return;
    
    auto& entry = entries_[symbol_id];
    
    // Mark as writing (Odd sequence)
    uint64_t seq = entry.sequence.load(std::memory_order_relaxed);
    entry.sequence.store(seq + 1, std::memory_order_release);

    // writing
    entry.state.best_bid = bid;
    entry.state.bid_quantity = bid_qty;
    entry.state.best_ask = ask;
    entry.state.ask_quantity = ask_qty;
    entry.state.last_update_time = timestamp;
    entry.state.update_count++;

    // Writing done (Even sequence)
    entry.sequence.store(seq + 2, std::memory_order_release);
}

void LockFreeSymbolCache::updateTrade(uint16_t symbol_id, double price, uint32_t qty, uint64_t timestamp) {
    if (symbol_id >= max_symbols_) return;
    
    auto& entry = entries_[symbol_id];
    
    uint64_t seq = entry.sequence.load(std::memory_order_relaxed);
    entry.sequence.store(seq + 1, std::memory_order_release);

    entry.state.last_traded_price = price;
    entry.state.last_traded_quantity = qty;
    entry.state.last_update_time = timestamp;
    entry.state.update_count++;

    entry.sequence.store(seq + 2, std::memory_order_release);
}

bool LockFreeSymbolCache::getSnapshot(uint16_t symbol_id, MarketState& snapshot) const {
    if (symbol_id >= max_symbols_) return false;
    
    const auto& entry = entries_[symbol_id];
    uint64_t seq1, seq2;

    do {
        // Read sequence before data
        seq1 = entry.sequence.load(std::memory_order_acquire);
        
        // If odd, a writer is currently modifying the data. 
        // So we will spin until writer finishes.
        if (seq1 & 1) {
            CPU_PAUSE();
            continue;
        }

        // Copying
        snapshot = entry.state;

        // Read sequence after copying data
        seq2 = entry.sequence.load(std::memory_order_acquire);
        
    // If sequences don't match, a writer interleaved the read.So Try again.
    } while (seq1 != seq2);

    return true;
}

}
}