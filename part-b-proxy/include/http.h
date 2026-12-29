#ifndef HTTP_H
#define HTTP_H

#include <map>
#include <string>

// Estructura que representa una petición HTTP/1.1.
struct HttpRequest {
    std::string method;                         // GET, POST
    std::string target;                         // /index.html, /api/data
    std::string version;                        // HTTP/1.1
    std::map<std::string, std::string> headers; // claves en minúsculas
    std::string body;                           // contenido del cuerpo de la petición
};

// Lee una petición HTTP/1.1 completa desde fd.
// Devuelve false si la petición es inválida o hay error de E/S.
bool read_http_request(int fd, HttpRequest& out);

// Envía todos los bytes de `data` por fd. 
// Devuelve false si hay un error.
bool send_all(int fd, const std::string& data);

// Envía una respuesta de error mínima con Connection: close.
void send_error(int fd, int status, const std::string& reason, const std::string& body);

#endif