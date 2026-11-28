#include "redis_future.h"

#include <godot_cpp/core/class_db.hpp>

namespace godot {

void RedisFuture::_bind_methods() {
    ClassDB::bind_method(D_METHOD("is_done"), &RedisFuture::is_done);
    ClassDB::bind_method(D_METHOD("get_result"), &RedisFuture::get_result);
    ClassDB::bind_method(D_METHOD("_emit_completed", "result"), &RedisFuture::_emit_completed);

    ADD_SIGNAL(MethodInfo("completed", PropertyInfo(Variant::OBJECT, "result", PROPERTY_HINT_RESOURCE_TYPE, "RedisResult")));
}

void RedisFuture::_emit_completed(const Ref<RedisResult> &p_result) {
    emit_signal("completed", p_result);
}

void RedisFuture::resolve(const Ref<RedisResult> &p_result) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (done_) {
            return;
        }
        result_ = p_result;
        done_ = true;
    }
    // Always marshal signal emission onto Godot's main thread.
    // Because call_deferred runs at frame idle time, `await client.get_value_async("k").completed`
    // cannot miss the signal even if the worker finishes immediately.
    call_deferred("_emit_completed", p_result);
}

bool RedisFuture::is_done() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return done_;
}

Ref<RedisResult> RedisFuture::get_result() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return result_;
}

} // namespace godot
