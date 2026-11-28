#ifndef GODOT_REDIS_PIPELINE_H
#define GODOT_REDIS_PIPELINE_H

#include "redis_future.h"
#include "redis_result.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <string>
#include <vector>

namespace godot {

class RedisClient;

class RedisPipeline : public RefCounted {
    GDCLASS(RedisPipeline, RefCounted)

private:
    Ref<RedisClient> client_;
    bool transactional_ = false;
    std::vector<std::vector<std::string>> commands_;

protected:
    static void _bind_methods();

public:
    RedisPipeline() = default;
    ~RedisPipeline() override = default;

    void bind_client(const Ref<RedisClient> &p_client, bool p_transactional);

    void set_transactional(bool p_enabled);
    bool is_transactional() const;

    int64_t size() const;
    void clear();

    // Fluent command queuing methods (return self for optional chaining in GDScript)
    Ref<RedisPipeline> add_command(const Array &p_args);
    Ref<RedisPipeline> set_value(const String &p_key, const Variant &p_value, int64_t p_ttl_seconds = 0);
    Ref<RedisPipeline> get_value(const String &p_key);
    Ref<RedisPipeline> del_key(const String &p_key);
    Ref<RedisPipeline> expire(const String &p_key, int64_t p_seconds);
    Ref<RedisPipeline> incr(const String &p_key);
    Ref<RedisPipeline> incr_by(const String &p_key, int64_t p_amount);
    Ref<RedisPipeline> hset(const String &p_key, const String &p_field, const Variant &p_value);
    Ref<RedisPipeline> hget(const String &p_key, const String &p_field);
    Ref<RedisPipeline> lpush(const String &p_key, const Variant &p_value);
    Ref<RedisPipeline> rpush(const String &p_key, const Variant &p_value);
    Ref<RedisPipeline> sadd(const String &p_key, const Variant &p_member);
    Ref<RedisPipeline> zadd(const String &p_key, double p_score, const String &p_member);
    Ref<RedisPipeline> publish(const String &p_channel, const Variant &p_message);

    // Execution
    Array execute();
    Ref<RedisFuture> execute_async();
};

} // namespace godot

#endif // GODOT_REDIS_PIPELINE_H
