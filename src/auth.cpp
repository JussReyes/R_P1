#include "auth.h"
#include "hash_util.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace {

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

std::vector<std::string> split_csv(const char* v) {
    std::vector<std::string> out;
    if (!v) return out;
    std::string all = v;
    size_t start = 0;
    while (start <= all.size()) {
        size_t end = all.find(',', start);
        if (end == std::string::npos) end = all.size();
        std::string item = trim(all.substr(start, end - start));
        if (!item.empty()) out.push_back(item);
        start = end + 1;
    }
    return out;
}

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

}  // namespace

AuthConfig AuthConfig::from_env() {
    AuthConfig c;
    c.apikey_rules = parse_rules(std::getenv("APIKEY_PROTECTED_ROUTES"));
    for (const auto& key : split_csv(std::getenv("API_KEYS")))
        c.apikey_hashes.insert(sha256_hex(key));
    return c;
}

Auth::Auth(RedisClient& redis, AuthConfig cfg) : redis_(redis), cfg_(std::move(cfg)) {}

bool Auth::requires_apikey(const std::string& host, const std::string& path) const {
    std::string h = lower(strip_port(host));
    for (const auto& r : cfg_.apikey_rules) {
        bool host_ok = (r.host == "*" || r.host == h);
        bool path_ok = path.compare(0, r.path_prefix.size(), r.path_prefix) == 0;
        if (host_ok && path_ok) return true;
    }
    return false;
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