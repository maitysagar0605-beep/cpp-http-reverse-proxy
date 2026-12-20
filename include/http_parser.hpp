#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>

struct HttpRequest {
    std::string method;
    std::string path;
    std::string version;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
};

class HttpParser {
public:
    static bool parse_request(const std::string& raw, HttpRequest& out);
    static std::string serialize_request(const HttpRequest& req, const std::string& upstream_host);
    static std::size_t get_content_length(const HttpRequest& req);
    static bool wants_keep_alive(const HttpRequest& req);
    static std::string build_error_response(int status_code, const std::string& reason, const std::string& message);
};