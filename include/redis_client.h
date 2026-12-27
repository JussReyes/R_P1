#pragma once
#include <hiredis/hiredis.h>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

struct RedisConfig {
    std::string host = "127.0.0.1";
    int port = 6379;
    std::string password;
    int timeout_ms = 2000;
    static RedisConfig from_env();   // REDIS_HOST, REDIS_PORT, REDIS_PASSWORD
};

// libera la respuesta de hiredis automáticamente
struct ReplyDeleter {
    void operator()(redisReply* r) const { if (r) freeReplyObject(r); }
};
using Reply = std::unique_ptr<redisReply, ReplyDeleter>;

class RedisClient {
public:
    explicit RedisClient(RedisConfig cfg);
    ~RedisClient();
    RedisClient(const RedisClient&) = delete;
    RedisClient& operator=(const RedisClient&) = delete;

    // reconecta y reintenta una vez si la conexión se cayó.
    // devuelve nullptr si Redis no responde.
    Reply command(const std::vector<std::string>& args);

    bool set(const std::string& key, const std::string& value, int ttl_seconds = 0);
    std::optional<std::string> get(const std::string& key);
    bool del(const std::string& key);

private:
    bool connect_locked();
    void disconnect_locked();

    RedisConfig cfg_;
    redisContext* ctx_ = nullptr;
    std::mutex mu_;   // un hilo a la vez usa la conexión
};