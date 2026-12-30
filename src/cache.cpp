#include "cache.h"
#include <cstdlib>
#include "hash_util.h"

namespace {

const char* kIdxTime = "rp:cache:idx:time";
const char* kIdxIns  = "rp:cache:idx:ins";
const char* kIdxFreq = "rp:cache:idx:freq";
const char* kBytes   = "rp:cache:bytes";
const char* kClock   = "rp:cache:clock";
const char* kAlgo    = "rp:cache:algo";

// KEYS: 1=idx:time 2=idx:ins 3=idx:freq 4=bytes 5=clock 6=algo
// ARGV: 1=id 2=valor 3=max_bytes 4=url 5=ttl_segundos (0 = sin vencimiento)
const char* kStoreLua = R"LUA(
local idx_time, idx_ins, idx_freq = KEYS[1], KEYS[2], KEYS[3]
local bytes_key, clock_key, algo_key = KEYS[4], KEYS[5], KEYS[6]
local prefix = 'rp:cache:e:'
local id, body, url = ARGV[1], ARGV[2], ARGV[4]
local max = tonumber(ARGV[3])
local ttl = tonumber(ARGV[5])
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
local exp = 0
if ttl > 0 then exp = tonumber(redis.call('TIME')[1]) + ttl end
redis.call('HSET', prefix .. id, 'body', body, 'size', size, 'url', url, 'exp', exp)
redis.call('ZADD', idx_time, now, id)
redis.call('ZADD', idx_ins, now, id)
redis.call('ZADD', idx_freq, 1, id)
redis.call('SET', bytes_key, used + size)
return 1
)LUA";

// Mismos keys que store. 
// ARGV: 1=id
const char* kLookupLua = R"LUA(
local idx_time, idx_ins, idx_freq = KEYS[1], KEYS[2], KEYS[3]
local bytes_key, clock_key = KEYS[4], KEYS[5]
local prefix = 'rp:cache:e:'
local id = ARGV[1]

local e = redis.call('HMGET', prefix .. id, 'body', 'exp', 'size')
local body = e[1]
if not body then return false end

local exp = tonumber(e[2] or '0')
if exp > 0 and tonumber(redis.call('TIME')[1]) >= exp then
  redis.call('DEL', prefix .. id)
  redis.call('ZREM', idx_time, id)
  redis.call('ZREM', idx_ins, id)
  redis.call('ZREM', idx_freq, id)
  redis.call('DECRBY', bytes_key, tonumber(e[3] or '0'))
  return false
end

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
    if (const char* v = std::getenv("CACHE_MAX_SIZE"))
        c.max_bytes = std::strtoull(v, nullptr, 10);
    if (const char* v = std::getenv("CACHE_TTL_SECONDS"))
        c.ttl_seconds = std::atoi(v);
    if (const char* v = std::getenv("CACHE_ALGORITHM")) {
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
    Reply r = redis_.command(eval_args(kStoreLua,
        {id, value, std::to_string(cfg_.max_bytes), url, std::to_string(cfg_.ttl_seconds)}));
    return r && r->type == REDIS_REPLY_INTEGER && r->integer == 1;
}

std::string Cache::make_id(const std::string& method, const std::string& host,
                           const std::string& path_query) {
    return sha256_hex(method + "\n" + host + "\n" + path_query);
}