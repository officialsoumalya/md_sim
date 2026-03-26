#pragma once

#include "../common/protocol.hpp"
#include <vector>
#include <random>
#include <chrono>
#include <cmath>

namespace mdfh {
    namespace server {
        struct SymbolContext {
            uint16_t symbol_id;
            double current_price;
            double drift;
            double volatility;
        };

        class TickGenerator {
            public:
            TickGenerator(size_t num_symbols = 100): sequence_number_(0) {
                initialize_symbols(num_symbols);
            }

            size_t generate_next_tick(uint16_t symbol_id, uint8_t* buffer) {
                SymbolContext& sym = symbols_[symbol_id];

                // can be changed, for high freq simulations we asumme it to be 0.001;
                double dt = 0.001;

                double dW = generate_normal() * std::sqrt(dt);

                double dS = (sym.drift * sym.current_price * dt) + 
                            (sym.volatility*sym.current_price*dW);
                sym.current_price += dS;

                // Ensure price doesn't drop to 0 or negative
                if (sym.current_price < 0.01) sym.current_price = 0.01;

                // Message Type (70% Quote, 30% Trade)
                std::uniform_real_distribution<double> dist(0.0, 1.0);
                bool is_quote = dist(rng_) < 0.70;

                protocol::MessageHeader* header = reinterpret_cast<protocol::MessageHeader*>(buffer);
                header->sequence_number = ++sequence_number_;
                header->timestamp = get_current_nanos();
                header->symbol_id = symbol_id;

                if(is_quote) {
                    header->type = protocol::MessageType::QUOTE;
                    protocol::QuotePayload* payload = reinterpret_cast<protocol::QuotePayload*>(buffer + sizeof(protocol::MessageHeader));

                    //bid-ask spread (0.05% - 0.2% of price
                    std::uniform_real_distribution<double> spread_dist(0.0005, 0.002);
                    double spread = sym.current_price * spread_dist(rng_);

                    payload->bid_price = sym.current_price - (spread / 2.0);
                    payload->ask_price = sym.current_price + (spread / 2.0);

                    std::uniform_int_distribution<uint32_t> qty_dist(10, 1000);
                    payload->bid_quantity = qty_dist(rng_) * 10; 
                    payload->ask_quantity = qty_dist(rng_) * 10;

                    return sizeof(protocol::MessageHeader) + sizeof(protocol::QuotePayload);

                } else {
                    header->type = protocol::MessageType::TRADE;
                    protocol::TradePayload* payload = reinterpret_cast<protocol::TradePayload*>(buffer + sizeof(protocol::MessageHeader));
            
                    payload->price = sym.current_price;
                    std::uniform_int_distribution<uint32_t> qty_dist(1, 500);
                    payload->quantity = qty_dist(rng_);

                    return sizeof(protocol::MessageHeader) + sizeof(protocol::TradePayload);
                }
            }
            private:
            std::vector<SymbolContext> symbols_;
            uint32_t sequence_number_;
            std::mt19937 rng_{std::random_device{}()};

            void initialize_symbols(size_t num_symbols) {
                symbols_.resize(num_symbols);
                std::uniform_real_distribution<double> price_dist(100.0, 5000.0);
                std::uniform_real_distribution<double> vol_dist(0.01, 0.06);
                std::uniform_real_distribution<double> drift_dist(-0.05, 0.05);

                for (size_t i = 0; i < num_symbols; ++i) {
                    symbols_[i].symbol_id = static_cast<uint16_t>(i);
                    symbols_[i].current_price = price_dist(rng_);
                    symbols_[i].volatility = vol_dist(rng_);
                    symbols_[i].drift = drift_dist(rng_);
                }
            }

            // Custom Box-Muller transform implementation for normal distribution 
            double generate_normal() {
                std::uniform_real_distribution<double> dist(0.0, 1.0);
                double u1 = dist(rng_);
                double u2 = dist(rng_);
                // tiny epsilon added to u1 to prevent log(0)
                u1 = std::max(u1, 1e-10); 
                return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * M_PI * u2);
            }

            uint64_t get_current_nanos() {
                auto now = std::chrono::high_resolution_clock::now();
                return std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
            }
        };
    }
}