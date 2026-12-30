#pragma once
#include "redis_client.h"
#include <string>
#include <unordered_set>
#include <vector>

struct AuthRule {
    std::string host;
    std::string path_prefix;
};

struct AuthConfig {
    std::vector<AuthRule> apikey_rules;
    std::unordered_set<std::string> apikey_hashes; // SHA-256 de cada clave válida
    static AuthConfig from_env(); // APIKEY_PROTECTED_ROUTES, API_KEYS
};

enum class AuthDecision { ALLOWED, UNAUTHORIZED };

class Auth {
public:
    Auth(RedisClient& redis, AuthConfig cfg);

    bool requires_apikey(const std::string& host, const std::string& path) const;
    bool is_valid_apikey(const std::string& apikey) const;

    // "apikey" es el valor del header x-api-key (vacio si no vino)
    AuthDecision check_apikey(const std::string& host, const std::string& path,
                              const std::string& apikey) const;

private:
    RedisClient& redis_; // se usa para las sesiones del login
    AuthConfig cfg_;
};