#pragma once

#include "tick_generator.hpp"
#include <vector>
#include <cstdint>
#include <atomic>

namespace mdfh {
namespace server {

class ExchangeSimulator {
public:
    ExchangeSimulator(uint16_t port, size_t num_symbols = 100);
    ~ExchangeSimulator();

    void start();
    void run();
    void set_tick_rate(uint32_t ticks_per_second);
    void enable_fault_injection(bool enable);

private:
    uint16_t port_;
    int server_fd_;
    int epoll_fd_;
    std::atomic<bool> running_;
    
    uint32_t tick_rate_hz_;
    bool fault_injection_enabled_;

    TickGenerator tick_generator_;
    std::vector<int> client_fds_;

    void handle_new_connection();
    void generate_tick(uint16_t symbol_id);
    void broadcast_message(const void* data, size_t len);
    void handle_client_disconnect(int client_fd);
    void process_tick_generation();
};

}
}