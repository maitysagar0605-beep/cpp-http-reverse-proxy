#pragma once

#include "load_balancer.hpp"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

class HealthChecker {
public:
    HealthChecker(LoadBalancer& load_balancer, int interval_seconds = 5);
    ~HealthChecker();

    HealthChecker(const HealthChecker&) = delete;
    HealthChecker& operator=(const HealthChecker&) = delete;

    void start();
    void stop();

private:
    void run_loop();
    bool probe_node(const std::shared_ptr<BackendNode>& node);

    LoadBalancer& load_balancer_;
    int interval_seconds_;
    std::atomic<bool> running_{false};
    std::mutex cv_mutex_;
    std::condition_variable cv_;
    std::thread worker_;
};