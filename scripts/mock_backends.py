import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORTS = [9001, 9002, 9003]


def make_handler(port: int):
    class BackendHandler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path == "/health":
                body = b"OK\n"
                self.send_response(200)
                self.send_header("Content-Type", "text/plain")
                self.send_header("Content-Length", str(len(body)))
                self.send_header("Connection", "close")
                self.end_headers()
                self.wfile.write(body)
                return

            body = f"Hello from backend :{port} | path={self.path}\n".encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Connection", "keep-alive")
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format, *args):
            # Keep terminal output clean during benchmarks
            pass

    return BackendHandler


def run_server(port: int):
    server = ThreadingHTTPServer(("127.0.0.1", port), make_handler(port))
    print(f"[MockBackend] Listening on http://127.0.0.1:{port}")
    server.serve_forever()


if __name__ == "__main__":
    threads = []
    for p in PORTS:
        t = threading.Thread(target=run_server, args=(p,), daemon=True)
        t.start()
        threads.append(t)

    try:
        for t in threads:
            t.join()
    except KeyboardInterrupt:
        print("\n[MockBackend] Shutting down.")