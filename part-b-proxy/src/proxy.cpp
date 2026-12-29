#include "proxy.h"

#include <cerrno>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace {

bool is_hop_by_hop(const std::string& name_lower) {
    static const char* hop[] = {
        "connection", "keep-alive", "proxy-authenticate",
        "proxy-authorization", "te", "trailers",
        "transfer-encoding", "upgrade"};
    for (auto h : hop) {
        if (name_lower == h) return true;
    }
    return false;
}

std::string serialize_forward_request(const HttpRequest& req, const std::string& host, int port) {
    std::string out;
    out += req.method + " " + req.target + " " + req.version + "\r\n";

    bool has_host = false;
    for (const auto& kv : req.headers) {
        if (is_hop_by_hop(kv.first)) continue;
        if (kv.first == "host") has_host = true;
        out += kv.first + ": " + kv.second + "\r\n";
    }
    if (!has_host) {
        out += "Host: " + host + ":" + std::to_string(port) + "\r\n";
    }
    out += "Connection: close\r\n";
    out += "\r\n";
    out += req.body;
    return out;
}

} // namespace

int connect_upstream(const std::string& host, int port, int timeout_ms) {
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0) {
        return -1;
    }

    int fd = -1;
    for (addrinfo* p = res; p != nullptr; p = p->ai_next) {
        fd = ::socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (fd < 0) continue;

        timeval tv{};
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

        if (::connect(fd, p->ai_addr, p->ai_addrlen) == 0) break;
        ::close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd;
}

bool forward_request(const HttpRequest& req,
                     const std::string& host,
                     int port,
                     int timeout_ms,
                     std::string& out_response) {
    int fd = connect_upstream(host, port, timeout_ms);
    if (fd < 0) return false;

    std::string to_send = serialize_forward_request(req, host, port);
    size_t sent = 0;
    while (sent < to_send.size()) {
        ssize_t n = ::send(fd, to_send.data() + sent,
                           to_send.size() - sent, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            ::close(fd);
            return false;
        }
        sent += static_cast<size_t>(n);
    }

    out_response.clear();
    char tmp[8192];
    while (true) {
        ssize_t n = ::recv(fd, tmp, sizeof(tmp), 0);
        if (n > 0) {
            out_response.append(tmp, static_cast<size_t>(n));
        } else if (n == 0) {
            break; // upstream cerró (Connection: close)
        } else {
            if (errno == EINTR) continue;
            ::close(fd);
            return false;
        }
    }

    ::close(fd);
    return !out_response.empty();
}