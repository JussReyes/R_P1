#include "hash_util.h"
#include <iostream>

int main(int argc, char** argv) {
    if (argc < 2 || argc > 3) {
        std::cerr << "Uso: hashpw <usuario> <contraseña>\n"
                  << "     printf %s 'contraseña' | hashpw <usuario>\n";
        return 2;
    }
    std::string user = argv[1];
    if (user.empty() || user.find_first_of(":,") != std::string::npos) {
        std::cerr << "El usuario no puede estar vacío ni contener ':' ni ','\n";
        return 2;
    }

    std::string password;
    if (argc == 3) password = argv[2];
    else std::getline(std::cin, password);

    const int iterations = 100000;
    std::string salt_hex = random_hex(16), salt;
    if (salt_hex.empty() || !from_hex(salt_hex, salt)) {
        std::cerr << "No se pudo generar la sal\n";
        return 1;
    }
    std::string hash = pbkdf2_sha256_hex(password, salt, iterations);
    if (hash.empty()) {
        std::cerr << "No se pudo calcular el hash\n";
        return 1;
    }
    std::cout << user << ":" << iterations << ":" << salt_hex << ":" << hash << "\n";
}