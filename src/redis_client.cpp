#include "redis_client.h"

#include "redis_pipeline.h"

#include <godot_cpp/classes/json.hpp>
#include <godot_cpp/core/class_db.hpp>

#include <cstring>

namespace godot {

RedisClient::~RedisClient() {
    _stop_worker();
    std::lock_guard<std::mutex> lock(ctx_mutex_);
    _disconnect_locked();
}

void RedisClient::_bind_methods() {
    // Signals
    ADD_SIGNAL(MethodInfo("connected"));
    ADD_SIGNAL(MethodInfo("disconnected"));
    ADD_SIGNAL(MethodInfo("error_occurred", PropertyInfo(Variant::STRING, "message")));

    // Connection management
    ClassDB::bind_method(
            D_METHOD("connect_to_host", "host", "port", "password", "db", "username", "timeout_ms"),
            &RedisClient::connect_to_host,
            DEFVAL("127.0.0.1"),
            DEFVAL(6379),
            DEFVAL(""),
            DEFVAL(0),
            DEFVAL(""),
            DEFVAL(5000));
    ClassDB::bind_method(D_METHOD("connect_url", "url", "timeout_ms"), &RedisClient::connect_url, DEFVAL(5000));
    ClassDB::bind_method(D_METHOD("disconnect_from_host"), &RedisClient::disconnect_from_host);
    ClassDB::bind_method(D_METHOD("is_connected_to_server"), &RedisClient::is_connected_to_server);
    ClassDB::bind_method(D_METHOD("reconnect"), &RedisClient::reconnect);

    ClassDB::bind_method(D_METHOD("set_auto_reconnect", "enabled"), &RedisClient::set_auto_reconnect);
    ClassDB::bind_method(D_METHOD("get_auto_reconnect"), &RedisClient::get_auto_reconnect);
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_reconnect"), "set_auto_reconnect", "get_auto_reconnect");

    ClassDB::bind_method(D_METHOD("set_command_timeout_ms", "timeout_ms"), &RedisClient::set_command_timeout_ms);
    ClassDB::bind_method(D_METHOD("get_command_timeout_ms"), &RedisClient::get_command_timeout_ms);
    ADD_PROPERTY(PropertyInfo(Variant::INT, "command_timeout_ms"), "set_command_timeout_ms", "get_command_timeout_ms");

    ClassDB::bind_method(D_METHOD("get_last_error"), &RedisClient::get_last_error);

    // Generic command
    ClassDB::bind_method(D_METHOD("command", "args"), &RedisClient::command);
    ClassDB::bind_method(D_METHOD("command_async", "args"), &RedisClient::command_async);

    // Pipeline
    ClassDB::bind_method(D_METHOD("create_pipeline", "transactional"), &RedisClient::create_pipeline, DEFVAL(false));

    // Strings
    ClassDB::bind_method(D_METHOD("set_value", "key", "value", "ttl_seconds"), &RedisClient::set_value, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("set_nx", "key", "value", "ttl_seconds"), &RedisClient::set_nx, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("get_value", "key"), &RedisClient::get_value);
    ClassDB::bind_method(D_METHOD("mset", "pairs"), &RedisClient::mset);
    ClassDB::bind_method(D_METHOD("mget", "keys"), &RedisClient::mget);
    ClassDB::bind_method(D_METHOD("append_value", "key", "value"), &RedisClient::append_value);
    ClassDB::bind_method(D_METHOD("incr", "key"), &RedisClient::incr);
    ClassDB::bind_method(D_METHOD("incr_by", "key", "amount"), &RedisClient::incr_by);
    ClassDB::bind_method(D_METHOD("incr_by_float", "key", "amount"), &RedisClient::incr_by_float);
    ClassDB::bind_method(D_METHOD("decr", "key"), &RedisClient::decr);
    ClassDB::bind_method(D_METHOD("decr_by", "key", "amount"), &RedisClient::decr_by);

    // Binary & JSON helpers
    ClassDB::bind_method(D_METHOD("set_bytes", "key", "bytes", "ttl_seconds"), &RedisClient::set_bytes, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("get_bytes", "key"), &RedisClient::get_bytes);
    ClassDB::bind_method(D_METHOD("set_json", "key", "data", "ttl_seconds"), &RedisClient::set_json, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("get_json", "key", "default_value"), &RedisClient::get_json, DEFVAL(Variant()));

    // Keys
    ClassDB::bind_method(D_METHOD("del_key", "key"), &RedisClient::del_key);
    ClassDB::bind_method(D_METHOD("del_keys", "keys"), &RedisClient::del_keys);
    ClassDB::bind_method(D_METHOD("exists", "key"), &RedisClient::exists);
    ClassDB::bind_method(D_METHOD("expire", "key", "seconds"), &RedisClient::expire);
    ClassDB::bind_method(D_METHOD("pexpire", "key", "milliseconds"), &RedisClient::pexpire);
    ClassDB::bind_method(D_METHOD("ttl", "key"), &RedisClient::ttl);
    ClassDB::bind_method(D_METHOD("pttl", "key"), &RedisClient::pttl);
    ClassDB::bind_method(D_METHOD("persist", "key"), &RedisClient::persist);
    ClassDB::bind_method(D_METHOD("rename_key", "old_key", "new_key"), &RedisClient::rename_key);
    ClassDB::bind_method(D_METHOD("key_type", "key"), &RedisClient::key_type);
    ClassDB::bind_method(D_METHOD("keys", "pattern"), &RedisClient::keys, DEFVAL("*"));
    ClassDB::bind_method(D_METHOD("scan", "cursor", "match_pattern", "count"), &RedisClient::scan, DEFVAL(0), DEFVAL(""), DEFVAL(100));

    // Hashes
    ClassDB::bind_method(D_METHOD("hset", "key", "field", "value"), &RedisClient::hset);
    ClassDB::bind_method(D_METHOD("hset_dict", "key", "fields"), &RedisClient::hset_dict);
    ClassDB::bind_method(D_METHOD("hget", "key", "field"), &RedisClient::hget);
    ClassDB::bind_method(D_METHOD("hgetall", "key"), &RedisClient::hgetall);
    ClassDB::bind_method(D_METHOD("hdel", "key", "fields"), &RedisClient::hdel);
    ClassDB::bind_method(D_METHOD("hexists", "key", "field"), &RedisClient::hexists);
    ClassDB::bind_method(D_METHOD("hkeys", "key"), &RedisClient::hkeys);
    ClassDB::bind_method(D_METHOD("hvals", "key"), &RedisClient::hvals);
    ClassDB::bind_method(D_METHOD("hlen", "key"), &RedisClient::hlen);
    ClassDB::bind_method(D_METHOD("hincrby", "key", "field", "amount"), &RedisClient::hincrby);

    // Lists
    ClassDB::bind_method(D_METHOD("lpush", "key", "value"), &RedisClient::lpush);
    ClassDB::bind_method(D_METHOD("rpush", "key", "value"), &RedisClient::rpush);
    ClassDB::bind_method(D_METHOD("lpop", "key"), &RedisClient::lpop);
    ClassDB::bind_method(D_METHOD("rpop", "key"), &RedisClient::rpop);
    ClassDB::bind_method(D_METHOD("lrange", "key", "start", "stop"), &RedisClient::lrange, DEFVAL(0), DEFVAL(-1));
    ClassDB::bind_method(D_METHOD("llen", "key"), &RedisClient::llen);
    ClassDB::bind_method(D_METHOD("ltrim", "key", "start", "stop"), &RedisClient::ltrim);

    // Sets
    ClassDB::bind_method(D_METHOD("sadd", "key", "member"), &RedisClient::sadd);
    ClassDB::bind_method(D_METHOD("srem", "key", "member"), &RedisClient::srem);
    ClassDB::bind_method(D_METHOD("smembers", "key"), &RedisClient::smembers);
    ClassDB::bind_method(D_METHOD("sismember", "key", "member"), &RedisClient::sismember);
    ClassDB::bind_method(D_METHOD("scard", "key"), &RedisClient::scard);
    ClassDB::bind_method(D_METHOD("spop", "key"), &RedisClient::spop);

    // Sorted Sets
    ClassDB::bind_method(D_METHOD("zadd", "key", "score", "member"), &RedisClient::zadd);
    ClassDB::bind_method(D_METHOD("zrem", "key", "member"), &RedisClient::zrem);
    ClassDB::bind_method(D_METHOD("zscore", "key", "member"), &RedisClient::zscore);
    ClassDB::bind_method(D_METHOD("zincrby", "key", "increment", "member"), &RedisClient::zincrby);
    ClassDB::bind_method(D_METHOD("zrank", "key", "member"), &RedisClient::zrank);
    ClassDB::bind_method(D_METHOD("zrevrank", "key", "member"), &RedisClient::zrevrank);
    ClassDB::bind_method(D_METHOD("zrange", "key", "start", "stop", "with_scores"), &RedisClient::zrange, DEFVAL(0), DEFVAL(-1), DEFVAL(false));
    ClassDB::bind_method(D_METHOD("zrevrange", "key", "start", "stop", "with_scores"), &RedisClient::zrevrange, DEFVAL(0), DEFVAL(-1), DEFVAL(false));
    ClassDB::bind_method(D_METHOD("zcard", "key"), &RedisClient::zcard);

    // Pub/Sub publish
    ClassDB::bind_method(D_METHOD("publish", "channel", "message"), &RedisClient::publish);

    // Server / DB utilities
    ClassDB::bind_method(D_METHOD("ping", "message"), &RedisClient::ping, DEFVAL(""));
    ClassDB::bind_method(D_METHOD("select_db", "db"), &RedisClient::select_db);
    ClassDB::bind_method(D_METHOD("db_size"), &RedisClient::db_size);
    ClassDB::bind_method(D_METHOD("flush_db", "async"), &RedisClient::flush_db, DEFVAL(false));
    ClassDB::bind_method(D_METHOD("info", "section"), &RedisClient::info, DEFVAL(""));

    // Async convenience wrappers
    ClassDB::bind_method(D_METHOD("get_value_async", "key"), &RedisClient::get_value_async);
    ClassDB::bind_method(D_METHOD("set_value_async", "key", "value", "ttl_seconds"), &RedisClient::set_value_async, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("set_json_async", "key", "data", "ttl_seconds"), &RedisClient::set_json_async, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("del_key_async", "key"), &RedisClient::del_key_async);
    ClassDB::bind_method(D_METHOD("hgetall_async", "key"), &RedisClient::hgetall_async);
    ClassDB::bind_method(D_METHOD("zrevrange_async", "key", "start", "stop", "with_scores"), &RedisClient::zrevrange_async, DEFVAL(0), DEFVAL(-1), DEFVAL(true));
    ClassDB::bind_method(D_METHOD("publish_async", "channel", "message"), &RedisClient::publish_async);
}

// =============================================================================
// Worker Thread Management
// =============================================================================

void RedisClient::_ensure_worker_started() {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (!worker_running_) {
        worker_stop_ = false;
        worker_running_ = true;
        worker_thread_ = std::thread(&RedisClient::_worker_loop, this);
    }
}

void RedisClient::_stop_worker() {
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        if (!worker_running_) {
            return;
        }
        worker_stop_ = true;
    }
    queue_cv_.notify_all();
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
    std::lock_guard<std::mutex> lock(queue_mutex_);
    worker_running_ = false;
    while (!task_queue_.empty()) {
        AsyncTask task = std::move(task_queue_.front());
        task_queue_.pop();
        if (task.future.is_valid()) {
            task.future->resolve(RedisResult::make_error("RedisClient closed before async task executed."));
        }
    }
}

void RedisClient::_worker_loop() {
    while (true) {
        AsyncTask task;
        {
            std::unique_lock<std::mutex> lock(queue_mutex_);
            queue_cv_.wait(lock, [this]() { return worker_stop_ || !task_queue_.empty(); });
            if (worker_stop_ && task_queue_.empty()) {
                return;
            }
            task = std::move(task_queue_.front());
            task_queue_.pop();
        }

        if (!task.future.is_valid()) {
            continue;
        }

        if (task.is_pipeline) {
            Array results = execute_pipeline_raw(task.pipeline_args, task.transactional);
            task.future->resolve(RedisResult::make_ok(RedisResult::REPLY_ARRAY, results));
        } else {
            Ref<RedisResult> res = execute_raw(task.single_args);
            task.future->resolve(res);
        }
    }
}

void RedisClient::_set_last_error(const String &p_error) {
    last_error_ = p_error;
}

void RedisClient::_disconnect_locked() {
    if (ctx_ != nullptr) {
        redisFree(ctx_);
        ctx_ = nullptr;
    }
}

bool RedisClient::_reconnect_locked(String &r_error) {
    _disconnect_locked();
    ctx_ = redis_utils::create_connected_context(config_, r_error);
    if (ctx_ == nullptr) {
        _set_last_error(r_error);
        return false;
    }
    _set_last_error("");
    return true;
}

// =============================================================================
// Connection Management
// =============================================================================

bool RedisClient::connect_with_config(const RedisConnectionConfig &p_config) {
    String err;
    bool ok = false;
    {
        std::lock_guard<std::mutex> lock(ctx_mutex_);
        config_ = p_config;
        ok = _reconnect_locked(err);
    }

    if (ok) {
        call_deferred("emit_signal", "connected");
    } else {
        call_deferred("emit_signal", "error_occurred", err);
    }
    return ok;
}

bool RedisClient::connect_to_host(
        const String &p_host,
        int p_port,
        const String &p_password,
        int p_db,
        const String &p_username,
        int p_timeout_ms) {
    RedisConnectionConfig cfg;
    cfg.host = redis_utils::godot_string_to_utf8(p_host);
    cfg.port = p_port;
    cfg.password = redis_utils::godot_string_to_utf8(p_password);
    cfg.username = redis_utils::godot_string_to_utf8(p_username);
    cfg.db = p_db;
    cfg.connect_timeout_ms = p_timeout_ms;
    cfg.command_timeout_ms = p_timeout_ms;
    {
        std::lock_guard<std::mutex> lock(ctx_mutex_);
        cfg.auto_reconnect = config_.auto_reconnect;
    }
    return connect_with_config(cfg);
}

bool RedisClient::connect_url(const String &p_url, int p_timeout_ms) {
    RedisConnectionConfig cfg;
    cfg.connect_timeout_ms = p_timeout_ms;
    cfg.command_timeout_ms = p_timeout_ms;
    {
        std::lock_guard<std::mutex> lock(ctx_mutex_);
        cfg.auto_reconnect = config_.auto_reconnect;
    }

    String parse_err;
    if (!redis_utils::parse_redis_url(p_url, cfg, parse_err)) {
        {
            std::lock_guard<std::mutex> lock(ctx_mutex_);
            _set_last_error(parse_err);
        }
        call_deferred("emit_signal", "error_occurred", parse_err);
        return false;
    }

    return connect_with_config(cfg);
}

void RedisClient::disconnect_from_host() {
    _stop_worker();
    bool was_connected = false;
    {
        std::lock_guard<std::mutex> lock(ctx_mutex_);
        was_connected = (ctx_ != nullptr);
        _disconnect_locked();
    }
    if (was_connected) {
        call_deferred("emit_signal", "disconnected");
    }
}

bool RedisClient::is_connected_to_server() const {
    std::lock_guard<std::mutex> lock(ctx_mutex_);
    return ctx_ != nullptr && ctx_->err == 0;
}

bool RedisClient::reconnect() {
    String err;
    bool ok = false;
    {
        std::lock_guard<std::mutex> lock(ctx_mutex_);
        ok = _reconnect_locked(err);
    }
    if (ok) {
        call_deferred("emit_signal", "connected");
    } else {
        call_deferred("emit_signal", "error_occurred", err);
    }
    return ok;
}

void RedisClient::set_auto_reconnect(bool p_enabled) {
    std::lock_guard<std::mutex> lock(ctx_mutex_);
    config_.auto_reconnect = p_enabled;
}

bool RedisClient::get_auto_reconnect() const {
    std::lock_guard<std::mutex> lock(ctx_mutex_);
    return config_.auto_reconnect;
}

void RedisClient::set_command_timeout_ms(int p_timeout_ms) {
    std::lock_guard<std::mutex> lock(ctx_mutex_);
    config_.command_timeout_ms = p_timeout_ms;
    if (ctx_ != nullptr && p_timeout_ms > 0) {
        struct timeval tv = redis_utils::ms_to_timeval(p_timeout_ms);
        redisSetTimeout(ctx_, tv);
    }
}

int RedisClient::get_command_timeout_ms() const {
    std::lock_guard<std::mutex> lock(ctx_mutex_);
    return config_.command_timeout_ms;
}

String RedisClient::get_last_error() const {
    std::lock_guard<std::mutex> lock(ctx_mutex_);
    return last_error_;
}

// =============================================================================
// Core Command Execution
// =============================================================================

Ref<RedisResult> RedisClient::execute_raw(const std::vector<std::string> &p_args) {
    if (p_args.empty()) {
        return RedisResult::make_error("Cannot execute an empty Redis command.");
    }

    RedisArgvBuffer buf = redis_utils::build_argv_from_strings(p_args);
    String deferred_error;

    Ref<RedisResult> result;
    {
        std::lock_guard<std::mutex> lock(ctx_mutex_);

        if (ctx_ == nullptr || ctx_->err != 0) {
            if (config_.auto_reconnect) {
                String rec_err;
                if (!_reconnect_locked(rec_err)) {
                    deferred_error = rec_err;
                    result = RedisResult::make_error(String("Not connected (reconnect failed): ") + rec_err);
                }
            } else {
                result = RedisResult::make_error("Not connected to Redis server.");
            }
        }

        if (!result.is_valid()) {
            auto *reply = static_cast<redisReply *>(
                    redisCommandArgv(ctx_, buf.argc(), buf.argv.data(), buf.argvlen.data()));

            // Single automatic reconnect + retry on broken pipe / connection reset
            if ((reply == nullptr || ctx_->err != 0) && config_.auto_reconnect) {
                if (reply != nullptr) {
                    freeReplyObject(reply);
                    reply = nullptr;
                }
                String rec_err;
                if (_reconnect_locked(rec_err)) {
                    reply = static_cast<redisReply *>(
                            redisCommandArgv(ctx_, buf.argc(), buf.argv.data(), buf.argvlen.data()));
                } else {
                    deferred_error = rec_err;
                    result = RedisResult::make_error(String("Connection lost and reconnect failed: ") + rec_err);
                }
            }

            if (!result.is_valid()) {
                result = redis_utils::reply_to_result(reply, ctx_);
                if (reply != nullptr) {
                    freeReplyObject(reply);
                }
                if (result->has_error()) {
                    _set_last_error(result->get_error_message());
                }
            }
        }
    }

    if (!deferred_error.is_empty()) {
        call_deferred("emit_signal", "error_occurred", deferred_error);
    }
    return result;
}

Array RedisClient::execute_pipeline_raw(
        const std::vector<std::vector<std::string>> &p_commands,
        bool p_transactional) {
    Array results;
    if (p_commands.empty()) {
        return results;
    }

    std::lock_guard<std::mutex> lock(ctx_mutex_);

    if (ctx_ == nullptr || ctx_->err != 0) {
        if (config_.auto_reconnect) {
            String rec_err;
            if (!_reconnect_locked(rec_err)) {
                results.push_back(RedisResult::make_error(String("Pipeline failed (reconnect failed): ") + rec_err));
                return results;
            }
        } else {
            results.push_back(RedisResult::make_error("Pipeline failed: not connected to Redis server."));
            return results;
        }
    }

    std::vector<std::vector<std::string>> wire_commands;
    wire_commands.reserve(p_commands.size() + (p_transactional ? 2 : 0));
    if (p_transactional) {
        wire_commands.push_back({ "MULTI" });
    }
    for (const auto &cmd : p_commands) {
        wire_commands.push_back(cmd);
    }
    if (p_transactional) {
        wire_commands.push_back({ "EXEC" });
    }

    for (const auto &cmd : wire_commands) {
        RedisArgvBuffer buf = redis_utils::build_argv_from_strings(cmd);
        if (redisAppendCommandArgv(ctx_, buf.argc(), buf.argv.data(), buf.argvlen.data()) != REDIS_OK) {
            String err = redis_utils::utf8_to_godot_string(ctx_->errstr, std::strlen(ctx_->errstr));
            _set_last_error(err);
            results.push_back(RedisResult::make_error(err));
            return results;
        }
    }

    if (p_transactional) {
        // Read MULTI reply + each QUEUED reply, then unpack EXEC array reply
        for (size_t i = 0; i + 1 < wire_commands.size(); ++i) {
            void *raw_reply = nullptr;
            int status = redisGetReply(ctx_, &raw_reply);
            auto *reply = static_cast<redisReply *>(raw_reply);
            if (status != REDIS_OK || reply == nullptr) {
                Ref<RedisResult> err_res = redis_utils::reply_to_result(reply, ctx_);
                if (reply != nullptr) {
                    freeReplyObject(reply);
                }
                _set_last_error(err_res->get_error_message());
                results.push_back(err_res);
                return results;
            }
            if (reply->type == REDIS_REPLY_ERROR) {
                Ref<RedisResult> err_res = redis_utils::reply_to_result(reply, ctx_);
                freeReplyObject(reply);
                _set_last_error(err_res->get_error_message());
                results.push_back(err_res);
                return results;
            }
            freeReplyObject(reply);
        }

        // Read final EXEC reply
        void *exec_raw = nullptr;
        int exec_status = redisGetReply(ctx_, &exec_raw);
        auto *exec_reply = static_cast<redisReply *>(exec_raw);
        if (exec_status != REDIS_OK || exec_reply == nullptr) {
            Ref<RedisResult> err_res = redis_utils::reply_to_result(exec_reply, ctx_);
            if (exec_reply != nullptr) {
                freeReplyObject(exec_reply);
            }
            _set_last_error(err_res->get_error_message());
            results.push_back(err_res);
            return results;
        }

        if (exec_reply->type == REDIS_REPLY_ARRAY) {
            results.resize(static_cast<int64_t>(exec_reply->elements));
            for (size_t i = 0; i < exec_reply->elements; ++i) {
                results[static_cast<int64_t>(i)] = redis_utils::reply_to_result(exec_reply->element[i], ctx_);
            }
        } else {
            // Aborted transaction (NIL) or ERROR
            results.push_back(redis_utils::reply_to_result(exec_reply, ctx_));
        }
        freeReplyObject(exec_reply);
        return results;
    }

    // Non-transactional pipeline: read one reply per command
    results.resize(static_cast<int64_t>(wire_commands.size()));
    for (size_t i = 0; i < wire_commands.size(); ++i) {
        void *raw_reply = nullptr;
        int status = redisGetReply(ctx_, &raw_reply);
        auto *reply = static_cast<redisReply *>(raw_reply);
        Ref<RedisResult> res = (status == REDIS_OK)
                ? redis_utils::reply_to_result(reply, ctx_)
                : redis_utils::reply_to_result(nullptr, ctx_);
        if (reply != nullptr) {
            freeReplyObject(reply);
        }
        results[static_cast<int64_t>(i)] = res;
    }
    return results;
}

Ref<RedisFuture> RedisClient::enqueue_raw_async(std::vector<std::string> p_args) {
    _ensure_worker_started();
    Ref<RedisFuture> future;
    future.instantiate();

    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        AsyncTask task;
        task.is_pipeline = false;
        task.single_args = std::move(p_args);
        task.future = future;
        task_queue_.push(std::move(task));
    }
    queue_cv_.notify_one();
    return future;
}

Ref<RedisFuture> RedisClient::enqueue_pipeline_async(
        std::vector<std::vector<std::string>> p_commands,
        bool p_transactional) {
    _ensure_worker_started();
    Ref<RedisFuture> future;
    future.instantiate();

    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        AsyncTask task;
        task.is_pipeline = true;
        task.transactional = p_transactional;
        task.pipeline_args = std::move(p_commands);
        task.future = future;
        task_queue_.push(std::move(task));
    }
    queue_cv_.notify_one();
    return future;
}

Ref<RedisResult> RedisClient::command(const Array &p_args) {
    return execute_raw(redis_utils::array_to_binary_args(p_args));
}

Ref<RedisFuture> RedisClient::command_async(const Array &p_args) {
    return enqueue_raw_async(redis_utils::array_to_binary_args(p_args));
}

Ref<RedisPipeline> RedisClient::create_pipeline(bool p_transactional) {
    Ref<RedisPipeline> pipe;
    pipe.instantiate();
    pipe->bind_client(Ref<RedisClient>(this), p_transactional);
    return pipe;
}

// =============================================================================
// Strings & Key-Value
// =============================================================================

Ref<RedisResult> RedisClient::set_value(const String &p_key, const Variant &p_value, int64_t p_ttl_seconds) {
    Array args;
    args.push_back("SET");
    args.push_back(p_key);
    args.push_back(p_value);
    if (p_ttl_seconds > 0) {
        args.push_back("EX");
        args.push_back(p_ttl_seconds);
    }
    return command(args);
}

Ref<RedisResult> RedisClient::set_nx(const String &p_key, const Variant &p_value, int64_t p_ttl_seconds) {
    Array args;
    args.push_back("SET");
    args.push_back(p_key);
    args.push_back(p_value);
    if (p_ttl_seconds > 0) {
        args.push_back("EX");
        args.push_back(p_ttl_seconds);
    }
    args.push_back("NX");
    return command(args);
}

Ref<RedisResult> RedisClient::get_value(const String &p_key) {
    Array args;
    args.push_back("GET");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::mset(const Dictionary &p_pairs) {
    if (p_pairs.is_empty()) {
        return RedisResult::make_error("MSET requires at least one key-value pair.");
    }
    Array args;
    args.push_back("MSET");
    Array keys_arr = p_pairs.keys();
    for (int64_t i = 0; i < keys_arr.size(); ++i) {
        Variant k = keys_arr[i];
        args.push_back(k);
        args.push_back(p_pairs[k]);
    }
    return command(args);
}

Ref<RedisResult> RedisClient::mget(const PackedStringArray &p_keys) {
    if (p_keys.is_empty()) {
        return RedisResult::make_ok(RedisResult::REPLY_ARRAY, Array());
    }
    Array args;
    args.push_back("MGET");
    for (int64_t i = 0; i < p_keys.size(); ++i) {
        args.push_back(p_keys[i]);
    }
    return command(args);
}

Ref<RedisResult> RedisClient::append_value(const String &p_key, const String &p_value) {
    Array args;
    args.push_back("APPEND");
    args.push_back(p_key);
    args.push_back(p_value);
    return command(args);
}

Ref<RedisResult> RedisClient::incr(const String &p_key) {
    Array args;
    args.push_back("INCR");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::incr_by(const String &p_key, int64_t p_amount) {
    Array args;
    args.push_back("INCRBY");
    args.push_back(p_key);
    args.push_back(p_amount);
    return command(args);
}

Ref<RedisResult> RedisClient::incr_by_float(const String &p_key, double p_amount) {
    Array args;
    args.push_back("INCRBYFLOAT");
    args.push_back(p_key);
    args.push_back(p_amount);
    return command(args);
}

Ref<RedisResult> RedisClient::decr(const String &p_key) {
    Array args;
    args.push_back("DECR");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::decr_by(const String &p_key, int64_t p_amount) {
    Array args;
    args.push_back("DECRBY");
    args.push_back(p_key);
    args.push_back(p_amount);
    return command(args);
}

// =============================================================================
// Binary & JSON Convenience Helpers
// =============================================================================

Ref<RedisResult> RedisClient::set_bytes(const String &p_key, const PackedByteArray &p_bytes, int64_t p_ttl_seconds) {
    Array args;
    args.push_back("SET");
    args.push_back(p_key);
    args.push_back(p_bytes);
    if (p_ttl_seconds > 0) {
        args.push_back("EX");
        args.push_back(p_ttl_seconds);
    }
    return command(args);
}

PackedByteArray RedisClient::get_bytes(const String &p_key) {
    Ref<RedisResult> res = get_value(p_key);
    if (!res.is_valid() || !res->is_ok() || res->is_nil()) {
        return PackedByteArray();
    }
    return res->get_raw_bytes();
}

Ref<RedisResult> RedisClient::set_json(const String &p_key, const Variant &p_data, int64_t p_ttl_seconds) {
    String json_str = JSON::stringify(p_data);
    return set_value(p_key, json_str, p_ttl_seconds);
}

Variant RedisClient::get_json(const String &p_key, const Variant &p_default) {
    Ref<RedisResult> res = get_value(p_key);
    if (!res.is_valid() || !res->is_ok() || res->is_nil()) {
        return p_default;
    }
    Variant parsed = JSON::parse_string(res->as_string());
    if (parsed.get_type() == Variant::NIL) {
        return p_default;
    }
    return parsed;
}

// =============================================================================
// Key Management
// =============================================================================

Ref<RedisResult> RedisClient::del_key(const String &p_key) {
    Array args;
    args.push_back("DEL");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::del_keys(const PackedStringArray &p_keys) {
    if (p_keys.is_empty()) {
        return RedisResult::make_ok(RedisResult::REPLY_INTEGER, int64_t(0));
    }
    Array args;
    args.push_back("DEL");
    for (int64_t i = 0; i < p_keys.size(); ++i) {
        args.push_back(p_keys[i]);
    }
    return command(args);
}

bool RedisClient::exists(const String &p_key) {
    Array args;
    args.push_back("EXISTS");
    args.push_back(p_key);
    Ref<RedisResult> res = command(args);
    return res.is_valid() && res->is_ok() && res->as_int(0) > 0;
}

Ref<RedisResult> RedisClient::expire(const String &p_key, int64_t p_seconds) {
    Array args;
    args.push_back("EXPIRE");
    args.push_back(p_key);
    args.push_back(p_seconds);
    return command(args);
}

Ref<RedisResult> RedisClient::pexpire(const String &p_key, int64_t p_milliseconds) {
    Array args;
    args.push_back("PEXPIRE");
    args.push_back(p_key);
    args.push_back(p_milliseconds);
    return command(args);
}

Ref<RedisResult> RedisClient::ttl(const String &p_key) {
    Array args;
    args.push_back("TTL");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::pttl(const String &p_key) {
    Array args;
    args.push_back("PTTL");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::persist(const String &p_key) {
    Array args;
    args.push_back("PERSIST");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::rename_key(const String &p_old_key, const String &p_new_key) {
    Array args;
    args.push_back("RENAME");
    args.push_back(p_old_key);
    args.push_back(p_new_key);
    return command(args);
}

Ref<RedisResult> RedisClient::key_type(const String &p_key) {
    Array args;
    args.push_back("TYPE");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::keys(const String &p_pattern) {
    Array args;
    args.push_back("KEYS");
    args.push_back(p_pattern);
    return command(args);
}

Ref<RedisResult> RedisClient::scan(int64_t p_cursor, const String &p_match, int64_t p_count) {
    Array args;
    args.push_back("SCAN");
    args.push_back(p_cursor);
    if (!p_match.is_empty()) {
        args.push_back("MATCH");
        args.push_back(p_match);
    }
    if (p_count > 0) {
        args.push_back("COUNT");
        args.push_back(p_count);
    }
    return command(args);
}

// =============================================================================
// Hashes
// =============================================================================

Ref<RedisResult> RedisClient::hset(const String &p_key, const String &p_field, const Variant &p_value) {
    Array args;
    args.push_back("HSET");
    args.push_back(p_key);
    args.push_back(p_field);
    args.push_back(p_value);
    return command(args);
}

Ref<RedisResult> RedisClient::hset_dict(const String &p_key, const Dictionary &p_fields) {
    if (p_fields.is_empty()) {
        return RedisResult::make_error("HSET requires at least one field-value pair.");
    }
    Array args;
    args.push_back("HSET");
    args.push_back(p_key);
    Array field_names = p_fields.keys();
    for (int64_t i = 0; i < field_names.size(); ++i) {
        Variant f = field_names[i];
        args.push_back(f);
        args.push_back(p_fields[f]);
    }
    return command(args);
}

Ref<RedisResult> RedisClient::hget(const String &p_key, const String &p_field) {
    Array args;
    args.push_back("HGET");
    args.push_back(p_key);
    args.push_back(p_field);
    return command(args);
}

Ref<RedisResult> RedisClient::hgetall(const String &p_key) {
    Array args;
    args.push_back("HGETALL");
    args.push_back(p_key);
    Ref<RedisResult> res = command(args);
    if (res.is_valid() && res->is_ok() && res->get_type() == RedisResult::REPLY_ARRAY) {
        // Automatically expose as Dictionary for GDScript ergonomics
        Dictionary dict = res->as_dict();
        return RedisResult::make_ok(RedisResult::REPLY_MAP, dict);
    }
    return res;
}

Ref<RedisResult> RedisClient::hdel(const String &p_key, const PackedStringArray &p_fields) {
    if (p_fields.is_empty()) {
        return RedisResult::make_ok(RedisResult::REPLY_INTEGER, int64_t(0));
    }
    Array args;
    args.push_back("HDEL");
    args.push_back(p_key);
    for (int64_t i = 0; i < p_fields.size(); ++i) {
        args.push_back(p_fields[i]);
    }
    return command(args);
}

bool RedisClient::hexists(const String &p_key, const String &p_field) {
    Array args;
    args.push_back("HEXISTS");
    args.push_back(p_key);
    args.push_back(p_field);
    Ref<RedisResult> res = command(args);
    return res.is_valid() && res->is_ok() && res->as_int(0) > 0;
}

Ref<RedisResult> RedisClient::hkeys(const String &p_key) {
    Array args;
    args.push_back("HKEYS");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::hvals(const String &p_key) {
    Array args;
    args.push_back("HVALS");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::hlen(const String &p_key) {
    Array args;
    args.push_back("HLEN");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::hincrby(const String &p_key, const String &p_field, int64_t p_amount) {
    Array args;
    args.push_back("HINCRBY");
    args.push_back(p_key);
    args.push_back(p_field);
    args.push_back(p_amount);
    return command(args);
}

// =============================================================================
// Lists
// =============================================================================

Ref<RedisResult> RedisClient::lpush(const String &p_key, const Variant &p_value) {
    Array args;
    args.push_back("LPUSH");
    args.push_back(p_key);
    args.push_back(p_value);
    return command(args);
}

Ref<RedisResult> RedisClient::rpush(const String &p_key, const Variant &p_value) {
    Array args;
    args.push_back("RPUSH");
    args.push_back(p_key);
    args.push_back(p_value);
    return command(args);
}

Ref<RedisResult> RedisClient::lpop(const String &p_key) {
    Array args;
    args.push_back("LPOP");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::rpop(const String &p_key) {
    Array args;
    args.push_back("RPOP");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::lrange(const String &p_key, int64_t p_start, int64_t p_stop) {
    Array args;
    args.push_back("LRANGE");
    args.push_back(p_key);
    args.push_back(p_start);
    args.push_back(p_stop);
    return command(args);
}

Ref<RedisResult> RedisClient::llen(const String &p_key) {
    Array args;
    args.push_back("LLEN");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::ltrim(const String &p_key, int64_t p_start, int64_t p_stop) {
    Array args;
    args.push_back("LTRIM");
    args.push_back(p_key);
    args.push_back(p_start);
    args.push_back(p_stop);
    return command(args);
}

// =============================================================================
// Sets
// =============================================================================

Ref<RedisResult> RedisClient::sadd(const String &p_key, const Variant &p_member) {
    Array args;
    args.push_back("SADD");
    args.push_back(p_key);
    args.push_back(p_member);
    return command(args);
}

Ref<RedisResult> RedisClient::srem(const String &p_key, const Variant &p_member) {
    Array args;
    args.push_back("SREM");
    args.push_back(p_key);
    args.push_back(p_member);
    return command(args);
}

Ref<RedisResult> RedisClient::smembers(const String &p_key) {
    Array args;
    args.push_back("SMEMBERS");
    args.push_back(p_key);
    return command(args);
}

bool RedisClient::sismember(const String &p_key, const Variant &p_member) {
    Array args;
    args.push_back("SISMEMBER");
    args.push_back(p_key);
    args.push_back(p_member);
    Ref<RedisResult> res = command(args);
    return res.is_valid() && res->is_ok() && res->as_int(0) > 0;
}

Ref<RedisResult> RedisClient::scard(const String &p_key) {
    Array args;
    args.push_back("SCARD");
    args.push_back(p_key);
    return command(args);
}

Ref<RedisResult> RedisClient::spop(const String &p_key) {
    Array args;
    args.push_back("SPOP");
    args.push_back(p_key);
    return command(args);
}

// =============================================================================
// Sorted Sets
// =============================================================================

Ref<RedisResult> RedisClient::zadd(const String &p_key, double p_score, const String &p_member) {
    Array args;
    args.push_back("ZADD");
    args.push_back(p_key);
    args.push_back(p_score);
    args.push_back(p_member);
    return command(args);
}

Ref<RedisResult> RedisClient::zrem(const String &p_key, const String &p_member) {
    Array args;
    args.push_back("ZREM");
    args.push_back(p_key);
    args.push_back(p_member);
    return command(args);
}

Ref<RedisResult> RedisClient::zscore(const String &p_key, const String &p_member) {
    Array args;
    args.push_back("ZSCORE");
    args.push_back(p_key);
    args.push_back(p_member);
    return command(args);
}

Ref<RedisResult> RedisClient::zincrby(const String &p_key, double p_increment, const String &p_member) {
    Array args;
    args.push_back("ZINCRBY");
    args.push_back(p_key);
    args.push_back(p_increment);
    args.push_back(p_member);
    return command(args);
}

Ref<RedisResult> RedisClient::zrank(const String &p_key, const String &p_member) {
    Array args;
    args.push_back("ZRANK");
    args.push_back(p_key);
    args.push_back(p_member);
    return command(args);
}

Ref<RedisResult> RedisClient::zrevrank(const String &p_key, const String &p_member) {
    Array args;
    args.push_back("ZREVRANK");
    args.push_back(p_key);
    args.push_back(p_member);
    return command(args);
}

Ref<RedisResult> RedisClient::zrange(const String &p_key, int64_t p_start, int64_t p_stop, bool p_with_scores) {
    Array args;
    args.push_back("ZRANGE");
    args.push_back(p_key);
    args.push_back(p_start);
    args.push_back(p_stop);
    if (p_with_scores) {
        args.push_back("WITHSCORES");
    }
    return command(args);
}

Ref<RedisResult> RedisClient::zrevrange(const String &p_key, int64_t p_start, int64_t p_stop, bool p_with_scores) {
    Array args;
    args.push_back("ZREVRANGE");
    args.push_back(p_key);
    args.push_back(p_start);
    args.push_back(p_stop);
    if (p_with_scores) {
        args.push_back("WITHSCORES");
    }
    return command(args);
}

Ref<RedisResult> RedisClient::zcard(const String &p_key) {
    Array args;
    args.push_back("ZCARD");
    args.push_back(p_key);
    return command(args);
}

// =============================================================================
// Pub/Sub & Server Utilities
// =============================================================================

Ref<RedisResult> RedisClient::publish(const String &p_channel, const Variant &p_message) {
    Array args;
    args.push_back("PUBLISH");
    args.push_back(p_channel);
    args.push_back(p_message);
    return command(args);
}

Ref<RedisResult> RedisClient::ping(const String &p_message) {
    Array args;
    args.push_back("PING");
    if (!p_message.is_empty()) {
        args.push_back(p_message);
    }
    return command(args);
}

Ref<RedisResult> RedisClient::select_db(int p_db) {
    Array args;
    args.push_back("SELECT");
    args.push_back(p_db);
    Ref<RedisResult> res = command(args);
    if (res.is_valid() && res->is_ok()) {
        std::lock_guard<std::mutex> lock(ctx_mutex_);
        config_.db = p_db;
    }
    return res;
}

Ref<RedisResult> RedisClient::db_size() {
    Array args;
    args.push_back("DBSIZE");
    return command(args);
}

Ref<RedisResult> RedisClient::flush_db(bool p_async) {
    Array args;
    args.push_back("FLUSHDB");
    if (p_async) {
        args.push_back("ASYNC");
    }
    return command(args);
}

Ref<RedisResult> RedisClient::info(const String &p_section) {
    Array args;
    args.push_back("INFO");
    if (!p_section.is_empty()) {
        args.push_back(p_section);
    }
    return command(args);
}

// =============================================================================
// Async Convenience Wrappers
// =============================================================================

Ref<RedisFuture> RedisClient::get_value_async(const String &p_key) {
    Array args;
    args.push_back("GET");
    args.push_back(p_key);
    return command_async(args);
}

Ref<RedisFuture> RedisClient::set_value_async(const String &p_key, const Variant &p_value, int64_t p_ttl_seconds) {
    Array args;
    args.push_back("SET");
    args.push_back(p_key);
    args.push_back(p_value);
    if (p_ttl_seconds > 0) {
        args.push_back("EX");
        args.push_back(p_ttl_seconds);
    }
    return command_async(args);
}

Ref<RedisFuture> RedisClient::set_json_async(const String &p_key, const Variant &p_data, int64_t p_ttl_seconds) {
    return set_value_async(p_key, JSON::stringify(p_data), p_ttl_seconds);
}

Ref<RedisFuture> RedisClient::del_key_async(const String &p_key) {
    Array args;
    args.push_back("DEL");
    args.push_back(p_key);
    return command_async(args);
}

Ref<RedisFuture> RedisClient::hgetall_async(const String &p_key) {
    Array args;
    args.push_back("HGETALL");
    args.push_back(p_key);
    return command_async(args);
}

Ref<RedisFuture> RedisClient::zrevrange_async(const String &p_key, int64_t p_start, int64_t p_stop, bool p_with_scores) {
    Array args;
    args.push_back("ZREVRANGE");
    args.push_back(p_key);
    args.push_back(p_start);
    args.push_back(p_stop);
    if (p_with_scores) {
        args.push_back("WITHSCORES");
    }
    return command_async(args);
}

Ref<RedisFuture> RedisClient::publish_async(const String &p_channel, const Variant &p_message) {
    Array args;
    args.push_back("PUBLISH");
    args.push_back(p_channel);
    args.push_back(p_message);
    return command_async(args);
}

} // namespace godot
