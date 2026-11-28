#ifndef GODOT_REDIS_CLIENT_H
#define GODOT_REDIS_CLIENT_H

#include "redis_future.h"
#include "redis_result.h"
#include "redis_utils.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <condition_variable>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

namespace godot {

class RedisPipeline;

class RedisClient : public RefCounted {
    GDCLASS(RedisClient, RefCounted)

private:
    struct AsyncTask {
        bool is_pipeline = false;
        bool transactional = false;
        std::vector<std::string> single_args;
        std::vector<std::vector<std::string>> pipeline_args;
        Ref<RedisFuture> future;
    };

    mutable std::mutex ctx_mutex_;
    redisContext *ctx_ = nullptr;
    RedisConnectionConfig config_;
    String last_error_;

    // Lazy background worker thread for non-blocking *_async calls
    std::mutex queue_mutex_;
    std::condition_variable queue_cv_;
    std::queue<AsyncTask> task_queue_;
    std::thread worker_thread_;
    bool worker_running_ = false;
    bool worker_stop_ = false;

    void _ensure_worker_started();
    void _stop_worker();
    void _worker_loop();
    bool _reconnect_locked(String &r_error);
    void _disconnect_locked();
    void _set_last_error(const String &p_error);

protected:
    static void _bind_methods();

public:
    RedisClient() = default;
    ~RedisClient() override;

    // -------------------------------------------------------------------------
    // Internal C++ helpers (used by RedisPipeline and RedisPool)
    // -------------------------------------------------------------------------
    Ref<RedisResult> execute_raw(const std::vector<std::string> &p_args);
    Array execute_pipeline_raw(const std::vector<std::vector<std::string>> &p_commands, bool p_transactional);
    Ref<RedisFuture> enqueue_raw_async(std::vector<std::string> p_args);
    Ref<RedisFuture> enqueue_pipeline_async(std::vector<std::vector<std::string>> p_commands, bool p_transactional);
    bool connect_with_config(const RedisConnectionConfig &p_config);

    // -------------------------------------------------------------------------
    // Connection Management
    // -------------------------------------------------------------------------
    bool connect_to_host(
            const String &p_host = "127.0.0.1",
            int p_port = 6379,
            const String &p_password = "",
            int p_db = 0,
            const String &p_username = "",
            int p_timeout_ms = 5000);
    bool connect_url(const String &p_url, int p_timeout_ms = 5000);
    void disconnect_from_host();
    bool is_connected_to_server() const;
    bool reconnect();

    void set_auto_reconnect(bool p_enabled);
    bool get_auto_reconnect() const;
    void set_command_timeout_ms(int p_timeout_ms);
    int get_command_timeout_ms() const;
    String get_last_error() const;

    // -------------------------------------------------------------------------
    // Generic Command Execution (Supports ANY Redis / Module Command)
    // -------------------------------------------------------------------------
    Ref<RedisResult> command(const Array &p_args);
    Ref<RedisFuture> command_async(const Array &p_args);

    // -------------------------------------------------------------------------
    // Pipeline & Transactions
    // -------------------------------------------------------------------------
    Ref<RedisPipeline> create_pipeline(bool p_transactional = false);

    // -------------------------------------------------------------------------
    // Strings & Key-Value
    // -------------------------------------------------------------------------
    Ref<RedisResult> set_value(const String &p_key, const Variant &p_value, int64_t p_ttl_seconds = 0);
    Ref<RedisResult> set_nx(const String &p_key, const Variant &p_value, int64_t p_ttl_seconds = 0);
    Ref<RedisResult> get_value(const String &p_key);
    Ref<RedisResult> mset(const Dictionary &p_pairs);
    Ref<RedisResult> mget(const PackedStringArray &p_keys);
    Ref<RedisResult> append_value(const String &p_key, const String &p_value);
    Ref<RedisResult> incr(const String &p_key);
    Ref<RedisResult> incr_by(const String &p_key, int64_t p_amount);
    Ref<RedisResult> incr_by_float(const String &p_key, double p_amount);
    Ref<RedisResult> decr(const String &p_key);
    Ref<RedisResult> decr_by(const String &p_key, int64_t p_amount);

    // Binary & JSON Convenience Helpers (GDScript-first!)
    Ref<RedisResult> set_bytes(const String &p_key, const PackedByteArray &p_bytes, int64_t p_ttl_seconds = 0);
    PackedByteArray get_bytes(const String &p_key);
    Ref<RedisResult> set_json(const String &p_key, const Variant &p_data, int64_t p_ttl_seconds = 0);
    Variant get_json(const String &p_key, const Variant &p_default = Variant());

    // -------------------------------------------------------------------------
    // Key Management
    // -------------------------------------------------------------------------
    Ref<RedisResult> del_key(const String &p_key);
    Ref<RedisResult> del_keys(const PackedStringArray &p_keys);
    bool exists(const String &p_key);
    Ref<RedisResult> expire(const String &p_key, int64_t p_seconds);
    Ref<RedisResult> pexpire(const String &p_key, int64_t p_milliseconds);
    Ref<RedisResult> ttl(const String &p_key);
    Ref<RedisResult> pttl(const String &p_key);
    Ref<RedisResult> persist(const String &p_key);
    Ref<RedisResult> rename_key(const String &p_old_key, const String &p_new_key);
    Ref<RedisResult> key_type(const String &p_key);
    Ref<RedisResult> keys(const String &p_pattern = "*");
    Ref<RedisResult> scan(int64_t p_cursor = 0, const String &p_match = "", int64_t p_count = 100);

    // -------------------------------------------------------------------------
    // Hashes
    // -------------------------------------------------------------------------
    Ref<RedisResult> hset(const String &p_key, const String &p_field, const Variant &p_value);
    Ref<RedisResult> hset_dict(const String &p_key, const Dictionary &p_fields);
    Ref<RedisResult> hget(const String &p_key, const String &p_field);
    Ref<RedisResult> hgetall(const String &p_key);
    Ref<RedisResult> hdel(const String &p_key, const PackedStringArray &p_fields);
    bool hexists(const String &p_key, const String &p_field);
    Ref<RedisResult> hkeys(const String &p_key);
    Ref<RedisResult> hvals(const String &p_key);
    Ref<RedisResult> hlen(const String &p_key);
    Ref<RedisResult> hincrby(const String &p_key, const String &p_field, int64_t p_amount);

    // -------------------------------------------------------------------------
    // Lists
    // -------------------------------------------------------------------------
    Ref<RedisResult> lpush(const String &p_key, const Variant &p_value);
    Ref<RedisResult> rpush(const String &p_key, const Variant &p_value);
    Ref<RedisResult> lpop(const String &p_key);
    Ref<RedisResult> rpop(const String &p_key);
    Ref<RedisResult> lrange(const String &p_key, int64_t p_start = 0, int64_t p_stop = -1);
    Ref<RedisResult> llen(const String &p_key);
    Ref<RedisResult> ltrim(const String &p_key, int64_t p_start, int64_t p_stop);

    // -------------------------------------------------------------------------
    // Sets
    // -------------------------------------------------------------------------
    Ref<RedisResult> sadd(const String &p_key, const Variant &p_member);
    Ref<RedisResult> srem(const String &p_key, const Variant &p_member);
    Ref<RedisResult> smembers(const String &p_key);
    bool sismember(const String &p_key, const Variant &p_member);
    Ref<RedisResult> scard(const String &p_key);
    Ref<RedisResult> spop(const String &p_key);

    // -------------------------------------------------------------------------
    // Sorted Sets (Leaderboards, Matchmaking, Timers)
    // -------------------------------------------------------------------------
    Ref<RedisResult> zadd(const String &p_key, double p_score, const String &p_member);
    Ref<RedisResult> zrem(const String &p_key, const String &p_member);
    Ref<RedisResult> zscore(const String &p_key, const String &p_member);
    Ref<RedisResult> zincrby(const String &p_key, double p_increment, const String &p_member);
    Ref<RedisResult> zrank(const String &p_key, const String &p_member);
    Ref<RedisResult> zrevrank(const String &p_key, const String &p_member);
    Ref<RedisResult> zrange(const String &p_key, int64_t p_start = 0, int64_t p_stop = -1, bool p_with_scores = false);
    Ref<RedisResult> zrevrange(const String &p_key, int64_t p_start = 0, int64_t p_stop = -1, bool p_with_scores = false);
    Ref<RedisResult> zcard(const String &p_key);

    // -------------------------------------------------------------------------
    // Pub/Sub Publishing
    // -------------------------------------------------------------------------
    Ref<RedisResult> publish(const String &p_channel, const Variant &p_message);

    // -------------------------------------------------------------------------
    // Server & Database Utilities
    // -------------------------------------------------------------------------
    Ref<RedisResult> ping(const String &p_message = "");
    Ref<RedisResult> select_db(int p_db);
    Ref<RedisResult> db_size();
    Ref<RedisResult> flush_db(bool p_async = false);
    Ref<RedisResult> info(const String &p_section = "");

    // -------------------------------------------------------------------------
    // Async Convenience Wrappers (Awaitable via RedisFuture.completed)
    // -------------------------------------------------------------------------
    Ref<RedisFuture> get_value_async(const String &p_key);
    Ref<RedisFuture> set_value_async(const String &p_key, const Variant &p_value, int64_t p_ttl_seconds = 0);
    Ref<RedisFuture> set_json_async(const String &p_key, const Variant &p_data, int64_t p_ttl_seconds = 0);
    Ref<RedisFuture> del_key_async(const String &p_key);
    Ref<RedisFuture> hgetall_async(const String &p_key);
    Ref<RedisFuture> zrevrange_async(const String &p_key, int64_t p_start = 0, int64_t p_stop = -1, bool p_with_scores = true);
    Ref<RedisFuture> publish_async(const String &p_channel, const Variant &p_message);
};

} // namespace godot

#endif // GODOT_REDIS_CLIENT_H
