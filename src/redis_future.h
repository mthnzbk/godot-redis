#ifndef GODOT_REDIS_FUTURE_H
#define GODOT_REDIS_FUTURE_H

#include "redis_result.h"

#include <godot_cpp/classes/ref_counted.hpp>
#include <mutex>

namespace godot {

class RedisFuture : public RefCounted {
    GDCLASS(RedisFuture, RefCounted)

private:
    mutable std::mutex mutex_;
    bool done_ = false;
    Ref<RedisResult> result_;

    void _emit_completed(const Ref<RedisResult> &p_result);

protected:
    static void _bind_methods();

public:
    RedisFuture() = default;
    ~RedisFuture() override = default;

    // Called from worker threads to complete the future and schedule signal emission on main thread.
    void resolve(const Ref<RedisResult> &p_result);

    bool is_done() const;
    Ref<RedisResult> get_result() const;
};

} // namespace godot

#endif // GODOT_REDIS_FUTURE_H
