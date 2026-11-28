#include "redis_subscriber.h"

#include <godot_cpp/core/class_db.hpp>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <cerrno>
#include <sys/select.h>
#endif

#include <cstring>

namespace godot {

RedisSubscriber::~RedisSubscriber() {
    disconnect_from_host();
}

void RedisSubscriber::_bind_methods() {
    ADD_SIGNAL(MethodInfo("connected"));
    ADD_SIGNAL(MethodInfo("disconnected", PropertyInfo(Variant::STRING, "reason")));
    ADD_SIGNAL(MethodInfo("subscribed", PropertyInfo(Variant::STRING, "channel"), PropertyInfo(Variant::INT, "subscription_count")));
    ADD_SIGNAL(MethodInfo("unsubscribed", PropertyInfo(Variant::STRING, "channel"), PropertyInfo(Variant::INT, "subscription_count")));
    ADD_SIGNAL(MethodInfo("psubscribed", PropertyInfo(Variant::STRING, "pattern"), PropertyInfo(Variant::INT, "subscription_count")));
    ADD_SIGNAL(MethodInfo("punsubscribed", PropertyInfo(Variant::STRING, "pattern"), PropertyInfo(Variant::INT, "subscription_count")));
    ADD_SIGNAL(MethodInfo(
            "message_received",
            PropertyInfo(Variant::STRING, "channel"),
            PropertyInfo(Variant::STRING, "message"),
            PropertyInfo(Variant::PACKED_BYTE_ARRAY, "raw_bytes")));
    ADD_SIGNAL(MethodInfo(
            "pmessage_received",
            PropertyInfo(Variant::STRING, "pattern"),
            PropertyInfo(Variant::STRING, "channel"),
            PropertyInfo(Variant::STRING, "message"),
            PropertyInfo(Variant::PACKED_BYTE_ARRAY, "raw_bytes")));
    ADD_SIGNAL(MethodInfo("error_occurred", PropertyInfo(Variant::STRING, "message")));

    ClassDB::bind_method(
            D_METHOD("connect_to_host", "host", "port", "password", "db", "username", "timeout_ms"),
            &RedisSubscriber::connect_to_host,
            DEFVAL("127.0.0.1"),
            DEFVAL(6379),
            DEFVAL(""),
            DEFVAL(0),
            DEFVAL(""),
            DEFVAL(5000));
    ClassDB::bind_method(D_METHOD("connect_url", "url", "timeout_ms"), &RedisSubscriber::connect_url, DEFVAL(5000));
    ClassDB::bind_method(D_METHOD("disconnect_from_host"), &RedisSubscriber::disconnect_from_host);

    ClassDB::bind_method(D_METHOD("is_connected_to_server"), &RedisSubscriber::is_connected_to_server);
    ClassDB::bind_method(D_METHOD("is_listening"), &RedisSubscriber::is_listening);
    ClassDB::bind_method(D_METHOD("get_last_error"), &RedisSubscriber::get_last_error);

    ClassDB::bind_method(D_METHOD("subscribe", "channel"), &RedisSubscriber::subscribe);
    ClassDB::bind_method(D_METHOD("subscribe_many", "channels"), &RedisSubscriber::subscribe_many);
    ClassDB::bind_method(D_METHOD("unsubscribe", "channel"), &RedisSubscriber::unsubscribe);
    ClassDB::bind_method(D_METHOD("unsubscribe_all"), &RedisSubscriber::unsubscribe_all);

    ClassDB::bind_method(D_METHOD("psubscribe", "pattern"), &RedisSubscriber::psubscribe);
    ClassDB::bind_method(D_METHOD("psubscribe_many", "patterns"), &RedisSubscriber::psubscribe_many);
    ClassDB::bind_method(D_METHOD("punsubscribe", "pattern"), &RedisSubscriber::punsubscribe);
    ClassDB::bind_method(D_METHOD("punsubscribe_all"), &RedisSubscriber::punsubscribe_all);
}

bool RedisSubscriber::connect_to_host(
        const String &p_host,
        int p_port,
        const String &p_password,
        int p_db,
        const String &p_username,
        int p_timeout_ms) {
    disconnect_from_host();

    RedisConnectionConfig cfg;
    cfg.host = redis_utils::godot_string_to_utf8(p_host);
    cfg.port = p_port;
    cfg.password = redis_utils::godot_string_to_utf8(p_password);
    cfg.username = redis_utils::godot_string_to_utf8(p_username);
    cfg.db = p_db;
    cfg.connect_timeout_ms = p_timeout_ms;
    cfg.command_timeout_ms = p_timeout_ms;

    String err;
    redisContext *new_ctx = redis_utils::create_connected_context(cfg, err);
    if (new_ctx == nullptr) {
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            last_error_ = err;
        }
        call_deferred("emit_signal", "error_occurred", err);
        return false;
    }

    // Use short read timeout for responsive polling when TLS is enabled
    struct timeval poll_tv = redis_utils::ms_to_timeval(100);
    redisSetTimeout(new_ctx, poll_tv);

    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        config_ = cfg;
        ctx_ = new_ctx;
        last_error_ = "";
    }

    stop_requested_.store(false);
    connected_.store(true);
    listening_.store(true);
    listener_thread_ = std::thread(&RedisSubscriber::_listener_loop, this);

    call_deferred("emit_signal", "connected");
    return true;
}

bool RedisSubscriber::connect_url(const String &p_url, int p_timeout_ms) {
    disconnect_from_host();

    RedisConnectionConfig cfg;
    cfg.connect_timeout_ms = p_timeout_ms;
    cfg.command_timeout_ms = p_timeout_ms;

    String err;
    if (!redis_utils::parse_redis_url(p_url, cfg, err)) {
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            last_error_ = err;
        }
        call_deferred("emit_signal", "error_occurred", err);
        return false;
    }

    redisContext *new_ctx = redis_utils::create_connected_context(cfg, err);
    if (new_ctx == nullptr) {
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            last_error_ = err;
        }
        call_deferred("emit_signal", "error_occurred", err);
        return false;
    }

    struct timeval poll_tv = redis_utils::ms_to_timeval(100);
    redisSetTimeout(new_ctx, poll_tv);

    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        config_ = cfg;
        ctx_ = new_ctx;
        last_error_ = "";
    }

    stop_requested_.store(false);
    connected_.store(true);
    listening_.store(true);
    listener_thread_ = std::thread(&RedisSubscriber::_listener_loop, this);

    call_deferred("emit_signal", "connected");
    return true;
}

void RedisSubscriber::disconnect_from_host() {
    stop_requested_.store(true);
    if (listener_thread_.joinable()) {
        listener_thread_.join();
    }

    {
        std::lock_guard<std::mutex> lock(cmd_mutex_);
        while (!pending_commands_.empty()) {
            pending_commands_.pop();
        }
    }

    bool was_connected = connected_.exchange(false);
    listening_.store(false);

    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        if (ctx_ != nullptr) {
            redisFree(ctx_);
            ctx_ = nullptr;
        }
    }

    if (was_connected) {
        call_deferred("emit_signal", "disconnected", String("Closed by client."));
    }
}

bool RedisSubscriber::is_connected_to_server() const {
    return connected_.load();
}

bool RedisSubscriber::is_listening() const {
    return listening_.load();
}

String RedisSubscriber::get_last_error() const {
    std::lock_guard<std::mutex> lock(state_mutex_);
    return last_error_;
}

void RedisSubscriber::_enqueue_command(std::vector<std::string> p_cmd) {
    if (!connected_.load()) {
        call_deferred("emit_signal", "error_occurred", String("RedisSubscriber is not connected."));
        return;
    }
    std::lock_guard<std::mutex> lock(cmd_mutex_);
    pending_commands_.push(std::move(p_cmd));
}

void RedisSubscriber::subscribe(const String &p_channel) {
    _enqueue_command({ "SUBSCRIBE", redis_utils::godot_string_to_utf8(p_channel) });
}

void RedisSubscriber::subscribe_many(const PackedStringArray &p_channels) {
    if (p_channels.is_empty()) {
        return;
    }
    std::vector<std::string> cmd;
    cmd.reserve(static_cast<size_t>(p_channels.size()) + 1);
    cmd.emplace_back("SUBSCRIBE");
    for (int64_t i = 0; i < p_channels.size(); ++i) {
        cmd.push_back(redis_utils::godot_string_to_utf8(p_channels[i]));
    }
    _enqueue_command(std::move(cmd));
}

void RedisSubscriber::unsubscribe(const String &p_channel) {
    _enqueue_command({ "UNSUBSCRIBE", redis_utils::godot_string_to_utf8(p_channel) });
}

void RedisSubscriber::unsubscribe_all() {
    _enqueue_command({ "UNSUBSCRIBE" });
}

void RedisSubscriber::psubscribe(const String &p_pattern) {
    _enqueue_command({ "PSUBSCRIBE", redis_utils::godot_string_to_utf8(p_pattern) });
}

void RedisSubscriber::psubscribe_many(const PackedStringArray &p_patterns) {
    if (p_patterns.is_empty()) {
        return;
    }
    std::vector<std::string> cmd;
    cmd.reserve(static_cast<size_t>(p_patterns.size()) + 1);
    cmd.emplace_back("PSUBSCRIBE");
    for (int64_t i = 0; i < p_patterns.size(); ++i) {
        cmd.push_back(redis_utils::godot_string_to_utf8(p_patterns[i]));
    }
    _enqueue_command(std::move(cmd));
}

void RedisSubscriber::punsubscribe(const String &p_pattern) {
    _enqueue_command({ "PUNSUBSCRIBE", redis_utils::godot_string_to_utf8(p_pattern) });
}

void RedisSubscriber::punsubscribe_all() {
    _enqueue_command({ "PUNSUBSCRIBE" });
}

void RedisSubscriber::_handle_reply(const redisReply *p_reply) {
    if (p_reply == nullptr) {
        return;
    }
    if (p_reply->type == REDIS_REPLY_ERROR) {
        String err = redis_utils::utf8_to_godot_string(p_reply->str, p_reply->len);
        call_deferred("emit_signal", "error_occurred", err);
        return;
    }
    if (p_reply->type != REDIS_REPLY_ARRAY || p_reply->elements < 3) {
        return;
    }

    const redisReply *kind_reply = p_reply->element[0];
    if (kind_reply == nullptr || kind_reply->type != REDIS_REPLY_STRING) {
        return;
    }

    std::string kind(kind_reply->str, kind_reply->len);

    auto safe_str = [](const redisReply *r) -> String {
        if (r == nullptr || r->type != REDIS_REPLY_STRING) {
            return String();
        }
        return redis_utils::utf8_to_godot_string(r->str, r->len);
    };

    auto safe_bytes = [](const redisReply *r) -> PackedByteArray {
        if (r == nullptr || r->type != REDIS_REPLY_STRING) {
            return PackedByteArray();
        }
        return redis_utils::raw_to_packed_bytes(r->str, r->len);
    };

    auto safe_int = [](const redisReply *r) -> int64_t {
        if (r == nullptr || r->type != REDIS_REPLY_INTEGER) {
            return 0;
        }
        return static_cast<int64_t>(r->integer);
    };

    if (kind == "message" && p_reply->elements >= 3) {
        call_deferred("emit_signal", "message_received",
                safe_str(p_reply->element[1]),
                safe_str(p_reply->element[2]),
                safe_bytes(p_reply->element[2]));
    } else if (kind == "pmessage" && p_reply->elements >= 4) {
        call_deferred("emit_signal", "pmessage_received",
                safe_str(p_reply->element[1]),
                safe_str(p_reply->element[2]),
                safe_str(p_reply->element[3]),
                safe_bytes(p_reply->element[3]));
    } else if (kind == "subscribe") {
        call_deferred("emit_signal", "subscribed", safe_str(p_reply->element[1]), safe_int(p_reply->element[2]));
    } else if (kind == "unsubscribe") {
        call_deferred("emit_signal", "unsubscribed", safe_str(p_reply->element[1]), safe_int(p_reply->element[2]));
    } else if (kind == "psubscribe") {
        call_deferred("emit_signal", "psubscribed", safe_str(p_reply->element[1]), safe_int(p_reply->element[2]));
    } else if (kind == "punsubscribe") {
        call_deferred("emit_signal", "punsubscribed", safe_str(p_reply->element[1]), safe_int(p_reply->element[2]));
    }
}

void RedisSubscriber::_listener_loop() {
    redisContext *ctx = nullptr;
    bool use_ssl = false;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        ctx = ctx_;
        use_ssl = config_.use_ssl;
    }

    if (ctx == nullptr) {
        listening_.store(false);
        connected_.store(false);
        return;
    }

    String disconnect_reason;

    while (!stop_requested_.load()) {
        // 1. Flush any queued SUBSCRIBE / UNSUBSCRIBE / PSUBSCRIBE / PUNSUBSCRIBE commands
        std::queue<std::vector<std::string>> batch;
        {
            std::lock_guard<std::mutex> lock(cmd_mutex_);
            batch.swap(pending_commands_);
        }

        bool write_error = false;
        while (!batch.empty()) {
            RedisArgvBuffer buf = redis_utils::build_argv_from_strings(batch.front());
            batch.pop();
            if (redisAppendCommandArgv(ctx, buf.argc(), buf.argv.data(), buf.argvlen.data()) != REDIS_OK) {
                disconnect_reason = redis_utils::utf8_to_godot_string(ctx->errstr, std::strlen(ctx->errstr));
                write_error = true;
                break;
            }
            int done = 0;
            while (!done && !stop_requested_.load()) {
                if (redisBufferWrite(ctx, &done) == REDIS_ERR) {
                    disconnect_reason = redis_utils::utf8_to_godot_string(ctx->errstr, std::strlen(ctx->errstr));
                    write_error = true;
                    break;
                }
            }
            if (write_error) {
                break;
            }
        }
        if (write_error) {
            break;
        }

        // 2. Drain any replies already buffered in hiredis's internal reader
        bool reader_error = false;
        while (!stop_requested_.load()) {
            void *raw_reply = nullptr;
            if (redisGetReplyFromReader(ctx, &raw_reply) == REDIS_ERR) {
                disconnect_reason = redis_utils::utf8_to_godot_string(ctx->errstr, std::strlen(ctx->errstr));
                reader_error = true;
                break;
            }
            if (raw_reply == nullptr) {
                break;
            }
            auto *reply = static_cast<redisReply *>(raw_reply);
            _handle_reply(reply);
            freeReplyObject(reply);
        }
        if (reader_error || stop_requested_.load()) {
            break;
        }

        // 3. Wait up to 100ms for incoming socket data so new commands or stop_requested_ react promptly
        if (!use_ssl) {
            fd_set read_fds;
            FD_ZERO(&read_fds);
            FD_SET(ctx->fd, &read_fds);

            struct timeval tv;
            tv.tv_sec = 0;
            tv.tv_usec = 100000; // 100 ms

#ifdef _WIN32
            int ready = select(0, &read_fds, nullptr, nullptr, &tv);
#else
            int ready = select(static_cast<int>(ctx->fd) + 1, &read_fds, nullptr, nullptr, &tv);
#endif
            if (ready == 0) {
                continue; // Timeout: loop back to check pending commands / stop flag
            }
            if (ready < 0) {
#ifndef _WIN32
                if (errno == EINTR) {
                    continue;
                }
#endif
                disconnect_reason = "Socket select() error in RedisSubscriber.";
                break;
            }

            if (redisBufferRead(ctx) == REDIS_ERR) {
                disconnect_reason = redis_utils::utf8_to_godot_string(ctx->errstr, std::strlen(ctx->errstr));
                break;
            }
        } else {
            // TLS mode: rely on hiredis 100ms socket read timeout
            void *raw_reply = nullptr;
            int st = redisGetReply(ctx, &raw_reply);
            if (st == REDIS_OK && raw_reply != nullptr) {
                auto *reply = static_cast<redisReply *>(raw_reply);
                _handle_reply(reply);
                freeReplyObject(reply);
            } else if (st == REDIS_ERR) {
#ifdef REDIS_ERR_TIMEOUT
                if (ctx->err == REDIS_ERR_TIMEOUT) {
                    ctx->err = 0;
                    ctx->errstr[0] = '\0';
                    continue;
                }
#endif
#ifdef _WIN32
                if (ctx->err == REDIS_ERR_IO && WSAGetLastError() == WSAETIMEDOUT) {
                    ctx->err = 0;
                    ctx->errstr[0] = '\0';
                    continue;
                }
#else
                if (ctx->err == REDIS_ERR_IO && (errno == EAGAIN || errno == EWOULDBLOCK || errno == ETIMEDOUT)) {
                    ctx->err = 0;
                    ctx->errstr[0] = '\0';
                    continue;
                }
#endif
                disconnect_reason = redis_utils::utf8_to_godot_string(ctx->errstr, std::strlen(ctx->errstr));
                break;
            }
        }
    }

    listening_.store(false);
    if (!stop_requested_.load()) {
        connected_.store(false);
        if (disconnect_reason.is_empty()) {
            disconnect_reason = "Connection closed by Redis server.";
        }
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            last_error_ = disconnect_reason;
        }
        call_deferred("emit_signal", "disconnected", disconnect_reason);
    }
}

} // namespace godot
