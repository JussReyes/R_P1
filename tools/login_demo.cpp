#include "auth.h"
#include <chrono>
#include <iostream>
#include <thread>

static int fallos = 0;
static void check(bool ok, const char* msg) {
    std::cout << (ok ? "PASS " : "FAIL ") << msg << "\n";
    if (!ok) ++fallos;
}

int main() {
    RedisClient redis(RedisConfig::from_env());
    AuthConfig cfg = AuthConfig::from_env();
    Auth auth(redis, cfg);
    const std::string host = "localhost";
    const std::string cookie = cfg.cookie_name + "=";

    check(auth.check_login(host, "/web/protected", "") == LoginDecision::REDIRECT_TO_LOGIN,
          "sin cookie en ruta protegida -> redirige");
    check(auth.check_login(host, "/inicio", "") == LoginDecision::ALLOWED,
          "ruta sin regla -> pasa");
    check(auth.login_redirect_url("/web/protected?x=1") == "/login?next=%2Fweb%2Fprotected%3Fx%3D1",
          "URL de redirección con next codificado");

    auto malo = auth.login_from_form("username=maria&password=incorrecta&next=%2Fweb%2Fprotected");
    check(!malo.success && malo.html.find("incorrectos") != std::string::npos,
          "contraseña incorrecta -> falla con formulario de error");

    auto bueno = auth.login_from_form("username=maria&password=clave123&next=%2Fweb%2Fprotected");
    check(bueno.success && bueno.session_id.size() == 64, "credenciales correctas -> sesión de 64 hex");
    check(bueno.redirect_to == "/web/protected", "redirige a la ruta original");

    check(auth.check_login(host, "/web/protected", "a=1; " + cookie + bueno.session_id + "; b=2") ==
              LoginDecision::ALLOWED,
          "cookie válida (entre otras cookies) -> pasa");
    check(auth.check_login(host, "/web/protected", cookie + std::string(64, 'a')) ==
              LoginDecision::REDIRECT_TO_LOGIN,
          "cookie inventada -> redirige");
    check(auth.check_login(host, "/web/protected", cookie + "../../x") ==
              LoginDecision::REDIRECT_TO_LOGIN,
          "cookie con formato inválido -> redirige");

    auto externo = auth.login_from_form("username=maria&password=clave123&next=%2F%2Fmalo.com");
    check(externo.success && externo.redirect_to == "/", "next externo se descarta");

    // vencimiento de la sesión
    AuthConfig corta_cfg = cfg;
    corta_cfg.session_ttl = 2;
    Auth corta(redis, corta_cfg);
    auto s = corta.login_from_form("username=maria&password=clave123");
    std::string ck = cookie + s.session_id;
    check(corta.check_login(host, "/web/protected", ck) == LoginDecision::ALLOWED,
          "sesión nueva vale");
    std::this_thread::sleep_for(std::chrono::seconds(3));
    check(corta.check_login(host, "/web/protected", ck) == LoginDecision::REDIRECT_TO_LOGIN,
          "sesión vencida -> redirige");

    return fallos;
}