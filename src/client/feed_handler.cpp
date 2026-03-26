#include "feed_handler.hpp"
#include <sys/epoll.h>
#include <unistd.h>
#include <iostream>
#include <thread>
#include <chrono>
#include <pthread.h>
constexpr int MAX_EVENTS = 10;
constexpr size_t RECV_BUFFER_SIZE = 65536; // 64KB read chunks

namespace mdfh {
namespace client {

FeedHandler::FeedHandler(const std::string& host, uint16_t port, std::shared_ptr<cache::LockFreeSymbolCache> cache,
std::shared_ptr<common::LatencyTracker> latency_tracker, std::shared_ptr<FeedStats> stats)
    : host_(host), port_(port), cache_(cache), latency_tracker_(latency_tracker),stats_(stats), running_(false), epoll_fd_(-1) {
    
    parser_ = std::make_unique<BinaryParser>(
        [this](const auto& h, const auto& p) { this->on_trade(h, p); },
        [this](const auto& h, const auto& p) { this->on_quote(h, p); },
        [this](uint32_t e, uint32_t r) { this->on_gap(e, r); }
    );
}

FeedHandler::~FeedHandler() {
    stop();
}

void FeedHandler::start(const std::vector<uint16_t>& symbols_to_subscribe) {
    running_ = true;
    
    epoll_fd_ = epoll_create1(0);
    if (epoll_fd_ == -1) {
        throw std::runtime_error("Failed to create epoll instance for client");
    }

    handle_reconnect(symbols_to_subscribe);
    run_loop();
}

void FeedHandler::stop() {
    running_ = false;
    if (epoll_fd_ != -1) {
        close(epoll_fd_);
        epoll_fd_ = -1;
    }
}

void FeedHandler::handle_reconnect(const std::vector<uint16_t>& symbols_to_subscribe) {
    uint32_t backoff_ms = 100;

    if (socket_.is_connected()) {
        epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, socket_.get_fd(), nullptr);
        socket_.disconnect();
    }

    std::cout << "[FeedHandler] Connecting to " << host_ << ":" << port_ << "...\n";

    // Exponential backoff retry logic
    while (running_ && !socket_.connect(host_, port_)) {
        std::cerr << "[FeedHandler] Connection failed. Retrying in " << backoff_ms << "ms...\n";
        std::this_thread::sleep_for(std::chrono::milliseconds(backoff_ms));
        backoff_ms = std::min(backoff_ms * 2, 5000u); // Max backoff 5 seconds
    }

    if (!running_) return;

    socket_.send_subscription(symbols_to_subscribe);
    std::cout << "[FeedHandler] Connected and subscribed to " << symbols_to_subscribe.size() << " symbols.\n";

    // Add the new socket to epoll (Edge-Triggered)
    epoll_event event{};
    event.events = EPOLLIN | EPOLLRDHUP | EPOLLET;
    event.data.fd = socket_.get_fd();
    epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, socket_.get_fd(), &event);
}

void FeedHandler::run_loop() {

    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(1, &cpuset);
    
    int rc = pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
    if (rc != 0) {
        std::cerr << "[FeedHandler] Warning: Could not set thread affinity.\n";
    }

    epoll_event events[MAX_EVENTS];
    uint8_t read_buffer[RECV_BUFFER_SIZE];

    // Dummy subscription list for reconnection logic
    std::vector<uint16_t> current_subs;
    for(uint16_t i = 0; i < 500; ++i) current_subs.push_back(i);

    while (running_) {
        int n_events = epoll_wait(epoll_fd_, events, MAX_EVENTS, 1000);

        for (int i = 0; i < n_events; ++i) {
            uint32_t ev = events[i].events;

            if (ev & (EPOLLERR | EPOLLHUP | EPOLLRDHUP)) {
                std::cerr << "[FeedHandler] Connection lost. Initiating reconnect sequence...\n";
                handle_reconnect(current_subs);
                break;
            } 
            else if (ev & EPOLLIN) {
                // Edge-triggered: We MUST read until EAGAIN/EWOULDBLOCK
                while (true) {
                    ssize_t bytes_read = socket_.receive(read_buffer, RECV_BUFFER_SIZE);
                    
                    if (bytes_read > 0) {
                        parser_->parse_stream(read_buffer, bytes_read);
                    } else if (bytes_read == 0) {
                        // 0 means EAGAIN (no more data right now)
                        break; 
                    } else {
                        // -1 means actual socket error
                        std::cerr << "[FeedHandler] Socket read error. Reconnecting...\n";
                        handle_reconnect(current_subs);
                        break;
                    }
                }
            }
        }
    }
}
inline uint64_t FeedHandler::get_current_nanos() const {
    auto now = std::chrono::high_resolution_clock::now();
    return std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
}

void FeedHandler::on_trade(const protocol::MessageHeader& header, const protocol::TradePayload& payload) {
    cache_->updateTrade(header.symbol_id, payload.price, payload.quantity, header.timestamp);

    stats_->total_messages_received.fetch_add(1, std::memory_order_relaxed);

    uint64_t t4_nanos = get_current_nanos();
    if (t4_nanos > header.timestamp) {
        latency_tracker_->record(t4_nanos - header.timestamp);
    }
}

void FeedHandler::on_quote(const protocol::MessageHeader& header, const protocol::QuotePayload& payload) {
    cache_->updateBidAsk(header.symbol_id, payload.bid_price, payload.bid_quantity, 
                         payload.ask_price, payload.ask_quantity, header.timestamp);

    stats_->total_messages_received.fetch_add(1, std::memory_order_relaxed);

    uint64_t t4_nanos = get_current_nanos();
    if (t4_nanos > header.timestamp) {
        latency_tracker_->record(t4_nanos - header.timestamp);
    }
}

void FeedHandler::on_gap(uint32_t expected, uint32_t received) {
    // In a real system, we would buffer messages and request retransmission here.
    
    // std::cerr << "Sequence Gap detected! Expected: " << expected << ", Received: " << received << "\n";

    stats_->total_messages_received.fetch_add(1, std::memory_order_relaxed);
    stats_->total_sequence_gaps.fetch_add(1, std::memory_order_relaxed);
}

}
}