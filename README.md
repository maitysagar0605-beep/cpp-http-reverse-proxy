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
```

---

## Configuration

Edit `config/proxy.conf` to adjust ports, worker threads, load balancing strategy, and upstream backend nodes:

```ini
listen_port=8080
worker_threads=8
algorithm=round_robin
health_interval_seconds=5

backend=127.0.0.1:9001
backend=127.0.0.1:9002
backend=127.0.0.1:9003
```

---

## Build & Run

### 1. Build with g++ (Windows MinGW-W64 POSIX UCRT)
```powershell
g++ -std=c++20 -O2 -pthread -Iinclude `
  src/main.cpp src/http_parser.cpp src/connection_pool.cpp `
  src/load_balancer.cpp src/health_checker.cpp `
  -lws2_32 -o proxy.exe
```

### 2. Build with CMake (Windows / Linux)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

### 3. Run Locally & Test Load Balancing
Open three terminals in the project root:

**Terminal 1 — Start the 3 Mock Backends (`9001`, `9002`, `9003`):**
```powershell
python scripts/mock_backends.py
```

**Terminal 2 — Start the Reverse Proxy:**
```powershell
.\proxy.exe config/proxy.conf
```

**Terminal 3 — Test Round-Robin Load Balancing:**
```powershell
1..6 | ForEach-Object { curl.exe -s http://127.0.0.1:8080/hello }
```

Expected output:
```text
Hello from backend :9001 | path=/hello
Hello from backend :9002 | path=/hello
Hello from backend :9003 | path=/hello
Hello from backend :9001 | path=/hello
Hello from backend :9002 | path=/hello
Hello from backend :9003 | path=/hello
```

---

## Benchmarking

Run the included benchmark script (supports `wrk`, `ab`, or `curl`):
```bash
bash scripts/benchmark.sh http://127.0.0.1:8080/hello 500 20
```

---

## Author

**Sagar Maity**  
GitHub: [@maitysagar0605-beep](https://github.com/maitysagar0605-beep)