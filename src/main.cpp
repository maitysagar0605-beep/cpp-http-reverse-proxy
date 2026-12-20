#include "connection_pool.hpp"
#include "health_checker.hpp"
#include "http_parser.hpp"
#include "load_balancer.hpp"
#include "thread_pool.hpp"

#include <atomic>
#include <csignal>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

std::atomic<bool> g_running{true};
SocketHandle g_listen_sock = INVALID_SOCK;

struct ProxyConfig {
    int listen_port = 8080;
    std::size_t worker_threads = 8;
    int health_interval_seconds = 5;
    BalanceAlgorithm algorithm = BalanceAlgorithm::RoundRobin;
    std::vector<std::pair<std::string, int>> backends;
};

void signal_handler(int) {
    g_running.store(false, std::memory_order_release);
    if (g_listen_sock != INVALID_SOCK) {
        NetUtil::close_socket(g_listen_sock);
        g_listen_sock = INVALID_SOCK;
    }
}

ProxyConfig load_config(const std::string& path) {
    ProxyConfig cfg;
    std::ifstream file(path);
    if (!file.is_open()) {
        std::cerr << "[Config] Could not open " << path << ", using defaults.\n";
        cfg.backends = {{"127.0.0.1", 9001}, {"127.0.0.1", 9002}, {"127.0.0.1", 9003}};
        return cfg;
    }

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);

        if (key == "listen_port") {
            cfg.listen_port = std::stoi(val);
        } else if (key == "worker_threads") {
            cfg.worker_threads = static_cast<std::size_t>(std::stoul(val));
        } else if (key == "health_interval_seconds") {
            cfg.health_interval_seconds = std::stoi(val);
        } else if (key == "algorithm") {
            cfg.algorithm = (val == "least_connections")
                                ? BalanceAlgorithm::LeastConnections
                                : BalanceAlgorithm::RoundRobin;
        } else if (key == "backend") {
            const std::size_t colon = val.find(':');
            if (colon != std::string::npos) {
                std::string host = val.substr(0, colon);
                int port = std::stoi(val.substr(colon + 1));
                cfg.backends.emplace_back(host, port);
            }
        }
    }

    if (cfg.backends.empty()) {
        cfg.backends = {{"127.0.0.1", 9001}, {"127.0.0.1", 9002}, {"127.0.0.1", 9003}};
    }
    return cfg;
}

bool send_all(SocketHandle sock, const std::string& data) {
    std::size_t total_sent = 0;
    while (total_sent < data.size()) {
        int n = send(sock, data.data() + total_sent, static_cast<int>(data.size() - total_sent), 0);
        if (n <= 0) {
            return false;
        }
        total_sent += static_cast<std::size_t>(n);
    }
    return true;
}

std::string read_http_request(SocketHandle client_sock) {
    std::string raw;
    char buf[4096];
    while (true) {
        int n = recv(client_sock, buf, sizeof(buf), 0);
        if (n <= 0) {
            break;
        }
        raw.append(buf, static_cast<std::size_t>(n));
        const std::size_t header_end = raw.find("\r\n\r\n");
        if (header_end != std::string::npos) {
            HttpRequest temp;
            if (HttpParser::parse_request(raw, temp)) {
                const std::size_t content_len = HttpParser::get_content_length(temp);
                if (temp.body.size() >= content_len) {
                    break;
                }
            } else {
                break;
            }
        }
    }
    return raw;
}

void handle_client(SocketHandle client_sock, LoadBalancer& lb, ConnectionPool& pool) {
    std::string raw_req = read_http_request(client_sock);
    if (raw_req.empty()) {
        NetUtil::close_socket(client_sock);
        return;
    }

    HttpRequest req;
    if (!HttpParser::parse_request(raw_req, req)) {
        send_all(client_sock, HttpParser::build_error_response(400, "Bad Request", "Malformed HTTP request\n"));
        NetUtil::close_socket(client_sock);
        return;
    }

    auto backend = lb.select_next();
    if (!backend) {
        send_all(client_sock, HttpParser::build_error_response(503, "Service Unavailable", "No healthy backends available\n"));
        NetUtil::close_socket(client_sock);
        return;
    }

    SocketHandle backend_sock = pool.acquire(backend->host, backend->port);
    if (backend_sock == INVALID_SOCK) {
        backend->healthy.store(false, std::memory_order_release);
        lb.release_node(backend);
        send_all(client_sock, HttpParser::build_error_response(502, "Bad Gateway", "Failed to connect to backend\n"));
        NetUtil::close_socket(client_sock);
        return;
    }

    std::string upstream_req = HttpParser::serialize_request(req, backend->address());
    bool reusable = false;

    if (send_all(backend_sock, upstream_req)) {
        char resp_buf[8192];
        int n = recv(backend_sock, resp_buf, sizeof(resp_buf), 0);
        if (n > 0) {
            std::string resp(resp_buf, static_cast<std::size_t>(n));
            send_all(client_sock, resp);
            reusable = (resp.find("Connection: close") == std::string::npos);
        } else {
            send_all(client_sock, HttpParser::build_error_response(502, "Bad Gateway", "Empty response from backend\n"));
        }
    } else {
        send_all(client_sock, HttpParser::build_error_response(502, "Bad Gateway", "Failed to forward request\n"));
    }

    pool.release(backend->host, backend->port, backend_sock, reusable);
    lb.release_node(backend);
    NetUtil::close_socket(client_sock);
}

} // namespace

int main(int argc, char* argv[]) {
    std::string config_path = (argc > 1) ? argv[1] : "config/proxy.conf";
    ProxyConfig cfg = load_config(config_path);

    if (!NetUtil::init_networking()) {
        return 1;
    }

    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    g_listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (g_listen_sock == INVALID_SOCK) {
        std::cerr << "[Proxy] Failed to create listening socket.\n";
        NetUtil::cleanup_networking();
        return 1;
    }

    int opt = 1;
    setsockopt(g_listen_sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(static_cast<uint16_t>(cfg.listen_port));

    if (bind(g_listen_sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::cerr << "[Proxy] Failed to bind to port " << cfg.listen_port << ".\n";
        NetUtil::close_socket(g_listen_sock);
        NetUtil::cleanup_networking();
        return 1;
    }

    if (listen(g_listen_sock, SOMAXCONN) != 0) {
        std::cerr << "[Proxy] Failed to listen on port " << cfg.listen_port << ".\n";
        NetUtil::close_socket(g_listen_sock);
        NetUtil::cleanup_networking();
        return 1;
    }

    LoadBalancer lb(cfg.backends, cfg.algorithm);
    ConnectionPool pool(8);
    ThreadPool workers(cfg.worker_threads);
    HealthChecker health_checker(lb, cfg.health_interval_seconds);
    health_checker.start();

    std::cout << "[Proxy] Listening on 0.0.0.0:" << cfg.listen_port
              << " | Workers: " << cfg.worker_threads
              << " | Backends: " << cfg.backends.size() << "\n";

    while (g_running.load(std::memory_order_acquire)) {
        sockaddr_in client_addr{};
#ifdef _WIN32
        int client_len = sizeof(client_addr);
#else
        socklen_t client_len = sizeof(client_addr);
#endif
        SocketHandle client_sock = accept(g_listen_sock, reinterpret_cast<sockaddr*>(&client_addr), &client_len);
        if (client_sock == INVALID_SOCK) {
            if (!g_running.load(std::memory_order_acquire)) {
                break;
            }
            continue;
        }

        workers.enqueue([client_sock, &lb, &pool]() {
            handle_client(client_sock, lb, pool);
        });
    }

    health_checker.stop();
    workers.shutdown();
    if (g_listen_sock != INVALID_SOCK) {
        NetUtil::close_socket(g_listen_sock);
    }
    NetUtil::cleanup_networking();
    std::cout << "[Proxy] Clean shutdown complete.\n";
    return 0;
}