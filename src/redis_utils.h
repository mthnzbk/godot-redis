#ifndef GODOT_REDIS_UTILS_H
#define GODOT_REDIS_UTILS_H

#include "redis_result.h"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <sys/time.h>
#endif

#include <hiredis.h>

#ifdef GODOT_REDIS_ENABLE_SSL
#include <hiredis_ssl.h>
#endif

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace godot {

struct RedisConnectionConfig {
    std::string host = "127.0.0.1";
    int port = 6379;
    std::string username;
    std::string password;
    int db = 0;
    int connect_timeout_ms = 5000;
    int command_timeout_ms = 5000;
    bool use_ssl = false;
    bool auto_reconnect = true;
};

struct RedisArgvBuffer {
    std::vector<std::string> storage;
    std::vector<const char *> argv;
    std::vector<size_t> argvlen;

    void push_string(const std::string &p_str);
    void push_godot_string(const String &p_str);
    void push_bytes(const PackedByteArray &p_bytes);
    void push_variant(const Variant &p_var);
    void finalize();

    int argc() const { return static_cast<int>(argv.size()); }
};

namespace redis_utils {

struct timeval ms_to_timeval(int p_ms);

// Parses redis://[user:pass@]host[:port][/db] or rediss://...
bool parse_redis_url(const String &p_url, RedisConnectionConfig &r_config, String &r_error);

// Creates, authenticates, selects DB, and sets timeouts on a hiredis context.
redisContext *create_connected_context(const RedisConnectionConfig &p_config, String &r_error);

// Safely converts a hiredis reply tree into a Godot Variant.
Variant reply_to_variant(const redisReply *p_reply);

// Converts a top-level hiredis reply into a structured RedisResult.
Ref<RedisResult> reply_to_result(const redisReply *p_reply, const redisContext *p_ctx = nullptr);

// Builds binary-safe argv from a Godot Array of command tokens.
RedisArgvBuffer build_argv_from_array(const Array &p_args);

// Builds binary-safe argv from std::vector<std::string>.
RedisArgvBuffer build_argv_from_strings(const std::vector<std::string> &p_args);

// Converts a Godot Array into owned binary std::string tokens (safe to pass across threads).
std::vector<std::string> array_to_binary_args(const Array &p_args);

std::string godot_string_to_utf8(const String &p_str);
String utf8_to_godot_string(const char *p_data, size_t p_len);
PackedByteArray raw_to_packed_bytes(const char *p_data, size_t p_len);

} // namespace redis_utils

} // namespace godot

#endif // GODOT_REDIS_UTILS_H
