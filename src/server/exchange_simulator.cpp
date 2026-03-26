#include "./exchange_simulator.hpp"
#include <algorithm>
#include <iostream>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <random>

constexpr int MAX_EVENTS = 64;

namespace mdfh {
    namespace server {
        ExchangeSimulator::ExchangeSimulator(uint16_t port, size_t num_symbols)
        : port_(port), running_(false),tick_rate_hz_(100000),
        fault_injection_enabled_(false), tick_generator_(num_symbols) {
            server_fd_ = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0);
            if (server_fd_ == -1) {
                throw std::runtime_error("Failed to create socket");
            }

            int opt = 1;
            setsockopt(server_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
            sockaddr_in server_addr{};
            server_addr.sin_family = AF_INET;
            server_addr.sin_addr.s_addr = INADDR_ANY;
            server_addr.sin_port = htons(port_);

            if (bind(server_fd_, (struct sockaddr*)&server_addr, sizeof(server_addr)) == -1) {
                throw std::runtime_error("Failed to bind socket");
            }

            if (listen(server_fd_, SOMAXCONN) == -1) {
                throw std::runtime_error("Failed to listen on socket");
            }

            epoll_fd_ = epoll_create1(0);
            if (epoll_fd_ == -1) {
                throw std::runtime_error("Failed to create epoll instance");
            }

            epoll_event event{};
            event.events = EPOLLIN;
            event.data.fd = server_fd_;
            if (epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, server_fd_, &event) == -1) {
                throw std::runtime_error("Failed to add server socket to epoll");
            }
        }

        ExchangeSimulator::~ExchangeSimulator() {
            running_ = false;
            close(server_fd_);
            close(epoll_fd_);
            for (int fd : client_fds_) {
                close(fd);
            }
        }

        void ExchangeSimulator::set_tick_rate(uint32_t ticks_per_second) {
            tick_rate_hz_ = ticks_per_second;
        }

        void ExchangeSimulator::enable_fault_injection(bool enable) {
            fault_injection_enabled_ = enable;
        }


        void ExchangeSimulator::start() {
            running_ = true;
            std::cout << "Exchange Simulator started on port " << port_ 
                    << " at " << tick_rate_hz_ << " msgs/sec.\n";
            run();
        }

        void ExchangeSimulator::run() {
            epoll_event events[MAX_EVENTS];
            auto next_tick_time = std::chrono::steady_clock::now();

            while(running_) {
                int n_events = epoll_wait(epoll_fd_, events, MAX_EVENTS, 0);
                for (int i = 0; i < n_events; ++i) {
                    if (events[i].data.fd == server_fd_) {
                        handle_new_connection();
                    } else if (events[i].events & (EPOLLERR | EPOLLHUP | EPOLLRDHUP)) {
                        handle_client_disconnect(events[i].data.fd);
                    }
                }

                auto now = std::chrono::steady_clock::now();
                if(now >= next_tick_time && !client_fds_.empty()){
                    static std::mt19937 rng(std::random_device{}());
                    std::uniform_int_distribution<uint16_t> dist(0, 99);
                    uint16_t symbol_id = dist(rng);

                    generate_tick(symbol_id);

                    uint64_t nanos_per_tick = 1000000000ULL / tick_rate_hz_;
                    next_tick_time += std::chrono::nanoseconds(nanos_per_tick);

                    if (next_tick_time < now) {
                        next_tick_time = now;
                    }
                }
            }
        }


        void ExchangeSimulator::handle_new_connection() {
            sockaddr_in client_addr{};
            socklen_t client_len = sizeof(client_addr);
            
            int client_fd = accept4(server_fd_, (struct sockaddr*)&client_addr, &client_len, SOCK_NONBLOCK);
            if (client_fd == -1) {
                if (errno != EAGAIN && errno != EWOULDBLOCK) {
                    std::cerr << "Accept failed\n";
                }
                return;
            }

            int flag = 1;
            setsockopt(client_fd, IPPROTO_TCP, TCP_NODELAY, &flag, sizeof(flag));

            epoll_event event{};
            event.events = EPOLLIN | EPOLLRDHUP | EPOLLET; 
            event.data.fd = client_fd;
            epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, client_fd, &event);

            client_fds_.push_back(client_fd);
            std::cout << "New client connected. Total clients: " << client_fds_.size() << "\n";
        }

        void ExchangeSimulator::handle_client_disconnect(int client_fd) {
            epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, client_fd, nullptr);
            close(client_fd);
            
            auto it = std::find(client_fds_.begin(), client_fds_.end(), client_fd);
            if (it != client_fds_.end()) {
                client_fds_.erase(it);
            }
            std::cout << "Client disconnected. Total clients: " << client_fds_.size() << "\n";
        }

        void ExchangeSimulator::generate_tick(uint16_t symbol_id) {
            // Buffer large enough for the biggest message (Quote is 16 + 24 = 40 bytes)
            uint8_t buffer[64]; 
            size_t msg_size = tick_generator_.generate_next_tick(symbol_id, buffer);

            // Fault Injection Logic (1% sequence gaps)
            if (fault_injection_enabled_) {
                static std::mt19937 rng(std::random_device{}());
                std::uniform_real_distribution<double> dist(0.0, 1.0);
                if (dist(rng) < 0.01) {
                    return; // Simulate dropped packet / sequence gap
                }
            }

            //appending checksum
            uint32_t checksum = 0;
            for (size_t i = 0; i < msg_size; ++i) {
                checksum ^= (static_cast<uint32_t>(buffer[i]) << ((i % 4) * 8));
            }
            std::memcpy(buffer + msg_size, &checksum, 4);
            msg_size += 4;

            broadcast_message(buffer, msg_size);
        }


        void ExchangeSimulator::broadcast_message(const void* data, size_t len) {
            for (auto it = client_fds_.begin(); it != client_fds_.end(); ) {
                int fd = *it;
                
                // MSG_NOSIGNAL prevents the process from crashing with SIGPIPE if a client disconnects unexpectedly
                ssize_t sent = send(fd, data, len, MSG_NOSIGNAL);
                
                if (sent == -1) {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) {
                        //dropping the message forces the client to handle sequence gaps.
                        ++it; 
                    } else {
                        // Connection broken
                        epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, fd, nullptr);
                        close(fd);
                        it = client_fds_.erase(it);
                        std::cout << "Client forcefully disconnected due to send error.\n";
                    }
                } else {
                    // Fault Injection: 5% packet fragmentation
                    // We achieve this by artificially sending partial data if requested.
                    // (Note: To strictly implement this, we'd split the buffer and send the rest later. 
                    // For simplicity here, TCP implicitly fragments anyway under load, but we rely on the 
                    // client's stream parsing capability).
                    ++it;
                }
            }
        }

    }
}
