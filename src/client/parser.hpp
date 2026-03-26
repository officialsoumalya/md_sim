#pragma once

#include "../common/protocol.hpp"
#include <cstdint>
#include <cstddef>
#include <functional>

namespace mdfh {
namespace client {

class BinaryParser {
public:
    // Callbacks for the Feed Handler to update the Cache
    using TradeCallback = std::function<void(const protocol::MessageHeader&, const protocol::TradePayload&)>;
    using QuoteCallback = std::function<void(const protocol::MessageHeader&, const protocol::QuotePayload&)>;
    using GapCallback = std::function<void(uint32_t expected, uint32_t received)>;

    BinaryParser(TradeCallback on_trade, QuoteCallback on_quote, GapCallback on_gap);

    // Process a chunk of bytes directly from the socket recv() buffer
    void parse_stream(const uint8_t* data, size_t length);

    // Statistics
    uint64_t get_messages_parsed() const { return messages_parsed_; }
    uint64_t get_sequence_gaps() const { return sequence_gaps_; }
    uint64_t get_checksum_errors() const { return checksum_errors_; }

private:
    TradeCallback on_trade_;
    QuoteCallback on_quote_;
    GapCallback on_gap_;

    // Staging buffer for fragmented messages (max message size is Quote: 16 + 24 + 4 = 44 bytes)
    static constexpr size_t MAX_MSG_SIZE = 64; 
    uint8_t fragment_buffer_[MAX_MSG_SIZE];
    size_t fragment_length_;

    uint32_t expected_sequence_;
    
    uint64_t messages_parsed_;
    uint64_t sequence_gaps_;
    uint64_t checksum_errors_;

    // Core parsing logic
    size_t process_single_message(const uint8_t* message_start, size_t available_bytes);
    
    // Validation
    bool validate_checksum(const uint8_t* message_start, size_t total_msg_len);
    size_t get_expected_length(protocol::MessageType type) const;
};

}
}