#include "redis_client.h"
#include <cstdlib>

RedisConfig RedisConfig::from_env() {
    RedisConfig c;
    if (const char* v = std::getenv("REDIS_HOST")) c.host = v;
    if (const char* v = std::getenv("REDIS_PORT")) c.port = std::atoi(v);
    if (const char* v = std::getenv("REDIS_PASSWORD")) c.password = v;
    return c;
}

RedisClient::RedisClient(RedisConfig cfg) : cfg_(std::move(cfg)) {}

RedisClient::~RedisClient() {
    std::lock_guard<std::mutex> lock(mu_);
    disconnect_locked();
}

void RedisClient::disconnect_locked() {
    if (ctx_) { redisFree(ctx_); ctx_ = nullptr; }
}

bool RedisClient::connect_locked() {
    disconnect_locked();
    timeval tv{cfg_.timeout_ms / 1000, (cfg_.timeout_ms % 1000) * 1000};
    ctx_ = redisConnectWithTimeout(cfg_.host.c_str(), cfg_.port, tv);
    if (!ctx_ || ctx_->err) { disconnect_locked(); return false; }
    redisSetTimeout(ctx_, tv);

    if (!cfg_.password.empty()) {
        Reply r(static_cast<redisReply*>(
            redisCommand(ctx_, "AUTH %s", cfg_.password.c_str())));
        if (!r || r->type == REDIS_REPLY_ERROR) { disconnect_locked(); return false; }
    }
    return true;
}

Reply RedisClient::command(const std::vector<std::string>& args) {
    std::lock_guard<std::mutex> lock(mu_);
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (!ctx_ && !connect_locked()) continue;

        std::vector<const char*> argv;
        std::vector<size_t> lens;
        for (const auto& a : args) { argv.push_back(a.data()); lens.push_back(a.size()); }

        Reply r(static_cast<redisReply*>(
            redisCommandArgv(ctx_, (int)argv.size(), argv.data(), lens.data())));
        if (r) return r;
        disconnect_locked();   // la conexión se rompió, se reintenta
    }
    return nullptr;
}

bool RedisClient::set(const std::string& key, const std::string& value, int ttl_seconds) {
    std::vector<std::string> args{"SET", key, value};
    if (ttl_seconds > 0) { args.push_back("EX"); args.push_back(std::to_string(ttl_seconds)); }
    Reply r = command(args);
    return r && r->type == REDIS_REPLY_STATUS;
}

std::optional<std::string> RedisClient::get(const std::string& key) {
    Reply r = command({"GET", key});
    if (r && r->type == REDIS_REPLY_STRING) return std::string(r->str, r->len);
    return std::nullopt;   // no existe, o redis caído
}

bool RedisClient::del(const std::string& key) {
    Reply r = command({"DEL", key});
    return r && r->type == REDIS_REPLY_INTEGER && r->integer > 0;
}