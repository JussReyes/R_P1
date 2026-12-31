#pragma once
#include <cstddef>
#include <string>

std::string to_hex(const unsigned char* data, size_t len);
bool from_hex(const std::string& hex, std::string& out); // false si no es hexadecimal válido
std::string sha256_hex(const std::string& data);
std::string random_hex(size_t nbytes);
std::string pbkdf2_sha256_hex(const std::string& password, const std::string& salt,
                              int iterations); // "" si falla
bool constant_time_equal(const std::string& a, const std::string& b);