#pragma once

#include <cstdint>
#include <type_traits>

namespace mdfh {
    namespace protocol {

        #pragma pack(push, 1)
        enum class MessageType : uint16_t {
            TRADE = 0x01,
            QUOTE = 0x02,
            HEARTBEAT = 0x03
        };

        struct MessageHeader {
            MessageType type;
            uint32_t sequence_number;
            uint64_t timestamp;
            uint16_t symbol_id;
        };

        struct TradePayload {
            double price;
            uint32_t quantity;
        };

        struct QuotePayload {
            double bid_price;
            uint32_t bid_quantity;
            double ask_price;
            uint32_t ask_quantity;
        };

        struct SubscriptionRequest {
            uint8_t command;
            uint16_t count;
        };

        #pragma pack(pop)

        static_assert(sizeof(MessageHeader) == 16, "Header must be exactly 16 bytes");
        static_assert(sizeof(TradePayload) == 12, "Trade payload must be exactly 12 bytes");
        static_assert(sizeof(QuotePayload) == 24, "Quote payload must be exactly 24 bytes");
        static_assert(sizeof(SubscriptionRequest) == 3, "Subscription header must be exactly 3 bytes");
    }
}