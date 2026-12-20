# C++20 HTTP/1.1 Reverse Proxy & Load Balancer

A high-performance, multi-threaded **HTTP/1.1 Reverse Proxy and Load Balancer** built from scratch in **C++20** using cross-platform sockets (**Winsock2** on Windows / **POSIX** on Linux). Designed to demonstrate core computer networking, concurrency, and systems programming concepts including thread pooling, persistent upstream connection pooling, active health checks, and configurable load balancing algorithms.

---

## Features

- **Multi-Threaded Worker Pool:** Fixed-size `ThreadPool` (`include/thread_pool.hpp`) that handles concurrent incoming client connections without spawning a thread per request.
- **Load Balancing Algorithms:**
  - **Round Robin (`round_robin`):** Evenly distributes requests across healthy backend nodes using atomic index increments.
  - **Least Connections (`least_connections`):** Routes incoming traffic to the healthy upstream server with the fewest active connections.
- **Persistent Connection Pooling:** `ConnectionPool` reuses idle `keep-alive` TCP sockets to upstream backends, checks socket liveness via `select()` + `MSG_PEEK`, and enforces per-backend idle limits.
- **Active Background Health Checks:** `HealthChecker` periodically probes each backend (`GET /health`), detects state transitions (`HEALTHY` / `UNHEALTHY`), and automatically removes failing nodes from rotation.
- **HTTP/1.1 Request Parser & Serializer:** Parses request lines, headers, and bodies; rewrites `Host` and `Connection: keep-alive` headers for upstream forwarding; and generates clean error responses (`400`, `502`, `503`).
- **Cross-Platform Build:** Works natively on **Windows (Winsock2 + MinGW-W64 POSIX UCRT / MSVC)** and **Linux/macOS (POSIX sockets)**.

---

## Project Structure

```text
cpp-http-reverse-proxy/
├── CMakeLists.txt
├── README.md
├── config/
│   └── proxy.conf            # Proxy & upstream backend configuration
├── include/
│   ├── connection_pool.hpp   # Cross-platform socket helpers & keep-alive pool
│   ├── health_checker.hpp    # Background HTTP /health probe thread
│   ├── http_parser.hpp       # HTTP/1.1 request parser & serializer
│   ├── load_balancer.hpp     # Round Robin & Least Connections balancer
│   └── thread_pool.hpp       # Worker thread pool
├── scripts/
│   ├── benchmark.sh          # Load testing script (wrk / ab / curl fallback)
│   └── mock_backends.py      # Multi-threaded Python mock servers (9001-9003)
└── src/
    ├── connection_pool.cpp
    ├── health_checker.cpp
    ├── http_parser.cpp
    ├── load_balancer.cpp
    └── main.cpp