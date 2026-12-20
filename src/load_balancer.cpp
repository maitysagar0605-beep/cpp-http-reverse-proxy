#include "load_balancer.hpp"

#include <limits>
#include <utility>

LoadBalancer::LoadBalancer(std::vector<std::pair<std::string, int>> endpoints,
                           BalanceAlgorithm algorithm)
    : algorithm_(algorithm) {
    nodes_.reserve(endpoints.size());
    for (auto& [host, port] : endpoints) {
        nodes_.push_back(std::make_shared<BackendNode>(std::move(host), port));
    }
}

std::shared_ptr<BackendNode> LoadBalancer::select_next() {
    const std::size_t n = nodes_.size();
    if (n == 0) {
        return nullptr;
    }

    if (algorithm_ == BalanceAlgorithm::RoundRobin) {
        const std::size_t start = rr_index_.fetch_add(1, std::memory_order_relaxed);
        for (std::size_t i = 0; i < n; ++i) {
            auto& node = nodes_[(start + i) % n];
            if (node->healthy.load(std::memory_order_acquire)) {
                node->active_connections.fetch_add(1, std::memory_order_relaxed);
                return node;
            }
        }
        return nullptr;
    }

    // LeastConnections algorithm
    std::shared_ptr<BackendNode> best = nullptr;
    int min_conns = std::numeric_limits<int>::max();

    for (const auto& node : nodes_) {
        if (!node->healthy.load(std::memory_order_acquire)) {
            continue;
        }
        const int active = node->active_connections.load(std::memory_order_relaxed);
        if (active < min_conns) {
            min_conns = active;
            best = node;
        }
    }

    if (best) {
        best->active_connections.fetch_add(1, std::memory_order_relaxed);
    }
    return best;
}

void LoadBalancer::release_node(const std::shared_ptr<BackendNode>& node) {
    if (!node) {
        return;
    }
    const int prev = node->active_connections.fetch_sub(1, std::memory_order_relaxed);
    if (prev <= 0) {
        node->active_connections.store(0, std::memory_order_relaxed);
    }
}

const std::vector<std::shared_ptr<BackendNode>>& LoadBalancer::nodes() const {
    return nodes_;
}

BalanceAlgorithm LoadBalancer::algorithm() const {
    return algorithm_;
}