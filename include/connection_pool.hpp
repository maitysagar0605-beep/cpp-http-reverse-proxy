#pragma once

#include <cstddef>
#include <mutex>
#include <queue>
#include <string>
#include <unordered_map>

#ifdef _WIN32
    #ifndef _WIN32_WINNT
        #define _WIN32_WINNT 0x0601
    #endif
    #include <winsock2.h>
    #include <ws2tcpip.h>
    using SocketHandle = SOCKET;
    constexpr SocketHandle INVALID_SOCK = INVALID_SOCKET;
#else
    #include <arpa/inet.h>
    #include <netinet/in.h>
    #include <sys/socket.h>
    #include <unistd.h>
    using SocketHandle = int;
    constexpr SocketHandle INVALID_SOCK = -1;
#endif

namespace NetUtil {
    bool init_networking();
    void cleanup_networking();
    void close_socket(SocketHandle sock);
    bool is_socket_alive(SocketHandle sock);
    SocketHandle connect_tcp(const std::string& host, int port);
}

class ConnectionPool {
public:
    explicit ConnectionPool(std::size_t max_idle_per_backend = 8);
    ~ConnectionPool();

    ConnectionPool(const ConnectionPool&) = delete;
    ConnectionPool& operator=(const ConnectionPool&) = delete;

    // Acquires a live keep-alive socket or opens a fresh TCP connection.
    SocketHandle acquire(const std::string& host, int port);

    // Returns a healthy keep-alive socket back to the pool, or closes it if the pool is full.
    void release(const std::string& host, int port, SocketHandle sock, bool reusable);

private:
    static std::string make_key(const std::string& host, int port);

    std::size_t max_idle_per_backend_;
    std::mutex mutex_;
    std::unordered_map<std::string, std::queue<SocketHandle>> idle_sockets_;
};