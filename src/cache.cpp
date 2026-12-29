#include "cache.h"
#include <openssl/evp.h>
#include <cstdlib>

namespace {

const char* kIdxTime = "rp:cache:idx:time";
const char* kIdxIns  = "rp:cache:idx:ins";
const char* kIdxFreq = "rp:cache:idx:freq";
const char* kBytes   = "rp:cache:bytes";
const char* kClock   = "rp:cache:clock";
const char* kAlgo    = "rp:cache:algo";

// KEYS: 1=idx:time 2=idx:ins 3=idx:freq 4=bytes 5=clock 6=algo
// ARGV: 1=id 2=valor 3=max_bytes 4=url
const char* kStoreLua = R"LUA(
local idx_time, idx_ins, idx_freq = KEYS[1], KEYS[2], KEYS[3]
local bytes_key, clock_key, algo_key = KEYS[4], KEYS[5], KEYS[6]
local prefix = 'rp:cache:e:'
local id, body, url = ARGV[1], ARGV[2], ARGV[4]
local max = tonumber(ARGV[3])
local algo = redis.call('GET', algo_key) or 'LRU'
local size = #body

if size > max then return 0 end

-- Borra una entrada de todos lados y devuelve su tamaño
local function remove(eid)
  local s = tonumber(redis.call('HGET', prefix .. eid, 'size') or '0')
  redis.call('DEL', prefix .. eid)
  redis.call('ZREM', idx_time, eid)
  redis.call('ZREM', idx_ins, eid)
  redis.call('ZREM', idx_freq, eid)
  return s
end

local function pick_victim()
  if algo == 'MRU' then
    return redis.call('ZRANGE', idx_time, -1, -1)[1]
  elseif algo == 'FIFO' then
    return redis.call('ZRANGE', idx_ins, 0, 0)[1]
  elseif algo == 'LFU' then
    return redis.call('ZRANGE', idx_freq, 0, 0)[1]
  elseif algo == 'RANDOM' then
    return redis.call('ZRANDMEMBER', idx_ins)
  end
  return redis.call('ZRANGE', idx_time, 0, 0)[1]   -- LRU (y valor desconocido)
end

local used = tonumber(redis.call('GET', bytes_key) or '0')
used = used - remove(id)   -- si ya existía, se reemplaza

while used + size > max do
  local victim = pick_victim()
  if not victim then break end
  used = used - remove(victim)
end

local now = redis.call('INCR', clock_key)
redis.call('HSET', prefix .. id, 'body', body, 'size', size, 'url', url)
redis.call('ZADD', idx_time, now, id)
redis.call('ZADD', idx_ins, now, id)
redis.call('ZADD', idx_freq, 1, id)
redis.call('SET', bytes_key, used + size)
return 1
)LUA";

// Mismos keys que store. 
// ARGV: 1=id
const char* kLookupLua = R"LUA(
local idx_time, idx_freq, clock_key = KEYS[1], KEYS[3], KEYS[5]
local id = ARGV[1]

local body = redis.call('HGET', 'rp:cache:e:' .. id, 'body')
if not body then return false end

-- Se actualizan siempre, para que cualquier algoritmo tenga su ranking al día
redis.call('ZADD', idx_time, redis.call('INCR', clock_key), id)
redis.call('ZINCRBY', idx_freq, 1, id)
return body
)LUA";

const char* algo_to_string(CacheAlgo a) {
    switch (a) {
        case CacheAlgo::LRU:    return "LRU";
        case CacheAlgo::LFU:    return "LFU";
        case CacheAlgo::FIFO:   return "FIFO";
        case CacheAlgo::MRU:    return "MRU";
        case CacheAlgo::RANDOM: return "RANDOM";
    }
    return "LRU";
}

std::vector<std::string> eval_args(const char* script, const std::vector<std::string>& argv) {
    std::vector<std::string> a{"EVAL", script, "6",
                               kIdxTime, kIdxIns, kIdxFreq, kBytes, kClock, kAlgo};
    a.insert(a.end(), argv.begin(), argv.end());
    return a;
}

}  // namespace

CacheConfig CacheConfig::from_env() {
    CacheConfig c;
    if (const char* v = std::getenv("CACHE_MAX_BYTES")) c.max_bytes = std::strtoull(v, nullptr, 10);
    if (const char* v = std::getenv("CACHE_ALGO")) {
        std::string s = v;
        if (s == "LFU") c.algo = CacheAlgo::LFU;
        else if (s == "FIFO") c.algo = CacheAlgo::FIFO;
        else if (s == "MRU") c.algo = CacheAlgo::MRU;
        else if (s == "RANDOM") c.algo = CacheAlgo::RANDOM;
        else c.algo = CacheAlgo::LRU;
    }
    return c;
}

Cache::Cache(RedisClient& redis, CacheConfig cfg) : redis_(redis), cfg_(cfg) {
    // el algortimo de la configuración solo se usa si todavía no hay uno
    redis_.command({"SET", kAlgo, algo_to_string(cfg_.algo), "NX"});
}

bool Cache::set_algorithm(CacheAlgo a) {
    Reply r = redis_.command({"SET", kAlgo, algo_to_string(a)});
    return r && r->type == REDIS_REPLY_STATUS;
}

std::string Cache::current_algorithm() {
    Reply r = redis_.command({"GET", kAlgo});
    if (r && r->type == REDIS_REPLY_STRING) return std::string(r->str, r->len);
    return "LRU";
}

std::optional<std::string> Cache::lookup(const std::string& id) {
    Reply r = redis_.command(eval_args(kLookupLua, {id}));
    if (r && r->type == REDIS_REPLY_STRING) return std::string(r->str, r->len);
    return std::nullopt;
}

bool Cache::store(const std::string& id, const std::string& url, const std::string& value) {
    Reply r = redis_.command(eval_args(kStoreLua, {id, value, std::to_string(cfg_.max_bytes), url}));
    return r && r->type == REDIS_REPLY_INTEGER && r->integer == 1;
}

std::string Cache::make_id(const std::string& method, const std::string& host,
                           const std::string& path_query) {
    std::string in = method + "\n" + host + "\n" + path_query;
    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned int len = 0;
    EVP_Digest(in.data(), in.size(), md, &len, EVP_sha256(), nullptr);

    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (unsigned i = 0; i < len; ++i) {
        out.push_back(hex[md[i] >> 4]);
        out.push_back(hex[md[i] & 15]);
    }
    return out;
}