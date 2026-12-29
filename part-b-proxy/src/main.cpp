#include "http.h"
#include "proxy.h"

#include <arpa/inet.h>
#include <cerrno>
#include <cstdio>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

// Configuración hardcodeada para el paso 1.
// En el paso 3 se reemplaza por ProxyConfig cargado desde env.
static constexpr int LISTEN_PORT = 8080;
static constexpr const char* UPSTREAM_HOST = "127.0.0.1";
static constexpr int UPSTREAM_PORT = 8081;
static constexpr int UPSTREAM_TIMEOUT_MS = 5000;

static void handle_connection(int client_fd) {
    HttpRequest req;
    if (!read_http_request(client_fd, req)) {
        send_error(client_fd, 400, "Bad Request", "malformed request\n");
        ::close(client_fd);
        return;
    }

    // Part B mínimo: solo GET / HEAD / POST.
    if (req.method != "GET" && req.method != "HEAD" && req.method != "POST") {
        send_error(client_fd, 405, "Method Not Allowed",
                   "method not supported\n");
        ::close(client_fd);
        return;
    }

    // Chunked se difiere a un paso posterior (paso 3+).
    if (req.headers.find("transfer-encoding") != req.headers.end()) {
        send_error(client_fd, 501, "Not Implemented",
                   "Transfer-Encoding not supported yet\n");
        ::close(client_fd);
        return;
    }

    std::string response;
    if (!forward_request(req, UPSTREAM_HOST, UPSTREAM_PORT,
                         UPSTREAM_TIMEOUT_MS, response)) {
        send_error(client_fd, 502, "Bad Gateway", "upstream error\n");
        ::close(client_fd);
        return;
    }

    send_all(client_fd, response);
    ::close(client_fd);
}

int main() {
    int listen_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        std::perror("socket");
        return 1;
    }

    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(LISTEN_PORT);

    if (::bind(listen_fd, reinterpret_cast<sockaddr*>(&addr),
               sizeof(addr)) < 0) {
        std::perror("bind");
        return 1;
    }
    if (::listen(listen_fd, 128) < 0) {
        std::perror("listen");
        return 1;
    }

    std::fprintf(stderr,
                 "reverse-proxy (part-b step 1) listening on :%d, "
                 "upstream %s:%d\n",
                 LISTEN_PORT, UPSTREAM_HOST, UPSTREAM_PORT);

    while (true) {
        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);
        int cfd = ::accept(listen_fd,
                           reinterpret_cast<sockaddr*>(&client_addr),
                           &client_len);
        if (cfd < 0) {
            if (errno == EINTR) continue;
            std::perror("accept");
            continue;
        }
        handle_connection(cfd);
    }

    ::close(listen_fd);
    return 0;
}