#include "auth.h"
#include <iostream>

int main() {
    RedisClient redis(RedisConfig::from_env());
    Auth auth(redis, AuthConfig::from_env());

    struct Caso { const char* host; const char* path; const char* key; const char* esperado; };
    Caso casos[] = {
        {"api.ejemplo.com",      "/datos",       "",             "401"},
        {"api.ejemplo.com",      "/datos",       "clave-valida", "OK"},
        {"api.ejemplo.com:8080", "/datos",       "mala",         "401"},
        {"API.Ejemplo.COM",      "/x",           "clave-valida", "OK"},
        {"www.otro.com",         "/inicio",      "",             "OK"},
        {"www.otro.com",         "/admin/panel", "",             "401"},
        {"www.otro.com",         "/admin/panel", "clave-valida", "OK"},
    };

    for (const auto& c : casos) {
        auto d = auth.check_apikey(c.host, c.path, c.key);
        std::string got = (d == AuthDecision::ALLOWED) ? "OK" : "401";
        std::cout << (got == c.esperado ? "PASS " : "FAIL ")
                  << c.host << c.path << "  key='" << c.key << "'  -> " << got << "\n";
    }
}