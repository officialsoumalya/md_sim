#include "parser.hpp"
#include <cstring>
#include <iostream>

namespace mdfh {
namespace client {

BinaryParser::BinaryParser(TradeCallback on_trade, QuoteCallback on_quote, GapCallback on_gap)
    : on_trade_(std::move(on_trade)), on_quote_(std::move(on_quote)), on_gap_(std::move(on_gap)),
      fragment_length_(0), expected_sequence_(0), 
      messages_parsed_(0), sequence_gaps_(0), checksum_errors_(0) {}

void BinaryParser::parse_stream(const uint8_t* data, size_t length) {
    size_t offset = 0;

    // 1. Handle lingering fragments from the previous recv()
    if (fragment_length_ > 0) {
        // We need at least the header to know the message size
        size_t bytes_to_copy = std::min(length, MAX_MSG_SIZE - fragment_length_);
        std::memcpy(fragment_buffer_ + fragment_length_, data, bytes_to_copy);
        
        size_t available_in_fragment = fragment_length_ + bytes_to_copy;
        size_t consumed = process_single_message(fragment_buffer_, available_in_fragment);

        if (consumed > 0) {
            // Fragment completed and parsed
            offset = consumed - fragment_length_; // How many bytes we consumed from 'data'
            fragment_length_ = 0;
        } else {
            // Still don't have enough data to complete the message
            fragment_length_ += length;
            return;
        }
    }

    // 2. The Hot Path: Process complete messages directly from the network buffer (Zero-Copy)
    while (offset < length) {
        size_t remaining_bytes = length - offset;
        size_t consumed = process_single_message(data + offset, remaining_bytes);

        if (consumed == 0) {
            // Message is incomplete. Copy the remainder into the fragment buffer for the next recv()
            std::memcpy(fragment_buffer_, data + offset, remaining_bytes);
            fragment_length_ = remaining_bytes;
            break;
        }

        offset += consumed;
    }
}

size_t BinaryParser::process_single_message(const uint8_t* message_start, size_t available_bytes) {
    // Need at least the header to determine message type and total length
    if (available_bytes < sizeof(protocol::MessageHeader)) {
        return 0; 
    }

    const protocol::MessageHeader* header = reinterpret_cast<const protocol::MessageHeader*>(message_start);
    size_t total_msg_len = get_expected_length(header->type);

    // If type is unknown, we have a malformed stream.
    if (total_msg_len == 0) {
        // Fallback/recovery: skip a byte and let the loop try to find a valid header
        return 1; 
    }

    // Checking if we have the full payload + checksum
    if (available_bytes < total_msg_len) {
        return 0; 
    }

    // Validate Checksum (last 4 bytes = XOR of all previous bytes) 
    if (!validate_checksum(message_start, total_msg_len)) {
        checksum_errors_++;
        return total_msg_len; // Drop it but advance the pointer
    }

    // Sequence Gap Detection
    if (expected_sequence_ != 0 && header->sequence_number != expected_sequence_) {
        sequence_gaps_++;
        if (on_gap_) {
            on_gap_(expected_sequence_, header->sequence_number);
        }
    }
    expected_sequence_ = header->sequence_number + 1;

    // Dispatch to callbacks
    if (header->type == protocol::MessageType::TRADE && on_trade_) {
        const protocol::TradePayload* payload = reinterpret_cast<const protocol::TradePayload*>(message_start + sizeof(protocol::MessageHeader));
        on_trade_(*header, *payload);
    } 
    else if (header->type == protocol::MessageType::QUOTE && on_quote_) {
        const protocol::QuotePayload* payload = reinterpret_cast<const protocol::QuotePayload*>(message_start + sizeof(protocol::MessageHeader));
        on_quote_(*header, *payload);
    }

    messages_parsed_++;
    return total_msg_len;
}

size_t BinaryParser::get_expected_length(protocol::MessageType type) const {
    const size_t checksum_size = 4;
    switch (type) {
        case protocol::MessageType::TRADE:
            return sizeof(protocol::MessageHeader) + sizeof(protocol::TradePayload) + checksum_size;
        case protocol::MessageType::QUOTE:
            return sizeof(protocol::MessageHeader) + sizeof(protocol::QuotePayload) + checksum_size;
        case protocol::MessageType::HEARTBEAT:
            return sizeof(protocol::MessageHeader) + checksum_size;
        default:
            return 0; // Malformed
    }
}

bool BinaryParser::validate_checksum(const uint8_t* message_start, size_t total_msg_len) {
    uint32_t calculated_checksum = 0;
    size_t data_len = total_msg_len - 4; // Everything except the checksum itself

    // Simple XOR folding
    for (size_t i = 0; i < data_len; ++i) {
        // Shift and XOR to mix bits into the 32-bit checksum
        calculated_checksum ^= (static_cast<uint32_t>(message_start[i]) << ((i % 4) * 8));
    }

    uint32_t provided_checksum;
    std::memcpy(&provided_checksum, message_start + data_len, 4);

    return calculated_checksum == provided_checksum;
}

}
}