#include "http_parser.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace {

std::string trim(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    std::size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

} // namespace

bool HttpParser::parse_request(const std::string& raw, HttpRequest& out) {
    const std::size_t header_end = raw.find("\r\n\r\n");
    if (header_end == std::string::npos) {
        return false;
    }

    const std::string header_block = raw.substr(0, header_end);
    out.body = raw.substr(header_end + 4);
    out.headers.clear();

    std::istringstream stream(header_block);
    std::string line;

    // Request line: METHOD PATH HTTP/1.1
    if (!std::getline(stream, line)) {
        return false;
    }
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }

    std::istringstream req_line(line);
    if (!(req_line >> out.method >> out.path >> out.version)) {
        return false;
    }

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos) {
            continue;
        }
        std::string key = to_lower(trim(line.substr(0, colon)));
        std::string val = trim(line.substr(colon + 1));
        out.headers[key] = val;
    }

    return true;
}

std::string HttpParser::serialize_request(const HttpRequest& req, const std::string& upstream_host) {
    std::ostringstream oss;
    oss << req.method << " " << req.path << " " << req.version << "\r\n";

    bool has_host = false;
    for (const auto& [k, v] : req.headers) {
        if (k == "host") {
            oss << "Host: " << upstream_host << "\r\n";
            has_host = true;
        } else if (k == "connection") {
            // Keep-alive toward backend pool
            oss << "Connection: keep-alive\r\n";
        } else {
            oss << k << ": " << v << "\r\n";
        }
    }

    if (!has_host) {
        oss << "Host: " << upstream_host << "\r\n";
    }
    if (req.headers.find("connection") == req.headers.end()) {
        oss << "Connection: keep-alive\r\n";
    }

    oss << "\r\n" << req.body;
    return oss.str();
}

std::size_t HttpParser::get_content_length(const HttpRequest& req) {
    auto it = req.headers.find("content-length");
    if (it == req.headers.end()) {
        return 0;
    }
    try {
        return static_cast<std::size_t>(std::stoul(it->second));
    } catch (...) {
        return 0;
    }
}

bool HttpParser::wants_keep_alive(const HttpRequest& req) {
    auto it = req.headers.find("connection");
    if (it == req.headers.end()) {
        return req.version == "HTTP/1.1";
    }
    return to_lower(it->second) == "keep-alive";
}

std::string HttpParser::build_error_response(int status_code, const std::string& reason, const std::string& message) {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << status_code << " " << reason << "\r\n"
        << "Content-Type: text/plain\r\n"
        << "Content-Length: " << message.size() << "\r\n"
        << "Connection: close\r\n\r\n"
        << message;
    return oss.str();
}