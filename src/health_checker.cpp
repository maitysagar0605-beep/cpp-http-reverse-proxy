#include "health_checker.hpp"
#include "connection_pool.hpp"

#include <chrono>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/socket.h>
#endif

HealthChecker::HealthChecker(LoadBalancer& load_balancer, int interval_seconds)
    : load_balancer_(load_balancer), interval_seconds_(interval_seconds) {}

HealthChecker::~HealthChecker() {
    stop();
}

void HealthChecker::start() {
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true)) {
        return;
    }
    worker_ = std::thread(&HealthChecker::run_loop, this);
}

void HealthChecker::stop() {
    bool expected = true;
    if (!running_.compare_exchange_strong(expected, false)) {
        return;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void HealthChecker::run_loop() {
    while (running_.load(std::memory_order_acquire)) {
        for (const auto& node : load_balancer_.nodes()) {
            const bool is_up = probe_node(node);
            const bool was_up = node->healthy.exchange(is_up, std::memory_order_release);
            if (was_up != is_up) {
                std::cout << "[HealthChecker] Backend " << node->address()
                          << " transitioned to " << (is_up ? "HEALTHY" : "UNHEALTHY") << "\n";
            }
        }

        std::unique_lock<std::mutex> lock(cv_mutex_);
        cv_.wait_for(lock, std::chrono::seconds(interval_seconds_), [this]() {
            return !running_.load(std::memory_order_acquire);
        });
    }
}

bool HealthChecker::probe_node(const std::shared_ptr<BackendNode>& node) {
    SocketHandle sock = NetUtil::connect_tcp(node->host, node->port);
    if (sock == INVALID_SOCK) {
        return false;
    }

    const std::string probe_req =
        "GET /health HTTP/1.1\r\n"
        "Host: " + node->address() + "\r\n"
        "Connection: close\r\n\r\n";

    int sent = send(sock, probe_req.data(), static_cast<int>(probe_req.size()), 0);
    if (sent <= 0) {
        NetUtil::close_socket(sock);
        return false;
    }

    std::string response;
    char buf[512];
    int recvd = 0;
    while ((recvd = recv(sock, buf, sizeof(buf), 0)) > 0) {
        response.append(buf, static_cast<std::size_t>(recvd));
        if (response.find("\r\n\r\n") != std::string::npos) {
            break;
        }
    }

    NetUtil::close_socket(sock);

    if (response.empty()) {
        return false;
    }

    return response.find("200") != std::string::npos ||
           response.find("204") != std::string::npos;
}