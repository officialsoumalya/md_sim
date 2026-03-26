#include "socket.hpp"
#include "../common/protocol.hpp"
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <iostream>
#include <cstring>

namespace mdfh {
namespace client {

MarketDataSocket::MarketDataSocket() : socket_fd_(-1), connected_(false) {}

MarketDataSocket::~MarketDataSocket() {
    disconnect();
}

bool MarketDataSocket::set_non_blocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) return false;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1;
}

bool MarketDataSocket::connect(const std::string& host, uint16_t port, uint32_t timeout_ms) {
    if (connected_) disconnect();

    socket_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (socket_fd_ < 0) return false;

    set_tcp_nodelay(true);
    set_recv_buffer_size(4 * 1024 * 1024); // 4MB receive buffer

    set_non_blocking(socket_fd_);

    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    
    if (inet_pton(AF_INET, host.c_str(), &server_addr.sin_addr) <= 0) {
        return false;
    }

    int res = ::connect(socket_fd_, (struct sockaddr*)&server_addr, sizeof(server_addr));
    
    if (res < 0) {
        if (errno != EINPROGRESS) {
            disconnect();
            return false;
        }

        pollfd pfd{};
        pfd.fd = socket_fd_;
        pfd.events = POLLOUT;

        res = poll(&pfd, 1, timeout_ms);
        if (res <= 0) {
            // Timeout or error
            disconnect();
            return false;
        }

        int error = 0;
        socklen_t len = sizeof(error);
        getsockopt(socket_fd_, SOL_SOCKET, SO_ERROR, &error, &len);
        if (error != 0) {
            disconnect();
            return false;
        }
    }

    connected_ = true;
    return true;
}

ssize_t MarketDataSocket::receive(void* buffer, size_t max_len) {
    if (!connected_) return -1;

    ssize_t bytes_read = recv(socket_fd_, buffer, max_len, 0);
    
    if (bytes_read == 0) {
        disconnect();
        return 0;
    } else if (bytes_read < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0; 
        } else {
            disconnect();
            return -1;
        }
    }
    return bytes_read;
}

bool MarketDataSocket::send_subscription(const std::vector<uint16_t>& symbol_ids) {
    if (!connected_) return false;

    // total size: 1 byte command + 2 bytes count + (count * 2 bytes per symbol)
    size_t payload_size = sizeof(protocol::SubscriptionRequest) + (symbol_ids.size() * sizeof(uint16_t));
    std::vector<uint8_t> buffer(payload_size);

    protocol::SubscriptionRequest* req = reinterpret_cast<protocol::SubscriptionRequest*>(buffer.data());
    req->command = 0xFF;
    req->count = static_cast<uint16_t>(symbol_ids.size());

    uint16_t* ids_ptr = reinterpret_cast<uint16_t*>(buffer.data() + sizeof(protocol::SubscriptionRequest));
    std::memcpy(ids_ptr, symbol_ids.data(), symbol_ids.size() * sizeof(uint16_t));

    ssize_t sent = send(socket_fd_, buffer.data(), payload_size, MSG_NOSIGNAL);
    return sent == static_cast<ssize_t>(payload_size);
}

bool MarketDataSocket::is_connected() const {
    return connected_;
}

void MarketDataSocket::disconnect() {
    if (socket_fd_ != -1) {
        close(socket_fd_);
        socket_fd_ = -1;
    }
    connected_ = false;
}

bool MarketDataSocket::set_tcp_nodelay(bool enable) {
    if (socket_fd_ == -1) return false;
    int flag = enable ? 1 : 0;
    return setsockopt(socket_fd_, IPPROTO_TCP, TCP_NODELAY, &flag, sizeof(flag)) == 0;
}

bool MarketDataSocket::set_recv_buffer_size(size_t bytes) {
    if (socket_fd_ == -1) return false;
    int size = static_cast<int>(bytes);
    return setsockopt(socket_fd_, SOL_SOCKET, SO_RCVBUF, &size, sizeof(size)) == 0;
}

bool MarketDataSocket::set_socket_priority(int priority) {
    if (socket_fd_ == -1) return false;
    return setsockopt(socket_fd_, SOL_SOCKET, SO_PRIORITY, &priority, sizeof(priority)) == 0;
}

}
}