#include "exchange_simulator.hpp"
#include <iostream>
#include <csignal>

mdfh::server::ExchangeSimulator* global_server = nullptr;

void signal_handler(int signal) {
    if (global_server) {
        std::cout << "\nShutting down server...\n";
        global_server->~ExchangeSimulator();
        exit(0);
    }
}

int main() {
    std::signal(SIGINT, signal_handler);

    try {
        // Initialize simulator on port 9876 with 100 symbols
        mdfh::server::ExchangeSimulator server(9876, 100);
        
        server.set_tick_rate(100000);       // 100K messages per second
        server.enable_fault_injection(true); // Enable 5% fragmentation & 1% gaps
        
        global_server = &server;
        server.start();

    } catch (const std::exception& e) {
        std::cerr << "Server Error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}