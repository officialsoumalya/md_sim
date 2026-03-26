#pragma once
#include <atomic>
#include <cstdint>

namespace mdfh {
namespace client {

struct FeedStats {
    std::atomic<uint64_t> total_messages_received{0};
    std::atomic<uint64_t> total_sequence_gaps{0};
    std::atomic<uint64_t> total_checksum_errors{0};
};

}
}