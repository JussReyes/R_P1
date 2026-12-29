#ifndef PROXY_H
#define PROXY_H

#include "http.h"
#include <string>

// Conecta a host:port con timeout_ms. 
// Devuelve fd o -1.
int connect_upstream(const std::string& host, int port, int timeout_ms);

// Reenvía `req` a host:port, lee toda la respuesta del upstream
// y la deja en out_response. Devuelve false en error de conexión/IO.
bool forward_request(const HttpRequest& req, const std::string& host, int port, int timeout_ms, std::string& out_response);

#endif