#include "connection_pool.hpp"

#include <cstring>
#include <iostream>
#include <sstream>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace NetUtil {

bool init_networking() {
#ifdef _WIN32
    WSADATA wsa_data{};
    int result = WSAStartup(MAKEWORD(2, 2), &wsa_data);
    if (result != 0) {
        std::cerr << "[NetUtil] WSAStartup failed with error: " << result << "\n";
        return false;
    }
#endif
    return true;
}

void cleanup_networking() {
#ifdef _WIN32
    WSACleanup();
#endif
}

void close_socket(SocketHandle sock) {
    if (sock == INVALID_SOCK) {
        return;
    }
#ifdef _WIN32
    closesocket(sock);
#else
    close(sock);
#endif
}

bool is_socket_alive(SocketHandle sock) {
    if (sock == INVALID_SOCK) {
        return false;
    }

    fd_set read_fds;
    FD_ZERO(&read_fds);
    FD_SET(sock, &read_fds);

    timeval timeout{};
    timeout.tv_sec = 0;
    timeout.tv_usec = 0;

    int sel = select(static_cast<int>(sock + 1), &read_fds, nullptr, nullptr, &timeout);
    if (sel < 0) {
        return false;
    }
    if (sel == 0) {
        // Nothing readable yet -> socket is still idle and healthy
        return true;
    }

    // Socket is readable: peek 1 byte to check for EOF/reset
    char buf = 0;
    int n = recv(sock, &buf, 1, MSG_PEEK);
    return n > 0;
}

SocketHandle connect_tcp(const std::string& host, int port) {
    struct addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    struct addrinfo* result = nullptr;
    std::string port_str = std::to_string(port);

    int status = getaddrinfo(host.c_str(), port_str.c_str(), &hints, &result);
    if (status != 0 || !result) {
        return INVALID_SOCK;
    }

    SocketHandle sock = INVALID_SOCK;
    for (struct addrinfo* ptr = result; ptr != nullptr; ptr = ptr->ai_next) {
        sock = socket(ptr->ai_family, ptr->ai_socktype, ptr->ai_protocol);
        if (sock == INVALID_SOCK) {
            continue;
        }

        // Apply short send/recv timeouts so stalled backends don't freeze worker threads
#ifdef _WIN32
        DWORD timeout_ms = 5000;
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
#else
        timeval tv{};
        tv.tv_sec = 5;
        tv.tv_usec = 0;
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif

        if (connect(sock, ptr->ai_addr, static_cast<int>(ptr->ai_addrlen)) == 0) {
            break;
        }

        close_socket(sock);
        sock = INVALID_SOCK;
    }

    freeaddrinfo(result);
    return sock;
}

} // namespace NetUtil

ConnectionPool::ConnectionPool(std::size_t max_idle_per_backend)
    : max_idle_per_backend_(max_idle_per_backend) {}

ConnectionPool::~ConnectionPool() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [key, q] : idle_sockets_) {
        while (!q.empty()) {
            NetUtil::close_socket(q.front());
            q.pop();
        }
    }
    idle_sockets_.clear();
}

std::string ConnectionPool::make_key(const std::string& host, int port) {
    return host + ":" + std::to_string(port);
}

SocketHandle ConnectionPool::acquire(const std::string& host, int port) {
    const std::string key = make_key(host, port);

    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = idle_sockets_.find(key);
        if (it != idle_sockets_.end()) {
            auto& q = it->second;
            while (!q.empty()) {
                SocketHandle candidate = q.front();
                q.pop();
                if (NetUtil::is_socket_alive(candidate)) {
                    return candidate;
                }
                NetUtil::close_socket(candidate);
            }
        }
    }

    // No live idle socket available; open a new TCP connection
    return NetUtil::connect_tcp(host, port);
}

void ConnectionPool::release(const std::string& host, int port, SocketHandle sock, bool reusable) {
    if (sock == INVALID_SOCK) {
        return;
    }

    if (!reusable || !NetUtil::is_socket_alive(sock)) {
        NetUtil::close_socket(sock);
        return;
    }

    const std::string key = make_key(host, port);
    std::lock_guard<std::mutex> lock(mutex_);
    auto& q = idle_sockets_[key];
    if (q.size() >= max_idle_per_backend_) {
        NetUtil::close_socket(sock);
        return;
    }

    q.push(sock);
}