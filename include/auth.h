#pragma once
#include "redis_client.h"
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct AuthRule {
    std::string host;
    std::string path_prefix;
};

struct UserRecord {
    int iterations = 0;
    std::string salt; // bytes (ya decodificados del hexadecimal)
    std::string hash_hex; // PBKDF2-SHA256, 64 caracteres hexadecimales
};

struct AuthConfig {
    // API key
    std::vector<AuthRule> apikey_rules;
    std::unordered_set<std::string> apikey_hashes;
    // login con sesiones
    std::vector<AuthRule> login_rules;
    std::unordered_map<std::string, UserRecord> users;
    std::string login_path = "/login";
    std::string cookie_name = "PROXY_SESSION_ID";
    int session_ttl = 300;

    // APIKEY_PROTECTED_ROUTES, API_KEYS, LOGIN_PROTECTED_ROUTES, LOGIN_PATH,
    // SESSION_COOKIE_NAME, SESSION_TTL_SECONDS, AUTH_USERS
    static AuthConfig from_env();
};

enum class AuthDecision { ALLOWED, UNAUTHORIZED };
enum class LoginDecision { ALLOWED, REDIRECT_TO_LOGIN };

struct LoginResult {
    bool success = false;
    std::string session_id;
    std::string redirect_to;
    std::string html; // si falló, formulario con mensaje de error
};

class Auth {
public:
    Auth(RedisClient& redis, AuthConfig cfg);

    // ---- API key ----
    bool requires_apikey(const std::string& host, const std::string& path) const;
    bool is_valid_apikey(const std::string& apikey) const;
    // "apikey" es el valor del header x-api-key ("" si no vino)
    AuthDecision check_apikey(const std::string& host, const std::string& path,
                              const std::string& apikey) const;

    // ---- Login con sesiones ----
    bool requires_login(const std::string& host, const std::string& path) const;

    // "cookie_header" es el valor completo del header Cookie, "" si no vino
    // si la sesión es válida, renueva su vencimiento.
    LoginDecision check_login(const std::string& host, const std::string& path,
                              const std::string& cookie_header);

    // valor del header Location para redirigir al formulario
    std::string login_redirect_url(const std::string& path_and_query) const;

    // HTML del formulario para GET /login (query sin el signo ?)
    std::string login_page_html(const std::string& query_string) const;

    // procesa el cuerpo de POST /login (application/x-www-form-urlencoded)
    LoginResult login_from_form(const std::string& body);

    // valor del header Set-Cookie para una sesión nueva
    std::string session_cookie(const std::string& session_id) const;

    const std::string& login_path() const { return cfg_.login_path; }

private:
    bool verify_credentials(const std::string& user, const std::string& password) const;

    RedisClient& redis_;
    AuthConfig cfg_;
};