#include "redis_pipeline.h"

#include "redis_client.h"
#include "redis_utils.h"

#include <godot_cpp/core/class_db.hpp>

namespace godot {

void RedisPipeline::_bind_methods() {
    ClassDB::bind_method(D_METHOD("set_transactional", "enabled"), &RedisPipeline::set_transactional);
    ClassDB::bind_method(D_METHOD("is_transactional"), &RedisPipeline::is_transactional);
    ADD_PROPERTY(PropertyInfo(Variant::BOOL, "transactional"), "set_transactional", "is_transactional");

    ClassDB::bind_method(D_METHOD("size"), &RedisPipeline::size);
    ClassDB::bind_method(D_METHOD("clear"), &RedisPipeline::clear);

    ClassDB::bind_method(D_METHOD("add_command", "args"), &RedisPipeline::add_command);
    ClassDB::bind_method(D_METHOD("set_value", "key", "value", "ttl_seconds"), &RedisPipeline::set_value, DEFVAL(0));
    ClassDB::bind_method(D_METHOD("get_value", "key"), &RedisPipeline::get_value);
    ClassDB::bind_method(D_METHOD("del_key", "key"), &RedisPipeline::del_key);
    ClassDB::bind_method(D_METHOD("expire", "key", "seconds"), &RedisPipeline::expire);
    ClassDB::bind_method(D_METHOD("incr", "key"), &RedisPipeline::incr);
    ClassDB::bind_method(D_METHOD("incr_by", "key", "amount"), &RedisPipeline::incr_by);
    ClassDB::bind_method(D_METHOD("hset", "key", "field", "value"), &RedisPipeline::hset);
    ClassDB::bind_method(D_METHOD("hget", "key", "field"), &RedisPipeline::hget);
    ClassDB::bind_method(D_METHOD("lpush", "key", "value"), &RedisPipeline::lpush);
    ClassDB::bind_method(D_METHOD("rpush", "key", "value"), &RedisPipeline::rpush);
    ClassDB::bind_method(D_METHOD("sadd", "key", "member"), &RedisPipeline::sadd);
    ClassDB::bind_method(D_METHOD("zadd", "key", "score", "member"), &RedisPipeline::zadd);
    ClassDB::bind_method(D_METHOD("publish", "channel", "message"), &RedisPipeline::publish);

    ClassDB::bind_method(D_METHOD("execute"), &RedisPipeline::execute);
    ClassDB::bind_method(D_METHOD("execute_async"), &RedisPipeline::execute_async);
}

void RedisPipeline::bind_client(const Ref<RedisClient> &p_client, bool p_transactional) {
    client_ = p_client;
    transactional_ = p_transactional;
}

void RedisPipeline::set_transactional(bool p_enabled) {
    transactional_ = p_enabled;
}

bool RedisPipeline::is_transactional() const {
    return transactional_;
}

int64_t RedisPipeline::size() const {
    return static_cast<int64_t>(commands_.size());
}

void RedisPipeline::clear() {
    commands_.clear();
}

Ref<RedisPipeline> RedisPipeline::add_command(const Array &p_args) {
    if (!p_args.is_empty()) {
        commands_.push_back(redis_utils::array_to_binary_args(p_args));
    }
    return Ref<RedisPipeline>(this);
}

Ref<RedisPipeline> RedisPipeline::set_value(const String &p_key, const Variant &p_value, int64_t p_ttl_seconds) {
    Array args;
    args.push_back("SET");
    args.push_back(p_key);
    args.push_back(p_value);
    if (p_ttl_seconds > 0) {
        args.push_back("EX");
        args.push_back(p_ttl_seconds);
    }
    return add_command(args);
}

Ref<RedisPipeline> RedisPipeline::get_value(const String &p_key) {
    Array args;
    args.push_back("GET");
    args.push_back(p_key);
    return add_command(args);
}

Ref<RedisPipeline> RedisPipeline::del_key(const String &p_key) {
    Array args;
    args.push_back("DEL");
    args.push_back(p_key);
    return add_command(args);
}

Ref<RedisPipeline> RedisPipeline::expire(const String &p_key, int64_t p_seconds) {
    Array args;
    args.push_back("EXPIRE");
    args.push_back(p_key);
    args.push_back(p_seconds);
    return add_command(args);
}

Ref<RedisPipeline> RedisPipeline::incr(const String &p_key) {
    Array args;
    args.push_back("INCR");
    args.push_back(p_key);
    return add_command(args);
}

Ref<RedisPipeline> RedisPipeline::incr_by(const String &p_key, int64_t p_amount) {
    Array args;
    args.push_back("INCRBY");
    args.push_back(p_key);
    args.push_back(p_amount);
    return add_command(args);
}

Ref<RedisPipeline> RedisPipeline::hset(const String &p_key, const String &p_field, const Variant &p_value) {
    Array args;
    args.push_back("HSET");
    args.push_back(p_key);
    args.push_back(p_field);
    args.push_back(p_value);
    return add_command(args);
}

Ref<RedisPipeline> RedisPipeline::hget(const String &p_key, const String &p_field) {
    Array args;
    args.push_back("HGET");
    args.push_back(p_key);
    args.push_back(p_field);
    return add_command(args);
}

Ref<RedisPipeline> RedisPipeline::lpush(const String &p_key, const Variant &p_value) {
    Array args;
    args.push_back("LPUSH");
    args.push_back(p_key);
    args.push_back(p_value);
    return add_command(args);
}

Ref<RedisPipeline> RedisPipeline::rpush(const String &p_key, const Variant &p_value) {
    Array args;
    args.push_back("RPUSH");
    args.push_back(p_key);
    args.push_back(p_value);
    return add_command(args);
}

Ref<RedisPipeline> RedisPipeline::sadd(const String &p_key, const Variant &p_member) {
    Array args;
    args.push_back("SADD");
    args.push_back(p_key);
    args.push_back(p_member);
    return add_command(args);
}

Ref<RedisPipeline> RedisPipeline::zadd(const String &p_key, double p_score, const String &p_member) {
    Array args;
    args.push_back("ZADD");
    args.push_back(p_key);
    args.push_back(p_score);
    args.push_back(p_member);
    return add_command(args);
}

Ref<RedisPipeline> RedisPipeline::publish(const String &p_channel, const Variant &p_message) {
    Array args;
    args.push_back("PUBLISH");
    args.push_back(p_channel);
    args.push_back(p_message);
    return add_command(args);
}

Array RedisPipeline::execute() {
    if (!client_.is_valid()) {
        Array err_arr;
        err_arr.push_back(RedisResult::make_error("RedisPipeline is not bound to a valid RedisClient."));
        return err_arr;
    }
    std::vector<std::vector<std::string>> batch;
    batch.swap(commands_);
    return client_->execute_pipeline_raw(batch, transactional_);
}

Ref<RedisFuture> RedisPipeline::execute_async() {
    if (!client_.is_valid()) {
        Ref<RedisFuture> future;
        future.instantiate();
        future->resolve(RedisResult::make_error("RedisPipeline is not bound to a valid RedisClient."));
        return future;
    }
    std::vector<std::vector<std::string>> batch;
    batch.swap(commands_);
    return client_->enqueue_pipeline_async(std::move(batch), transactional_);
}

} // namespace godot
