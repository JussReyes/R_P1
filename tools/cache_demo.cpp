#include <iostream>
#include <chrono>
#include <thread>
#include "cache.h"

static void reset(RedisClient& redis) {
    redis.command({"EVAL",
        "for _,k in ipairs(redis.call('KEYS','rp:cache:*')) do redis.call('DEL',k) end", "0"});
}

int main() {
    RedisClient redis(RedisConfig::from_env());
    CacheConfig cfg;
    cfg.max_bytes = 30;   // caben 3 entradas de 10 bytes
    Cache cache(redis, cfg);

    for (CacheAlgo a : {CacheAlgo::LRU, CacheAlgo::FIFO, CacheAlgo::LFU,
                        CacheAlgo::MRU, CacheAlgo::RANDOM}) {
        reset(redis);
        cache.set_algorithm(a);

        cache.store("X", "x", std::string(10, 'x'));
        cache.store("Y", "y", std::string(10, 'y'));
        cache.store("Z", "z", std::string(10, 'z'));
        cache.lookup("Y"); cache.lookup("Y");
        cache.lookup("X"); cache.lookup("X");
        cache.lookup("Z");

        cache.store("W", "w", std::string(10, 'w'));   // no cabe y sale una

        std::cout << cache.current_algorithm() << " -> salió: ";
        for (const char* id : {"X", "Y", "Z"})
            if (!cache.lookup(id)) std::cout << id;
        std::cout << "\n";
    }

    // Prueba de TTL
    reset(redis);
    CacheConfig ttl_cfg;
    ttl_cfg.max_bytes = 100;
    ttl_cfg.ttl_seconds = 2;
    Cache ttl_cache(redis, ttl_cfg);
    ttl_cache.store("T", "t", "hola");
    std::cout << "TTL antes:   " << (ttl_cache.lookup("T") ? "HIT" : "MISS") << "\n";
    std::this_thread::sleep_for(std::chrono::seconds(3));
    std::cout << "TTL despues: " << (ttl_cache.lookup("T") ? "HIT" : "MISS") << "\n";
}