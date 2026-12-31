#include "auth.h"
#include "hash_util.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <iostream>

namespace {

// crea la sesión y le pone vencimiento
const char* kCreateSessionLua = R"LUA(
redis.call('HSET', KEYS[1], 'user', ARGV[1], 'created', ARGV[2])
redis.call('EXPIRE', KEYS[1], tonumber(ARGV[3]))
return 1
)LUA";

// si la sesión existe, renueva su vencimiento y devuelve el usuario
const char* kTouchSessionLua = R"LUA(
local u = redis.call('HGET', KEYS[1], 'user')
if not u then return false end
redis.call('EXPIRE', KEYS[1], tonumber(ARGV[1]))
return u
)LUA";

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return s;
}

std::string strip_port(const std::string& host) {
    size_t p = host.find(':');
    return p == std::string::npos ? host : host.substr(0, p);
}

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t");
    size_t b = s.find_last_not_of(" \t");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// divide por "sep" conservando los vacíos
std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        size_t end = s.find(sep, start);
        if (end == std::string::npos) { out.push_back(s.substr(start)); break; }
        out.push_back(s.substr(start, end - start));
        start = end + 1;
    }
    return out;
}

// "a,b,c" -> {"a","b","c"} (sin vacíos)
std::vector<std::string> split_csv(const char* v) {
    std::vector<std::string> out;
    if (!v) return out;
    for (const auto& item : split(v, ',')) {
        std::string t = trim(item);
        if (!t.empty()) out.push_back(t);
    }
    return out;
}

// "api.ejemplo.com/,*/admin,/api/private" -> reglas
std::vector<AuthRule> parse_rules(const char* v) {
    std::vector<AuthRule> rules;
    for (const auto& item : split_csv(v)) {
        AuthRule r;
        size_t slash = item.find('/');
        if (slash == std::string::npos) {
            r.host = lower(item);
            r.path_prefix = "/";
        } else {
            r.host = lower(item.substr(0, slash));
            r.path_prefix = item.substr(slash);
        }
        if (r.host.empty()) r.host = "*";
        rules.push_back(r);
    }
    return rules;
}

bool matches_any(const std::vector<AuthRule>& rules, const std::string& host,
                 const std::string& path) {
    std::string h = lower(strip_port(host));
    for (const auto& r : rules) {
        bool host_ok = (r.host == "*" || r.host == h);
        bool path_ok = path.compare(0, r.path_prefix.size(), r.path_prefix) == 0;
        if (host_ok && path_ok) return true;
    }
    return false;
}

int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string url_decode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            out.push_back(' ');
        } else if (s[i] == '%' && i + 2 < s.size()) {
            int hi = hex_val(s[i + 1]), lo = hex_val(s[i + 2]);
            if (hi >= 0 && lo >= 0) { out.push_back(static_cast<char>(hi * 16 + lo)); i += 2; }
            else out.push_back('%');
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::string url_encode(const std::string& s) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}

std::unordered_map<std::string, std::string> parse_form(const std::string& s) {
    std::unordered_map<std::string, std::string> out;
    for (const auto& pair : split(s, '&')) {
        if (pair.empty()) continue;
        size_t eq = pair.find('=');
        if (eq == std::string::npos) out[url_decode(pair)] = "";
        else out[url_decode(pair.substr(0, eq))] = url_decode(pair.substr(eq + 1));
    }
    return out;
}

std::string html_escape(const std::string& s) {
    std::string out;
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out.push_back(c);
        }
    }
    return out;
}

// solo se acepta una ruta local y caracteres de control
std::string safe_next(const std::string& n) {
    if (n.empty() || n[0] != '/') return "/";
    if (n.size() > 1 && (n[1] == '/' || n[1] == '\\')) return "/";
    for (unsigned char c : n)
        if (c <= 0x20 || c == 0x7f) return "/";
    return n;
}

bool valid_sid(const std::string& sid) {
    if (sid.size() != 64) return false;
    return std::all_of(sid.begin(), sid.end(),
                       [](char c) { return hex_val(c) >= 0; });
}

// valor de la cookie "name" dentro del header Cookie
std::string cookie_value(const std::string& header, const std::string& name) {
    for (const auto& part : split(header, ';')) {
        std::string p = trim(part);
        size_t eq = p.find('=');
        if (eq == std::string::npos) continue;
        if (p.substr(0, eq) == name) return p.substr(eq + 1);
    }
    return "";
}

std::string form_html(const std::string& action, const std::string& next, bool error) {
    std::string h =
        "<!DOCTYPE html><html lang=\"es\"><head><meta charset=\"utf-8\">"
        "<title>Iniciar sesión</title></head><body><h1>Iniciar sesión</h1>";
    if (error) h += "<p style=\"color:#b00020\">Usuario o contraseña incorrectos.</p>";
    h += "<form method=\"POST\" action=\"" + html_escape(action) + "\">";
    h += "<label>Usuario <input name=\"username\" autocomplete=\"username\" required></label><br>";
    h += "<label>Contraseña <input type=\"password\" name=\"password\" "
         "autocomplete=\"current-password\" required></label><br>";
    h += "<input type=\"hidden\" name=\"next\" value=\"" + html_escape(next) + "\">";
    h += "<button type=\"submit\">Entrar</button></form></body></html>";
    return h;
}

}  // namespace

AuthConfig AuthConfig::from_env() {
    AuthConfig c;

    // API key
    c.apikey_rules = parse_rules(std::getenv("APIKEY_PROTECTED_ROUTES"));
    for (const auto& key : split_csv(std::getenv("API_KEYS")))
        c.apikey_hashes.insert(sha256_hex(key));

    // Login
    c.login_rules = parse_rules(std::getenv("LOGIN_PROTECTED_ROUTES"));
    if (const char* v = std::getenv("LOGIN_PATH"); v && *v) c.login_path = v;
    if (const char* v = std::getenv("SESSION_COOKIE_NAME"); v && *v) c.cookie_name = v;
    if (const char* v = std::getenv("SESSION_TTL_SECONDS")) {
        int t = std::atoi(v);
        if (t > 0) c.session_ttl = t;
    }

    // AUTH_USERS
    for (const auto& entry : split_csv(std::getenv("AUTH_USERS"))) {
        auto f = split(entry, ':');
        UserRecord u;
        bool ok = (f.size() == 4 && !f[0].empty());
        if (ok) {
            u.iterations = std::atoi(f[1].c_str());
            ok = u.iterations > 0 && from_hex(f[2], u.salt) && f[3].size() == 64;
        }
        if (!ok) {
            std::cerr << "AUTH_USERS: entrada inválida ignorada\n";
            continue;
        }
        u.hash_hex = lower(f[3]);
        c.users[f[0]] = u;
    }
    return c;
}

Auth::Auth(RedisClient& redis, AuthConfig cfg) : redis_(redis), cfg_(std::move(cfg)) {}

// ---- API key ----

bool Auth::requires_apikey(const std::string& host, const std::string& path) const {
    return matches_any(cfg_.apikey_rules, host, path);
}

bool Auth::is_valid_apikey(const std::string& apikey) const {
    if (apikey.empty()) return false;
    return cfg_.apikey_hashes.count(sha256_hex(apikey)) > 0;
}

AuthDecision Auth::check_apikey(const std::string& host, const std::string& path,
                                const std::string& apikey) const {
    if (!requires_apikey(host, path)) return AuthDecision::ALLOWED;
    return is_valid_apikey(apikey) ? AuthDecision::ALLOWED : AuthDecision::UNAUTHORIZED;
}

// ---- Login ----

bool Auth::requires_login(const std::string& host, const std::string& path) const {
    return matches_any(cfg_.login_rules, host, path);
}

LoginDecision Auth::check_login(const std::string& host, const std::string& path,
                                const std::string& cookie_header) {
    if (!requires_login(host, path)) return LoginDecision::ALLOWED;

    std::string sid = cookie_value(cookie_header, cfg_.cookie_name);
    if (!valid_sid(sid)) return LoginDecision::REDIRECT_TO_LOGIN;

    Reply r = redis_.command({"EVAL", kTouchSessionLua, "1", "rp:session:" + sid,
                              std::to_string(cfg_.session_ttl)});
    bool valid = r && r->type == REDIS_REPLY_STRING;
    return valid ? LoginDecision::ALLOWED : LoginDecision::REDIRECT_TO_LOGIN;
}

std::string Auth::login_redirect_url(const std::string& path_and_query) const {
    return cfg_.login_path + "?next=" + url_encode(path_and_query);
}

std::string Auth::login_page_html(const std::string& query_string) const {
    std::string q = query_string;
    if (!q.empty() && q[0] == '?') q.erase(0, 1);
    auto f = parse_form(q);
    return form_html(cfg_.login_path, safe_next(f["next"]), false);
}

bool Auth::verify_credentials(const std::string& user, const std::string& password) const {
    auto it = cfg_.users.find(user);
    if (it == cfg_.users.end()) {
        // se hace el mismo trabajo para no revelar por tiempo si el usuario existe
        pbkdf2_sha256_hex(password, "relleno", 100000);
        return false;
    }
    const UserRecord& u = it->second;
    std::string h = pbkdf2_sha256_hex(password, u.salt, u.iterations);
    return !h.empty() && constant_time_equal(h, u.hash_hex);
}

LoginResult Auth::login_from_form(const std::string& body) {
    auto f = parse_form(body);
    std::string user = f["username"], password = f["password"];
    std::string next = safe_next(f["next"]);

    LoginResult res;
    res.html = form_html(cfg_.login_path, next, true); // se usa solo si falla

    if (!verify_credentials(user, password)) return res;

    std::string sid = random_hex(32);
    if (sid.empty()) return res;

    Reply r = redis_.command({"EVAL", kCreateSessionLua, "1", "rp:session:" + sid, user,
                              std::to_string(std::time(nullptr)),
                              std::to_string(cfg_.session_ttl)});
    if (!r || r->type != REDIS_REPLY_INTEGER) return res;

    res.success = true;
    res.session_id = sid;
    res.redirect_to = next;
    res.html.clear();
    return res;
}

std::string Auth::session_cookie(const std::string& session_id) const {
    return cfg_.cookie_name + "=" + session_id + "; Path=/; HttpOnly; SameSite=Lax; Max-Age=" +
           std::to_string(cfg_.session_ttl);
}