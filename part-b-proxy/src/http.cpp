#include "http.h"

#include <cctype>
#include <cerrno>
#include <sstream>
#include <sys/socket.h>

namespace {

std::string to_lower(std::string s) {
    for (auto& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
    return s.substr(a, b - a);
}

} // namespace

bool send_all(int fd, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        ssize_t n = ::send(fd, data.data() + sent, data.size() - sent, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

void send_error(int fd, int status, const std::string& reason, const std::string& body) {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << status << " " << reason << "\r\n";
    oss << "Content-Length: " << body.size() << "\r\n";
    oss << "Content-Type: text/plain\r\n";
    oss << "Connection: close\r\n";
    oss << "\r\n";
    oss << body;
    send_all(fd, oss.str());
}

bool read_http_request(int fd, HttpRequest& out) {
    std::string buf;
    char tmp[4096];

    size_t header_end = std::string::npos;
    while ((header_end = buf.find("\r\n\r\n")) == std::string::npos) {
        ssize_t n = ::recv(fd, tmp, sizeof(tmp), 0);
        if (n <= 0) return false;
        buf.append(tmp, static_cast<size_t>(n));
        if (buf.size() > 64 * 1024) return false; // cabeceras demasiado grandes
    }

    std::string head = buf.substr(0, header_end);
    std::string rest = buf.substr(header_end + 4);

    size_t line_end = head.find("\r\n");
    std::string request_line =
        (line_end == std::string::npos) ? head : head.substr(0, line_end);

    std::istringstream rl(request_line);
    if (!(rl >> out.method >> out.target >> out.version)) return false;
    if (out.version != "HTTP/1.1") return false;

    size_t pos = (line_end == std::string::npos) ? head.size() : line_end + 2;
    while (pos < head.size()) {
        size_t next = head.find("\r\n", pos);
        std::string line = (next == std::string::npos)
                               ? head.substr(pos)
                               : head.substr(pos, next - pos);
        if (line.empty()) break;
        size_t colon = line.find(':');
        if (colon == std::string::npos) return false;
        std::string name = to_lower(trim(line.substr(0, colon)));
        std::string value = trim(line.substr(colon + 1));
        out.headers[name] = value;
        pos = (next == std::string::npos) ? head.size() : next + 2;
    }
    
    if (out.headers.find("host") == out.headers.end()) return false;

    size_t content_length = 0;
    auto it = out.headers.find("content-length");
    if (it != out.headers.end()) {
        try {
            content_length = std::stoul(it->second);
        } catch (...) {
            return false;
        }
    }

    out.body = rest;
    while (out.body.size() < content_length) {
        ssize_t n = ::recv(fd, tmp, sizeof(tmp), 0);
        if (n <= 0) return false;
        out.body.append(tmp, static_cast<size_t>(n));
    }
    if (out.body.size() > content_length) {
        out.body.resize(content_length);
    }
    return true;
}