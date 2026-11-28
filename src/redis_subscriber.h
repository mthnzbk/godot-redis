#ifndef GODOT_REDIS_SUBSCRIBER_H
#define GODOT_REDIS_SUBSCRIBER_H

#include "redis_utils.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <atomic>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

namespace godot {

class RedisSubscriber : public RefCounted {
    GDCLASS(RedisSubscriber, RefCounted)

private:
    mutable std::mutex state_mutex_;
    RedisConnectionConfig config_;
    redisContext *ctx_ = nullptr;
    String last_error_;

    std::mutex cmd_mutex_;
    std::queue<std::vector<std::string>> pending_commands_;

    std::thread listener_thread_;
    std::atomic<bool> stop_requested_{ false };
    std::atomic<bool> listening_{ false };
    std::atomic<bool> connected_{ false };

    void _enqueue_command(std::vector<std::string> p_cmd);
    void _listener_loop();
    void _handle_reply(const redisReply *p_reply);

protected:
    static void _bind_methods();

public:
    RedisSubscriber() = default;
    ~RedisSubscriber() override;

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
    bool is_listening() const;
    String get_last_error() const;

    void subscribe(const String &p_channel);
    void subscribe_many(const PackedStringArray &p_channels);
    void unsubscribe(const String &p_channel);
    void unsubscribe_all();

    void psubscribe(const String &p_pattern);
    void psubscribe_many(const PackedStringArray &p_patterns);
    void punsubscribe(const String &p_pattern);
    void punsubscribe_all();
};

} // namespace godot

#endif // GODOT_REDIS_SUBSCRIBER_H
