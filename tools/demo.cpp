#include "redis_client.h"
#include <chrono>
#include <iostream>
#include <thread>

int main() {
    RedisClient redis(RedisConfig::from_env());

    for (int i = 0; i < 30; ++i) {
        bool ok = redis.set("demo", "valor" + std::to_string(i), 60);
        auto v = redis.get("demo");
        std::cout << i << "  set=" << ok << "  get=" << (v ? *v : "(nada)") << "\n";
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
}