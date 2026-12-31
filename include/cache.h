#pragma once
#include "redis_client.h"
#include <optional>
#include <string>

enum class CacheAlgo { LRU, LFU, FIFO, MRU, RANDOM };

struct CacheConfig {
    size_t max_bytes = 10 * 1024 * 1024; // 10 MiB
    CacheAlgo algo = CacheAlgo::LRU; // algoritmo por defecto
    int ttl_seconds = 0; // 0 = las entradas no vencen
    static CacheConfig from_env(); // CACHE_MAX_SIZE, CACHE_ALGORITHM, CACHE_TTL_SECONDS
};

class Cache {
public:
    Cache(RedisClient& redis, CacheConfig cfg);

    // devuelve el contenido guardado, o nullopt si es MISS.
    std::optional<std::string> lookup(const std::string& id);

    // guarda "value" (la respuesta ya serializada por quien llama).
    // devuelve false si no cabe en la caché.
    bool store(const std::string& id, const std::string& url, const std::string& value);

    static std::string make_id(const std::string& method, const std::string& host,
                               const std::string& path_query);

    bool set_algorithm(CacheAlgo a);
    std::string current_algorithm();
    
private:
    RedisClient& redis_;
    CacheConfig cfg_;
};