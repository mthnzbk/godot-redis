#include "redis_utils.h"

#include <godot_cpp/variant/dictionary.hpp>

#include <cstring>
#include <cstdlib>

namespace godot {

void RedisArgvBuffer::push_string(const std::string &p_str) {
    storage.push_back(p_str);
}

void RedisArgvBuffer::push_godot_string(const String &p_str) {
    storage.push_back(redis_utils::godot_string_to_utf8(p_str));
}

void RedisArgvBuffer::push_bytes(const PackedByteArray &p_bytes) {
    if (p_bytes.is_empty()) {
        storage.emplace_back();
    } else {
        const uint8_t *ptr = p_bytes.ptr();
        storage.emplace_back(reinterpret_cast<const char *>(ptr), static_cast<size_t>(p_bytes.size()));
    }
}

void RedisArgvBuffer::push_variant(const Variant &p_var) {
    switch (p_var.get_type()) {
        case Variant::PACKED_BYTE_ARRAY:
            push_bytes(p_var);
            break;
        case Variant::STRING:
            push_godot_string(p_var);
            break;
        case Variant::INT:
            storage.push_back(std::to_string(static_cast<int64_t>(p_var)));
            break;
        case Variant::BOOL:
            storage.push_back(static_cast<bool>(p_var) ? "1" : "0");
            break;
        default:
            push_godot_string(String(p_var));
            break;
    }
}

void RedisArgvBuffer::finalize() {
    argv.clear();
    argvlen.clear();
    argv.reserve(storage.size());
    argvlen.reserve(storage.size());
    for (const std::string &s : storage) {
        argv.push_back(s.data());
        argvlen.push_back(s.size());
    }
}

namespace redis_utils {

struct timeval ms_to_timeval(int p_ms) {
    struct timeval tv;
    if (p_ms < 0) {
        p_ms = 0;
    }
    tv.tv_sec = p_ms / 1000;
    tv.tv_usec = (p_ms % 1000) * 1000;
    return tv;
}

std::string godot_string_to_utf8(const String &p_str) {
    CharString cs = p_str.utf8();
    if (cs.length() <= 0 || cs.get_data() == nullptr) {
        return std::string();
    }
    return std::string(cs.get_data(), static_cast<size_t>(cs.length()));
}

String utf8_to_godot_string(const char *p_data, size_t p_len) {
    if (p_data == nullptr || p_len == 0) {
        return String();
    }
    return String::utf8(p_data, static_cast<int64_t>(p_len));
}

PackedByteArray raw_to_packed_bytes(const char *p_data, size_t p_len) {
    PackedByteArray bytes;
    if (p_data != nullptr && p_len > 0) {
        bytes.resize(static_cast<int64_t>(p_len));
        std::memcpy(bytes.ptrw(), p_data, p_len);
    }
    return bytes;
}

bool parse_redis_url(const String &p_url, RedisConnectionConfig &r_config, String &r_error) {
    String url = p_url.strip_edges();
    if (url.begins_with("rediss://")) {
        r_config.use_ssl = true;
        url = url.substr(9);
    } else if (url.begins_with("redis://")) {
        r_config.use_ssl = false;
        url = url.substr(8);
    } else {
        r_error = "Invalid Redis URL scheme. Expected 'redis://' or 'rediss://'.";
        return false;
    }

    // Separate path (/db)
    int64_t slash_idx = url.find("/");
    String authority = url;
    if (slash_idx != -1) {
        authority = url.substr(0, slash_idx);
        String db_part = url.substr(slash_idx + 1).strip_edges();
        // Strip query string if present
        int64_t q_idx = db_part.find("?");
        if (q_idx != -1) {
            db_part = db_part.substr(0, q_idx);
        }
        if (!db_part.is_empty()) {
            if (!db_part.is_valid_int()) {
                r_error = "Invalid database index in Redis URL.";
                return false;
            }
            r_config.db = static_cast<int>(db_part.to_int());
        }
    }

    // Separate credentials (user:pass@)
    int64_t at_idx = authority.rfind("@");
    String host_port = authority;
    if (at_idx != -1) {
        String creds = authority.substr(0, at_idx);
        host_port = authority.substr(at_idx + 1);
        int64_t colon_idx = creds.find(":");
        if (colon_idx != -1) {
            r_config.username = godot_string_to_utf8(creds.substr(0, colon_idx));
            r_config.password = godot_string_to_utf8(creds.substr(colon_idx + 1));
        } else {
            r_config.username.clear();
            r_config.password = godot_string_to_utf8(creds);
        }
    } else {
        r_config.username.clear();
        r_config.password.clear();
    }

    // Parse host and optional port (supports IPv6 [::1]:6379)
    if (host_port.begins_with("[")) {
        int64_t close_bracket = host_port.find("]");
        if (close_bracket == -1) {
            r_error = "Malformed IPv6 host in Redis URL.";
            return false;
        }
        r_config.host = godot_string_to_utf8(host_port.substr(1, close_bracket - 1));
        if (close_bracket + 1 < host_port.length() && host_port[close_bracket + 1] == ':') {
            String port_str = host_port.substr(close_bracket + 2);
            if (!port_str.is_valid_int()) {
                r_error = "Invalid port in Redis URL.";
                return false;
            }
            r_config.port = static_cast<int>(port_str.to_int());
        } else {
            r_config.port = 6379;
        }
    } else {
        int64_t colon_idx = host_port.rfind(":");
        if (colon_idx != -1) {
            r_config.host = godot_string_to_utf8(host_port.substr(0, colon_idx));
            String port_str = host_port.substr(colon_idx + 1);
            if (!port_str.is_valid_int()) {
                r_error = "Invalid port in Redis URL.";
                return false;
            }
            r_config.port = static_cast<int>(port_str.to_int());
        } else {
            r_config.host = godot_string_to_utf8(host_port);
            r_config.port = 6379;
        }
    }

    if (r_config.host.empty()) {
        r_config.host = "127.0.0.1";
    }
    return true;
}

redisContext *create_connected_context(const RedisConnectionConfig &p_config, String &r_error) {
    struct timeval connect_tv = ms_to_timeval(p_config.connect_timeout_ms);
    redisContext *ctx = redisConnectWithTimeout(p_config.host.c_str(), p_config.port, connect_tv);
    if (ctx == nullptr) {
        r_error = "Failed to allocate hiredis context (out of memory).";
        return nullptr;
    }

    if (ctx->err != 0) {
        r_error = utf8_to_godot_string(ctx->errstr, std::strlen(ctx->errstr));
        redisFree(ctx);
        return nullptr;
    }

    if (p_config.use_ssl) {
#ifdef GODOT_REDIS_ENABLE_SSL
        redisInitOpenSSL();
        redisSSLContextError ssl_err = REDIS_SSL_CTX_NONE;
        redisSSLContext *ssl_ctx = redisCreateSSLContext(nullptr, nullptr, nullptr, nullptr, p_config.host.c_str(), &ssl_err);
        if (ssl_ctx == nullptr) {
            r_error = String("Failed to create SSL context: ") + String(redisSSLContextGetError(ssl_err));
            redisFree(ctx);
            return nullptr;
        }
        if (redisInitiateSSLWithContext(ctx, ssl_ctx) != REDIS_OK) {
            r_error = String("TLS handshake failed: ") + utf8_to_godot_string(ctx->errstr, std::strlen(ctx->errstr));
            redisFreeSSLContext(ssl_ctx);
            redisFree(ctx);
            return nullptr;
        }
        // hiredis keeps SSL state attached to ctx; ssl_ctx can be freed after initiation.
        redisFreeSSLContext(ssl_ctx);
#else
        r_error = "TLS/SSL requested (rediss://) but GodotRedis was built without GODOT_REDIS_ENABLE_SSL=ON.";
        redisFree(ctx);
        return nullptr;
#endif
    }

    if (p_config.command_timeout_ms > 0) {
        struct timeval cmd_tv = ms_to_timeval(p_config.command_timeout_ms);
        redisSetTimeout(ctx, cmd_tv);
    }

    redisEnableKeepAlive(ctx);

    // Authenticate (supports Redis 6+ ACL username + password or legacy password-only AUTH)
    if (!p_config.password.empty()) {
        RedisArgvBuffer auth_buf;
        auth_buf.push_string("AUTH");
        if (!p_config.username.empty()) {
            auth_buf.push_string(p_config.username);
        }
        auth_buf.push_string(p_config.password);
        auth_buf.finalize();

        auto *reply = static_cast<redisReply *>(
                redisCommandArgv(ctx, auth_buf.argc(), auth_buf.argv.data(), auth_buf.argvlen.data()));
        if (reply == nullptr) {
            r_error = String("AUTH failed: ") + utf8_to_godot_string(ctx->errstr, std::strlen(ctx->errstr));
            redisFree(ctx);
            return nullptr;
        }
        if (reply->type == REDIS_REPLY_ERROR) {
            r_error = String("AUTH error: ") + utf8_to_godot_string(reply->str, reply->len);
            freeReplyObject(reply);
            redisFree(ctx);
            return nullptr;
        }
        freeReplyObject(reply);
    }

    // Select database index if non-zero
    if (p_config.db > 0) {
        RedisArgvBuffer select_buf;
        select_buf.push_string("SELECT");
        select_buf.push_string(std::to_string(p_config.db));
        select_buf.finalize();

        auto *reply = static_cast<redisReply *>(
                redisCommandArgv(ctx, select_buf.argc(), select_buf.argv.data(), select_buf.argvlen.data()));
        if (reply == nullptr) {
            r_error = String("SELECT failed: ") + utf8_to_godot_string(ctx->errstr, std::strlen(ctx->errstr));
            redisFree(ctx);
            return nullptr;
        }
        if (reply->type == REDIS_REPLY_ERROR) {
            r_error = String("SELECT error: ") + utf8_to_godot_string(reply->str, reply->len);
            freeReplyObject(reply);
            redisFree(ctx);
            return nullptr;
        }
        freeReplyObject(reply);
    }

    return ctx;
}

Variant reply_to_variant(const redisReply *p_reply) {
    if (p_reply == nullptr) {
        return Variant();
    }

    switch (p_reply->type) {
        case REDIS_REPLY_NIL:
            return Variant();

        case REDIS_REPLY_STRING:
        case REDIS_REPLY_STATUS:
        case REDIS_REPLY_ERROR:
            return utf8_to_godot_string(p_reply->str, p_reply->len);

        case REDIS_REPLY_INTEGER:
            return static_cast<int64_t>(p_reply->integer);

#ifdef REDIS_REPLY_DOUBLE
        case REDIS_REPLY_DOUBLE:
            return static_cast<double>(p_reply->dval);
#endif

#ifdef REDIS_REPLY_BOOL
        case REDIS_REPLY_BOOL:
            return static_cast<bool>(p_reply->integer != 0);
#endif

#ifdef REDIS_REPLY_BIGNUM
        case REDIS_REPLY_BIGNUM:
            return utf8_to_godot_string(p_reply->str, p_reply->len);
#endif

#ifdef REDIS_REPLY_VERB
        case REDIS_REPLY_VERB:
            return utf8_to_godot_string(p_reply->str, p_reply->len);
#endif

        case REDIS_REPLY_ARRAY:
#ifdef REDIS_REPLY_SET
        case REDIS_REPLY_SET:
#endif
#ifdef REDIS_REPLY_PUSH
        case REDIS_REPLY_PUSH:
#endif
        {
            Array arr;
            arr.resize(static_cast<int64_t>(p_reply->elements));
            for (size_t i = 0; i < p_reply->elements; ++i) {
                arr[static_cast<int64_t>(i)] = reply_to_variant(p_reply->element[i]);
            }
            return arr;
        }

#ifdef REDIS_REPLY_MAP
        case REDIS_REPLY_MAP: {
            Dictionary dict;
            for (size_t i = 0; i + 1 < p_reply->elements; i += 2) {
                Variant k = reply_to_variant(p_reply->element[i]);
                Variant v = reply_to_variant(p_reply->element[i + 1]);
                dict[k] = v;
            }
            return dict;
        }
#endif

        default:
            return Variant();
    }
}

Ref<RedisResult> reply_to_result(const redisReply *p_reply, const redisContext *p_ctx) {
    if (p_reply == nullptr) {
        if (p_ctx != nullptr && p_ctx->err != 0) {
            return RedisResult::make_error(utf8_to_godot_string(p_ctx->errstr, std::strlen(p_ctx->errstr)));
        }
        return RedisResult::make_error("Empty reply from Redis server (connection lost or timed out).");
    }

    switch (p_reply->type) {
        case REDIS_REPLY_NIL:
            return RedisResult::make_nil();

        case REDIS_REPLY_ERROR:
            return RedisResult::make_error(utf8_to_godot_string(p_reply->str, p_reply->len));

        case REDIS_REPLY_STRING:
#ifdef REDIS_REPLY_BIGNUM
        case REDIS_REPLY_BIGNUM:
#endif
#ifdef REDIS_REPLY_VERB
        case REDIS_REPLY_VERB:
#endif
        {
            PackedByteArray raw = raw_to_packed_bytes(p_reply->str, p_reply->len);
            String text = utf8_to_godot_string(p_reply->str, p_reply->len);
            return RedisResult::make_ok(RedisResult::REPLY_STRING, text, raw);
        }

        case REDIS_REPLY_STATUS: {
            PackedByteArray raw = raw_to_packed_bytes(p_reply->str, p_reply->len);
            String status = utf8_to_godot_string(p_reply->str, p_reply->len);
            return RedisResult::make_ok(RedisResult::REPLY_STATUS, status, raw);
        }

        case REDIS_REPLY_INTEGER:
            return RedisResult::make_ok(RedisResult::REPLY_INTEGER, static_cast<int64_t>(p_reply->integer));

#ifdef REDIS_REPLY_DOUBLE
        case REDIS_REPLY_DOUBLE:
            return RedisResult::make_ok(RedisResult::REPLY_DOUBLE, static_cast<double>(p_reply->dval));
#endif

#ifdef REDIS_REPLY_BOOL
        case REDIS_REPLY_BOOL:
            return RedisResult::make_ok(RedisResult::REPLY_BOOL, static_cast<bool>(p_reply->integer != 0));
#endif

        case REDIS_REPLY_ARRAY:
#ifdef REDIS_REPLY_PUSH
        case REDIS_REPLY_PUSH:
#endif
            return RedisResult::make_ok(RedisResult::REPLY_ARRAY, reply_to_variant(p_reply));

#ifdef REDIS_REPLY_SET
        case REDIS_REPLY_SET:
            return RedisResult::make_ok(RedisResult::REPLY_SET, reply_to_variant(p_reply));
#endif

#ifdef REDIS_REPLY_MAP
        case REDIS_REPLY_MAP:
            return RedisResult::make_ok(RedisResult::REPLY_MAP, reply_to_variant(p_reply));
#endif

        default:
            return RedisResult::make_error("Unsupported Redis reply type.");
    }
}

RedisArgvBuffer build_argv_from_array(const Array &p_args) {
    RedisArgvBuffer buf;
    buf.storage.reserve(static_cast<size_t>(p_args.size()));
    for (int64_t i = 0; i < p_args.size(); ++i) {
        buf.push_variant(p_args[i]);
    }
    buf.finalize();
    return buf;
}

RedisArgvBuffer build_argv_from_strings(const std::vector<std::string> &p_args) {
    RedisArgvBuffer buf;
    buf.storage = p_args;
    buf.finalize();
    return buf;
}

std::vector<std::string> array_to_binary_args(const Array &p_args) {
    RedisArgvBuffer buf = build_argv_from_array(p_args);
    return std::move(buf.storage);
}

} // namespace redis_utils
} // namespace godot
