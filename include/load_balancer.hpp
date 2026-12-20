#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

enum class BalanceAlgorithm {
    RoundRobin,
    LeastConnections
};

struct BackendNode {
    std::string host;
    int port;
    std::atomic<bool> healthy{true};
    std::atomic<int> active_connections{0};

    BackendNode(std::string h, int p)
        : host(std::move(h)), port(p) {}

    std::string address() const {
        return host + ":" + std::to_string(port);
    }
};

class LoadBalancer {
public:
    LoadBalancer(std::vector<std::pair<std::string, int>> endpoints,
                 BalanceAlgorithm algorithm = BalanceAlgorithm::RoundRobin);

    // Selects the next healthy backend node; returns nullptr if all nodes are unhealthy.
    std::shared_ptr<BackendNode> select_next();

    // Decrements active connection counter when a proxied request finishes.
    void release_node(const std::shared_ptr<BackendNode>& node);

    const std::vector<std::shared_ptr<BackendNode>>& nodes() const;
    BalanceAlgorithm algorithm() const;

private:
    std::vector<std::shared_ptr<BackendNode>> nodes_;
    BalanceAlgorithm algorithm_;
    std::atomic<std::size_t> rr_index_{0};
};